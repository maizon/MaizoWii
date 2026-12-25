#include "video_gx.h"
#include <ogc/cache.h>
#include <ogc/gx.h>
#include <ogc/system.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#define GX_FIFO_SIZE (256u*1024u)
#define GX_TEXTURES 32

typedef struct {
 const void *pixels;
 unsigned width,height,last;
 GXTexObj texture;
} Texture;

static void *fifo;
static GXRModeObj *mode;
static Texture textures[GX_TEXTURES];
static unsigned texture_clock;
static int initialized;
static int active_pipeline=-1;

static GXColor color(unsigned value,unsigned alpha){
 GXColor c={(u8)(value>>16),(u8)(value>>8),(u8)value,(u8)alpha};
 return c;
}
static void color_pipeline(void){
 if(active_pipeline==0)return;
 GX_SetNumTexGens(0);
 GX_SetNumTevStages(1);
 GX_SetTevOrder(GX_TEVSTAGE0,GX_TEXCOORDNULL,GX_TEXMAP_NULL,GX_COLOR0A0);
 GX_SetTevOp(GX_TEVSTAGE0,GX_PASSCLR);
 GX_SetVtxDesc(GX_VA_POS,GX_DIRECT);
 GX_SetVtxDesc(GX_VA_CLR0,GX_DIRECT);
 GX_SetVtxDesc(GX_VA_TEX0,GX_NONE);
 active_pipeline=0;
}
static void texture_pipeline(void){
 if(active_pipeline==1)return;
 GX_SetNumTexGens(1);
 GX_SetTexCoordGen(GX_TEXCOORD0,GX_TG_MTX2x4,GX_TG_TEX0,GX_IDENTITY);
 GX_SetNumTevStages(1);
 GX_SetTevOrder(GX_TEVSTAGE0,GX_TEXCOORD0,GX_TEXMAP0,GX_COLOR0A0);
 GX_SetTevOp(GX_TEVSTAGE0,GX_MODULATE);
 GX_SetVtxDesc(GX_VA_POS,GX_DIRECT);
 GX_SetVtxDesc(GX_VA_CLR0,GX_DIRECT);
 GX_SetVtxDesc(GX_VA_TEX0,GX_DIRECT);
 active_pipeline=1;
}
void maizo_video_gx_configure(GXRModeObj *next){
 if(!initialized||!next)return;
 mode=next;
 active_pipeline=-1;
 GX_SetViewport(0,0,(f32)mode->fbWidth,(f32)mode->efbHeight,0,1);
 GX_SetScissor(0,0,mode->fbWidth,mode->efbHeight);
 GX_SetDispCopySrc(0,0,mode->fbWidth,mode->efbHeight);
 GX_SetDispCopyDst(mode->fbWidth,mode->xfbHeight);
 GX_SetDispCopyYScale((f32)mode->xfbHeight/(f32)mode->efbHeight);
 GX_SetCopyFilter(mode->aa,mode->sample_pattern,GX_TRUE,mode->vfilter);
 GX_SetFieldMode(mode->field_rendering,
                 mode->viHeight==mode->xfbHeight*2u?GX_TRUE:GX_FALSE);
 GX_SetPixelFmt(GX_PF_RGB8_Z24,GX_ZC_LINEAR);
 GX_SetCopyClear((GXColor){0,0,0,255},0x00ffffffu);
 GX_SetZMode(GX_FALSE,GX_ALWAYS,GX_FALSE);
 GX_SetCullMode(GX_CULL_NONE);
 GX_SetBlendMode(GX_BM_BLEND,GX_BL_SRCALPHA,GX_BL_INVSRCALPHA,GX_LO_CLEAR);
 GX_SetAlphaUpdate(GX_TRUE);
 GX_SetColorUpdate(GX_TRUE);
 GX_SetDither(GX_TRUE);

 Mtx44 projection;
 guOrtho(projection,0,480,0,640,0,1);
 GX_LoadProjectionMtx(projection,GX_ORTHOGRAPHIC);
 Mtx modelview;
 guMtxIdentity(modelview);
 GX_LoadPosMtxImm(modelview,GX_PNMTX0);
 GX_SetCurrentMtx(GX_PNMTX0);
 GX_SetNumChans(1);
 GX_SetChanCtrl(GX_COLOR0A0,GX_FALSE,GX_SRC_REG,GX_SRC_VTX,
                GX_LIGHTNULL,GX_DF_NONE,GX_AF_NONE);
 GX_SetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XY,GX_F32,0);
 GX_SetVtxAttrFmt(GX_VTXFMT0,GX_VA_CLR0,GX_CLR_RGBA,GX_RGBA8,0);
 GX_SetVtxAttrFmt(GX_VTXFMT0,GX_VA_TEX0,GX_TEX_ST,GX_F32,0);
 color_pipeline();
}
int maizo_video_gx_init(GXRModeObj *initial,void *xfb0,void *xfb1){
 if(!initial||!xfb0||!xfb1)return 0;
 if(!initialized){
  fifo=memalign(32,GX_FIFO_SIZE);
  if(!fifo)return 0;
  DCInvalidateRange(fifo,GX_FIFO_SIZE);
  if(!GX_Init(fifo,GX_FIFO_SIZE)){
   free(fifo);fifo=NULL;return 0;
  }
  initialized=1;
 }
 memset(textures,0,sizeof(textures));
 maizo_video_gx_configure(initial);
 GX_InvVtxCache();
 GX_InvalidateTexAll();
 return 1;
}
static void vertex(float x,float y,GXColor c){
 GX_Position2f32(x,y);
 GX_Color4u8(c.r,c.g,c.b,c.a);
}
void maizo_video_gx_rect(float x,float y,float w,float h,
                         unsigned top,unsigned bottom,unsigned alpha){
 if(!initialized||w<=0||h<=0)return;
 color_pipeline();
 GX_Begin(GX_QUADS,GX_VTXFMT0,4);
 vertex(x,y,color(top,alpha));
 vertex(x+w,y,color(top,alpha));
 vertex(x+w,y+h,color(bottom,alpha));
 vertex(x,y+h,color(bottom,alpha));
 GX_End();
}
static Texture *texture_for(const unsigned char *pixels,unsigned width,
                            unsigned height){
 if(!pixels||!width||!height)return NULL;
 texture_clock++;
 for(unsigned i=0;i<GX_TEXTURES;i++){
  Texture *t=&textures[i];
  if(t->pixels==pixels&&t->width==width&&t->height==height){
   t->last=texture_clock;return t;
  }
 }
 unsigned slot=0;
 for(unsigned i=1;i<GX_TEXTURES;i++)
  if(!textures[i].pixels||textures[i].last<textures[slot].last)slot=i;
 Texture *t=&textures[slot];
 GX_InvalidateTexAll();
 DCFlushRange((void*)pixels,width*height*4u);
 GX_InitTexObj(&t->texture,(void*)pixels,(u16)width,(u16)height,
               GX_TF_RGBA8,GX_CLAMP,GX_CLAMP,GX_FALSE);
 GX_InitTexObjLOD(&t->texture,GX_LINEAR,GX_LINEAR,0,0,0,
                  GX_FALSE,GX_FALSE,GX_ANISO_1);
 t->pixels=pixels;t->width=width;t->height=height;t->last=texture_clock;
 return t;
}
static void draw_texture_uv_alpha(const unsigned char *pixels,
                        unsigned texture_width,unsigned texture_height,
                        float x,float y,float w,float h,
                        float u0,float v0,float u1,float v1,unsigned alpha){
 if(!initialized||!pixels||w<=0||h<=0||!alpha)return;
 if(alpha>255)alpha=255;
 Texture *t=texture_for(pixels,texture_width,texture_height);
 if(!t)return;
 texture_pipeline();
 GX_LoadTexObj(&t->texture,GX_TEXMAP0);
 GX_Begin(GX_QUADS,GX_VTXFMT0,4);
 GX_Position2f32(x,y);GX_Color4u8(255,255,255,(u8)alpha);GX_TexCoord2f32(u0,v0);
 GX_Position2f32(x+w,y);GX_Color4u8(255,255,255,(u8)alpha);GX_TexCoord2f32(u1,v0);
 GX_Position2f32(x+w,y+h);GX_Color4u8(255,255,255,(u8)alpha);GX_TexCoord2f32(u1,v1);
 GX_Position2f32(x,y+h);GX_Color4u8(255,255,255,(u8)alpha);GX_TexCoord2f32(u0,v1);
 GX_End();
}
static void draw_texture_uv(const unsigned char *pixels,unsigned texture_width,
                        unsigned texture_height,float x,float y,float w,float h,
                        float u0,float v0,float u1,float v1){
 draw_texture_uv_alpha(pixels,texture_width,texture_height,x,y,w,h,
                       u0,v0,u1,v1,255);
}
static void draw_texture(const unsigned char *pixels,unsigned tw,unsigned th,
                         float x,float y,float w,float h){
 draw_texture_uv(pixels,tw,th,x,y,w,h,0,0,1,1);
}
void maizo_video_gx_cover(const unsigned char *pixels,unsigned tw,unsigned th,
                          float x,float y,float w,float h){
 if(tw!=128||(th!=128&&th!=160&&th!=176))return;
 draw_texture(pixels,tw,th,x,y,w,h);
}
/* Cropped cover quad: Xbox-style tiles and the full-screen fanart
 * backdrop fill their box by cropping the portrait cover, never by
 * stretching it. UVs are 0..1 fractions of the source texture. */
