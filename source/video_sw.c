/* MAIZO CPU/YUYV VI backend and safe fallback.
 * Wii XFB is an uncached YUYV 4:2:2 buffer, not a linear RGB surface.
 * The experimental GX path is isolated in video_gx.c and never selected
 * unless the user opts in from global settings.
 */
#include "app.h"
#include "video_sw.h"
#include "video_gx.h"
#include "prim_budget.h"
#include <ogc/video.h>
#include <string.h>
#include <ogc/system.h>
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
/* Own a writable mode snapshot: the shared preferred template must never
 * be mutated because it is reused by libogc and other homebrew code. */
static GXRModeObj video_mode,boot_video_mode;
static GXRModeObj *mode;
static unsigned original_vi_width=640,original_vi_x=40;
static void *buffers[2];
static int back=0, visible=0;
static int cal_x=0,cal_y=0;
static unsigned cal_w=100,cal_h=100;
static int force_vi704=0;
static unsigned frontend_tv=0,frontend_selection=0;
static int gx_active=0;
static void apply_vi_geometry(void);
/* Frontend output only. Other DOLs reconfigure the VI on their own. */
int maizo_video_frontend_select(unsigned selection){
 if(!mode||selection>2)return 0;
 video_mode=boot_video_mode;
 frontend_selection=selection;
 /* The TV standard is independent of native 240p/480i selection.
  * Do not reallocate XFBs when switching: preserve the preferred
  * framebuffer geometry, just change VI encoder and center active lines.
  * Never turn component progressive output into an interlaced mode. */
 if(frontend_tv && ((video_mode.viTVMode&3u)!=VI_PROGRESSIVE)){
  const GXRModeObj *reference=NULL;
  switch(frontend_tv){
   case 1:reference=&TVNtsc480IntDf;break;
   case 2:reference=&TVPal576IntDfScale;break;
   case 3:reference=&TVEurgb60Hz480IntDf;break;
   case 4:reference=&TVMpal480IntDf;break;
  }
  if(reference){
   video_mode.viTVMode=(reference->viTVMode&~3u)|(video_mode.viTVMode&3u);
   unsigned lines=frontend_tv==2?576u:480u;
   if(video_mode.viHeight>lines)video_mode.viHeight=lines;
   video_mode.viYOrigin=(u16)((lines-video_mode.viHeight)/2u);
  }
 }
 if(selection==1){
  video_mode.viTVMode=(video_mode.viTVMode&~3u)|VI_INTERLACE;
  video_mode.xfbMode=VI_XFBMODE_DF;
 }else if(selection==2){
  video_mode.viTVMode=(video_mode.viTVMode&~3u)|VI_NON_INTERLACE;
  video_mode.viHeight/=2;
  video_mode.xfbHeight/=2;
  video_mode.efbHeight/=2;
  video_mode.viYOrigin/=2;
  video_mode.xfbMode=VI_XFBMODE_SF;
  video_mode.field_rendering=0;
 }
 original_vi_width=video_mode.viWidth;
 original_vi_x=video_mode.viXOrigin;
 apply_vi_geometry();
 maizo_video_gx_configure(mode);
 return 1;
}
void maizo_video_frontend_tv_select(unsigned standard){
 frontend_tv=standard<=4?standard:0;
 if(mode)maizo_video_frontend_select(frontend_selection);
}
/* Geometry is not just a framebuffer crop: the video interface itself
 * outputs a wider active region. This can remove overscan/black side bands
 * that drawing wider inside an unchanged 640px VI window cannot touch.
 * Other DOLs reconfigure VI themselves and are NOT affected. */
static void apply_vi_geometry(void){
 if(!mode)return;
 unsigned width=force_vi704?704u:original_vi_width*cal_w/100u;
 if(width<512u)width=512u;
 if(width>704u)width=704u; /* <= Wii VI 720 active-pixel ceiling */
 int center=(int)original_vi_x+(int)original_vi_width/2;
 int x=center-(int)width/2+cal_x;
 if(x<0)x=0;
 if(x>720-(int)width)x=720-(int)width;
 mode->viWidth=(u16)width;
 mode->viXOrigin=(u16)x;
 VIDEO_Configure(mode);
 VIDEO_Flush();
}
void maizo_video_force_vi704(int enabled){
 force_vi704=!!enabled;
 apply_vi_geometry();
}
void maizo_video_set_calibration(int x,int y,unsigned w,unsigned h){
 cal_x=x<-50?-50:x>50?50:x;
 cal_y=y<-50?-50:y>50?50:y;
 cal_w=w<70?70:w>130?130:w;
 cal_h=h<70?70:h>130?130:h;
 apply_vi_geometry();
}
int maizo_video_backend_active(void){return gx_active;}
void maizo_video_clear(void){
 mz_prim_global_count(MZ_PRIM_CLEAR,640,480);
 if(!mode||!buffers[back])return;
 if(gx_active){
  maizo_video_gx_rect(0,0,640,480,0xff000000u,0xff000000u,255);
  return;
 }
 uint32_t *dst=(uint32_t *)buffers[back];
 size_t count=((size_t)mode->fbWidth*mode->xfbHeight)/2u;
 for(size_t i=0;i<count;i++)dst[i]=0x10801080u;
}
static int limit8(int value){return value<0?0:value>255?255:value;}
static uint32_t yuyv_pair(int r0,int g0,int b0,int r1,int g1,int b1){
 int y0=16+((66*r0+129*g0+25*b0+128)>>8);
 int y1=16+((66*r1+129*g1+25*b1+128)>>8);
 int u=128+((-38*(r0+r1)-74*(g0+g1)+112*(b0+b1)+256)>>9);
 int v=128+((112*(r0+r1)-94*(g0+g1)-18*(b0+b1)+256)>>9);
 return ((uint32_t)limit8(y0)<<24)|((uint32_t)limit8(u)<<16)|
        ((uint32_t)limit8(y1)<<8)|(uint32_t)limit8(v);
}
/* Keep the untouched neighbor's luma when a 1px font/edge falls on
 * just half of a YUYV pair. Both pixels still share chroma as required. */