void maizo_video_gx_cover_uv(const unsigned char *pixels,unsigned tw,unsigned th,
                          float x,float y,float w,float h,
                          float u0,float v0,float u1,float v1){
 if(tw!=128||(th!=128&&th!=160&&th!=176))return;
 draw_texture_uv(pixels,tw,th,x,y,w,h,u0,v0,u1,v1);
}
/* Alpha cover quad: fanart crossfade when focus moves (PS5-style
 * full-screen art change) without a render-to-texture pass. */
void maizo_video_gx_cover_uv_alpha(const unsigned char *pixels,
                          unsigned tw,unsigned th,
                          float x,float y,float w,float h,
                          float u0,float v0,float u1,float v1,
                          unsigned alpha){
 if(tw!=128||(th!=128&&th!=160&&th!=176))return;
 draw_texture_uv_alpha(pixels,tw,th,x,y,w,h,u0,v0,u1,v1,alpha);
}
void maizo_video_gx_cover_tilt(const unsigned char *pixels,unsigned tw,
                               unsigned th,float x,float y,float w,float h,
                               float tilt,unsigned alpha){
 if(tw!=128||(th!=128&&th!=160&&th!=176)||w<=0||h<=0)return;
 if(alpha>255)alpha=255;
 float limit=w*0.18f;
 if(tilt>limit)tilt=limit;
 if(tilt< -limit)tilt= -limit;

 /* A shallow offset extrusion gives cover tiles depth without a costly
  * render-to-texture pass; the poster itself is a perspective-mapped quad. */
 maizo_video_gx_rect(x+3,y+4,w,h,0xff020604u,0xff020604u,
                     alpha>100?alpha-70:alpha/3);
 Texture *t=texture_for(pixels,tw,th);
 if(!t)return;
 texture_pipeline();
 GX_LoadTexObj(&t->texture,GX_TEXMAP0);
 GX_Begin(GX_QUADS,GX_VTXFMT0,4);
 GX_Position2f32(x+tilt,y);GX_Color4u8(255,255,255,(u8)alpha);
 GX_TexCoord2f32(0,0);
 GX_Position2f32(x+w+tilt,y);GX_Color4u8(255,255,255,(u8)alpha);
 GX_TexCoord2f32(1,0);
 GX_Position2f32(x+w-tilt,y+h);GX_Color4u8(255,255,255,(u8)alpha);
 GX_TexCoord2f32(1,1);
 GX_Position2f32(x-tilt,y+h);GX_Color4u8(255,255,255,(u8)alpha);
 GX_TexCoord2f32(0,1);
 GX_End();
 /* A thin highlight on the leading edge sells the glass/card separation. */
 maizo_video_gx_rect(x+tilt,y,w,1.0f,0xffd9ffe0u,0xffd9ffe0u,
                     alpha>180?45:22);
}
void maizo_video_gx_icon(const unsigned char *pixels,unsigned tw,unsigned th,
                         float x,float y,float w,float h){
 if(tw!=128||(th!=160&&th!=176))return;
 draw_texture(pixels,tw,th,x,y,w,h);
}
void maizo_video_gx_present(void *xfb,int *is_visible){
 if(!initialized||!mode||!xfb)return;
 GX_CopyDisp(xfb,GX_FALSE);
 GX_DrawDone();
 VIDEO_SetNextFramebuffer(xfb);
 if(is_visible&&!*is_visible){VIDEO_SetBlack(FALSE);*is_visible=1;}
 VIDEO_Flush();
 VIDEO_WaitVSync();
}
void maizo_video_gx_finish(void){
 if(!initialized)return;
 GX_Flush();
 GX_DrawDone();
 VIDEO_SetBlack(TRUE);
 VIDEO_Flush();
 VIDEO_WaitVSync();
}
void maizo_video_gx_forget(const void *pixels){
 if(!pixels)return;
 for(unsigned i=0;i<GX_TEXTURES;i++)
  if(textures[i].pixels==pixels){
   textures[i].pixels=NULL;
   textures[i].width=textures[i].height=textures[i].last=0;
   GX_InvalidateTexAll();
  }
}