static void set_pair(uint32_t *dest,int pair,int x0,int x1,uint32_t color){
 int left=pair*2;
 if(left>=x0&&left+1<x1)dest[pair]=color;
 else if(left>=x0)
  dest[pair]=(dest[pair]&0x0000ff00u)|(color&0xffff00ffu);
 else
  dest[pair]=(dest[pair]&0xff000000u)|(color&0x00ffffffu);
}
static void rect_coords(float x,float y,float w,float h,
                        int *x0,int *y0,int *x1,int *y1){
 float sx=mode->fbWidth/640.0f;
 float sy=mode->xfbHeight/480.0f;
 /* X width and offset are handled at the real VI output stage;
  * applying them here as well would double-scale and clip the canvas. */
 *x0=(int)(x*sx+0.5f);
 *x1=(int)((x+w)*sx+0.5f);
 *y0=(int)((240.0f+(y-240.0f)*cal_h/100.0f+cal_y)*sy+0.5f);
 *y1=(int)((240.0f+(y+h-240.0f)*cal_h/100.0f+cal_y)*sy+0.5f);
 if(*x0<0)*x0=0;
 if(*y0<0)*y0=0;
 if(*x1<0)*x1=0;
 if(*y1<0)*y1=0;
 if(*x1>(int)mode->fbWidth)*x1=mode->fbWidth;
 if(*y1>(int)mode->xfbHeight)*y1=mode->xfbHeight;
}
int maizo_video_init(void){
 VIDEO_Init();
 GXRModeObj *preferred=VIDEO_GetPreferredMode(NULL);
 if(!preferred||!preferred->fbWidth||!preferred->xfbHeight||
    (preferred->fbWidth&1))return 0;
 video_mode=*preferred;
 boot_video_mode=*preferred;
 mode=&video_mode;
 original_vi_width=mode->viWidth;
 original_vi_x=mode->viXOrigin;
 buffers[0]=MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
 buffers[1]=MEM_K0_TO_K1(SYS_AllocateFramebuffer(mode));
 if(!buffers[0]||!buffers[1])return 0;
 back=0;visible=0;
 apply_vi_geometry();
 VIDEO_SetBlack(TRUE);
 VIDEO_Flush();
 VIDEO_WaitVSync();
 return 1;
}
int maizo_video_backend_select(unsigned backend){
 if(!mode||backend>1)return 0;
 if(backend==1){
  if(!buffers[0]||!buffers[1])return 0;
  VIDEO_SetBlack(TRUE);
  VIDEO_Flush();
  VIDEO_Configure(mode);
  if(!maizo_video_gx_init(mode,buffers[0],buffers[1])){
   VIDEO_SetBlack(FALSE);
   VIDEO_Flush();
   return 0;
  }
  gx_active=1;back=0;visible=0;
  return 1;
 }
 if(gx_active)maizo_video_gx_finish();
 gx_active=0;back=0;visible=0;
 VIDEO_Configure(mode);
 VIDEO_Flush();
 VIDEO_SetBlack(TRUE);
 return 1;
}
void maizo_video_rect(float x,float y,float w,float h,unsigned a,unsigned b){
 mz_prim_global_count(MZ_PRIM_RECT,w,h);
 if(gx_active){
  float yy=240.0f+(y-240.0f)*cal_h/100.0f+cal_y;
  maizo_video_gx_rect(x,yy,w,h*cal_h/100.0f,a,b,255);
  return;
 }
 if(!mode||w<=0||h<=0)return;
 int x0,y0,x1,y1;
 rect_coords(x,y,w,h,&x0,&y0,&x1,&y1);
 if(x0>=x1||y0>=y1)return;
 int height=y1-y0;
 int ar=(a>>16)&255,ag=(a>>8)&255,ab=a&255;
 int br=(b>>16)&255,bg=(b>>8)&255,bb=b&255;
 /* The UI has thousands of solid rectangles (especially tiny font
  * pixels). Color conversion and 3 divisions per scanline for each solid
  * rectangle were unnecessary. Convert solid colors exactly once. */
 const int solid=a==b;
 const uint32_t solid_color=yuyv_pair(ar,ag,ab,ar,ag,ab);
 for(int py=y0;py<y1;py++){
  uint32_t color=solid_color;
  if(!solid){
   int row=py-y0;
   int r=(ar*(height-row)+br*row)/height;
   int g=(ag*(height-row)+bg*row)/height;
   int bl=(ab*(height-row)+bb*row)/height;
   color=yuyv_pair(r,g,bl,r,g,bl);
  }
  uint32_t *dest=(uint32_t *)((uint8_t *)buffers[back]+
                             (size_t)py*mode->fbWidth*2u);
  for(int pair=x0/2;pair<(x1+1)/2;pair++)
   set_pair(dest,pair,x0,x1,color);
 }
}
void maizo_video_rect_alpha(float x,float y,float w,float h,
                            unsigned color,unsigned alpha){
 mz_prim_global_count(MZ_PRIM_ALPHA,w,h);
 if(alpha>255)alpha=255;
 if(gx_active){
  float yy=240.0f+(y-240.0f)*cal_h/100.0f+cal_y;
  maizo_video_gx_rect(x,yy,w,h*cal_h/100.0f,color,color,alpha);
  return;
 }
 if(!mode||!buffers[back]||!alpha||w<=0||h<=0)return;
 int x0,y0,x1,y1;rect_coords(x,y,w,h,&x0,&y0,&x1,&y1);
 if(x0>=x1||y0>=y1)return;
 int fg[3]={(int)((color>>16)&255u),(int)((color>>8)&255u),(int)(color&255u)};
 unsigned inverse=255u-alpha;
 uint32_t overlay=yuyv_pair(fg[0],fg[1],fg[2],fg[0],fg[1],fg[2]);
 for(int py=y0;py<y1;py++){
  uint32_t *dest=(uint32_t*)((uint8_t*)buffers[back]+
                             (size_t)py*mode->fbWidth*2u);
  for(int pair=x0/2;pair<(x1+1)/2;pair++){
   uint32_t original=dest[pair];
   int left=pair*2,right=left+1;
   int y0v=(int)(original>>24)&255,y1v=(int)(original>>8)&255;
   if(left>=x0&&left<x1)
    y0v=(y0v*(int)inverse+((int)(overlay>>24)&255)*(int)alpha+127)/255;
   if(right>=x0&&right<x1)
    y1v=(y1v*(int)inverse+((int)(overlay>>8)&255)*(int)alpha+127)/255;
   int u=(int)(original>>16)&255,v=(int)original&255;
   u=(u*(int)inverse+((int)(overlay>>16)&255)*(int)alpha+127)/255;
   v=(v*(int)inverse+((int)overlay&255)*(int)alpha+127)/255;
   dest[pair]=((uint32_t)y0v<<24)|((uint32_t)u<<16)|
              ((uint32_t)y1v<<8)|(uint32_t)v;
  }
 }
}
void maizo_video_cover_uv(const unsigned char *source,unsigned tex_w,unsigned tex_h,
                       float x,float y,float w,float h,
                       float u0,float v0,float u1,float v1){
 mz_prim_global_count(MZ_PRIM_COVER,w,h);
 if(gx_active){
  float yy=240.0f+(y-240.0f)*cal_h/100.0f+cal_y;
  maizo_video_gx_cover_uv(source,tex_w,tex_h,x,yy,w,h*cal_h/100.0f,
                          u0,v0,u1,v1);
  return;
 }
 if(!mode||!source||tex_w!=128||(tex_h!=128&&tex_h!=160&&tex_h!=176)||w<=0||h<=0)return;
 int x0,y0,x1,y1;
 rect_coords(x,y,w,h,&x0,&y0,&x1,&y1);
 if(x0>=x1||y0>=y1)return;
 /* Wii VI framebuffer <=720px. Precalculate the horizontal nearest-neighbor
  * coordinate once per cover instead of dividing twice for every pixel
  * on every scanline (tens of thousands of divisions per card). */
 unsigned char tex_x[720];
 const int width=(int)mode->fbWidth;
 if(width>720)return;
 for(int px=x0;px<x1;px++){
  float fu=u0+(u1-u0)*(float)(px-x0)/(float)(x1-x0);
  int tx=(int)(fu*128.0f);
  tex_x[px]=(unsigned char)(tx<0?0:tx>127?127:tx);
 }
 if(x0&1)tex_x[x0-1]=0;
 if((x1&1)&&x1<width)tex_x[x1]=127;
 /* MZG1 files store 128x160 (legacy) or 128x176 GX 4x4 tiles.
  * We decode directly to YUYV, so existing saved covers stay compatible. */
 for(int py=y0;py<y1;py++){
  float fv=v0+(v1-v0)*(float)(py-y0)/(float)(y1-y0);
  int ty=(int)(fv*(float)tex_h);
  if(ty<0)ty=0;
  if(ty>=(int)tex_h)ty=(int)tex_h-1;
  uint32_t *dest=(uint32_t *)((uint8_t *)buffers[back]+
                             (size_t)py*mode->fbWidth*2u);
  for(int pair=x0/2;pair<(x1+1)/2;pair++){
   int rgb[2][3];
   for(int side=0;side<2;side++){
    int px=pair*2+side;
    int tx=tex_x[px];
    int base=((ty/4)*32+tx/4)*64+
             (((ty&3)*4+(tx&3))*2);
    rgb[side][0]=source[base+1];
    rgb[side][1]=source[base+32];
    rgb[side][2]=source[base+33];
   }
   set_pair(dest,pair,x0,x1,
            yuyv_pair(rgb[0][0],rgb[0][1],rgb[0][2],
                      rgb[1][0],rgb[1][1],rgb[1][2]));
  }
 }
}
/* Alpha cover: GX modulates vertex alpha for the fanart crossfade.
 * The VI/YUYV fallback deliberately draws opaque here (a 640x480
 * software blend would blow its frame budget); ui.c gives VI the
 * same perceived transition with a dark veil instead. */
void maizo_video_cover_uv_alpha(const unsigned char *source,unsigned tex_w,
                            unsigned tex_h,float x,float y,float w,float h,
                            float u0,float v0,float u1,float v1,
                            unsigned alpha){
 if(gx_active)mz_prim_global_count(MZ_PRIM_COVER,w,h);
 if(gx_active){
  float yy=240.0f+(y-240.0f)*cal_h/100.0f+cal_y;
  maizo_video_gx_cover_uv_alpha(source,tex_w,tex_h,x,yy,w,
                                h*cal_h/100.0f,u0,v0,u1,v1,alpha);
  return;
 }
 (void)alpha;
 maizo_video_cover_uv(source,tex_w,tex_h,x,y,w,h,u0,v0,u1,v1);
}
void maizo_video_cover(const unsigned char *source,unsigned tex_w,unsigned tex_h,
                       float x,float y,float w,float h){
 maizo_video_cover_uv(source,tex_w,tex_h,x,y,w,h,0,0,1,1);
}
void maizo_video_cover_tilt(const unsigned char *source,unsigned tex_w,
                            unsigned tex_h,float x,float y,float w,float h,
                            float tilt,unsigned alpha){
 if(gx_active)mz_prim_global_count(MZ_PRIM_COVER,w,h);
 if(gx_active){
  float yy=240.0f+(y-240.0f)*cal_h/100.0f+cal_y;
  maizo_video_gx_cover_tilt(source,tex_w,tex_h,x,yy,w,
                            h*cal_h/100.0f,tilt,alpha);
  return;
 }
 maizo_video_cover(source,tex_w,tex_h,x,y,w,h);
}
/* Small alpha-aware navigation sprites. Blend each source pixel with the
 * current YUYV framebuffer, leaving transparent areas untouched. */
void maizo_video_icon(const unsigned char *src,unsigned tw,unsigned th,
                      float x,float y,float w,float h){
 mz_prim_global_count(MZ_PRIM_ICON,w,h);
 if(gx_active){
  float yy=240.0f+(y-240.0f)*cal_h/100.0f+cal_y;
  maizo_video_gx_icon(src,tw,th,x,yy,w,h*cal_h/100.0f);
  return;
 }
 if(!mode||!src||tw!=128||(th!=160&&th!=176)||w<=0||h<=0)return;
 int x0,y0,x1,y1;rect_coords(x,y,w,h,&x0,&y0,&x1,&y1);
 if(x0>=x1||y0>=y1)return;
 for(int py=y0;py<y1;py++){
  int ty=(py-y0)*(int)th/(y1-y0);
  uint32_t *line=(uint32_t*)((uint8_t*)buffers[back]+(size_t)py*mode->fbWidth*2u);
  for(int pair=x0/2;pair<(x1+1)/2;pair++){
   uint32_t bg=line[pair];
   int u=(int)((bg>>16)&255)-128,v=(int)(bg&255)-128;
   int rgb[2][3],changed=0;
   for(int side=0;side<2;side++){
    int px=pair*2+side,yv=(int)((bg>>(side?8:24))&255)-16;
    if(yv<0)yv=0;
    int old[3]={
     limit8((298*yv+409*v+128)>>8),
     limit8((298*yv-100*u-208*v+128)>>8),
     limit8((298*yv+516*u+128)>>8)
    };
    rgb[side][0]=old[0];rgb[side][1]=old[1];rgb[side][2]=old[2];
    if(px<x0||px>=x1)continue;
    int tx=(px-x0)*(int)tw/(x1-x0);
    int offset=((ty/4)*32+tx/4)*64+(((ty&3)*4+(tx&3))*2);
    int alpha=src[offset];
    if(alpha==0)continue;
    changed=1;
    const int col[3]={src[offset+1],src[offset+32],src[offset+33]};
    for(int c=0;c<3;c++)rgb[side][c]=(col[c]*alpha+old[c]*(255-alpha)+127)/255;
   }
   if(changed)line[pair]=yuyv_pair(rgb[0][0],rgb[0][1],rgb[0][2],
                                   rgb[1][0],rgb[1][1],rgb[1][2]);
  }
 }
}
void maizo_video_present(void){
 if(gx_active){
  maizo_video_gx_present(buffers[back],&visible);
  back^=1;
  return;
 }
 VIDEO_SetNextFramebuffer(buffers[back]);
 if(!visible){VIDEO_SetBlack(FALSE);visible=1;}
 VIDEO_Flush();
 VIDEO_WaitVSync();
 back^=1;
}
void maizo_video_fade_out(unsigned frames){
 if(!mode||!buffers[0]||!buffers[1]){
  maizo_video_shutdown();return;
 }
 if(!frames)frames=1;
 if(gx_active){
  for(unsigned frame=1;frame<=frames;frame++){
   unsigned remaining=frames-frame+1;
   unsigned alpha=(255u+remaining-1u)/remaining;
   maizo_video_rect_alpha(0,-500,640,1500,0xff070b10u,alpha);
   maizo_video_present();
  }
  maizo_video_shutdown();
  return;
 }
 size_t bytes=(size_t)mode->fbWidth*mode->xfbHeight*2u;
 unsigned source=visible?(unsigned)(back^1):0u;
 void *snapshot=malloc(bytes);
 if(snapshot){
  memcpy(snapshot,buffers[source],bytes);
  for(unsigned frame=1;frame<=frames;frame++){
   memcpy(buffers[back],snapshot,bytes);
   maizo_video_rect_alpha(0,-500,640,1500,0xff070b10u,
                          frame*255u/frames);
   maizo_video_present();
  }
  free(snapshot);
 }
 maizo_video_shutdown();
}
void maizo_video_forget_texture(const void *pixels){
 maizo_video_gx_forget(pixels);
}
void maizo_video_shutdown(void){
 if(gx_active)maizo_video_gx_finish();
 VIDEO_SetBlack(TRUE);VIDEO_Flush();VIDEO_WaitVSync();
}
