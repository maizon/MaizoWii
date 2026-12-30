/* MAIZO Wii: full-width, gamepad-first catalog UI.
 * 4:3 CRT logical canvas 640x480. Drawing goes through the VI/GX backend API.
 * Library layouts include the legacy carousel and modern console dashboard. */
#include "app.h"
#include "video_sw.h"
#include "cover_download.h"
#include "font8x8.h"
#include "ui_font.h"
#include "prim_budget.h"
#include "net_trust.h"
#include "cover_transport.h"
#include <stdint.h>
extern uint64_t gettime(void); /* compat_time.c TB counter */
static unsigned prim_now_us(void){return (unsigned)(gettime()/60u);}
#include "i18n.h"
#include "notice.h"
#include "detail_notes.h"
#include <asndlib.h>
#include <math.h>
#include <string.h>
#include <stdio.h>

static unsigned ink=0xfff7f8fau,muted=0xffabbac5u,base=0xff10151au;
static unsigned surface=0xff202b31u,card=0xff27333au,accent=0xff82afb2u;
static int modern_typography;static float text_scale=1.0f;
static unsigned mix_rgb(unsigned a,unsigned b,unsigned strength);
static void quad(float x,float y,float w,float h,unsigned a,unsigned b){
 maizo_video_rect(x,y,w,h,a,b);
}
/* True rounded silhouette on the software VI renderer. The old 3-quad
 * approximation cut the four corners off as visible square steps.
 * Curved 1px bands preserve the card's size and work on interlaced CRT. */
static void rounded(float x,float y,float w,float h,unsigned color){
 if(w<=0||h<=0)return;
 int r=10;
 if(r>(int)h/2-1)r=(int)h/2-1;
 if(r>(int)w/2-1)r=(int)w/2-1;
 if(r<2){quad(x,y,w,h,color,color);return;}
 quad(x,y+r,w,h-2*r,color,color);
 for(int row=0;row<r;row++){
  int dy=r-1-row;
  int dx=r;
  while(dx>0&&dx*dx+dy*dy>r*r)dx--;
  int inset=r-dx;
  quad(x+inset,y+row,w-2*inset,1,color,color);
  quad(x+inset,y+h-row-1,w-2*inset,1,color,color);
 }
}
static void rounded_alpha(float x,float y,float w,float h,
                          unsigned color,unsigned alpha){
 if(w<=0||h<=0||!alpha)return;
 int r=10;
 if(r>(int)h/2-1)r=(int)h/2-1;
 if(r>(int)w/2-1)r=(int)w/2-1;
 if(r<2){maizo_video_rect_alpha(x,y,w,h,color,alpha);return;}
 maizo_video_rect_alpha(x,y+r,w,h-2*r,color,alpha);
 for(int row=0;row<r;row++){
  int dy=r-1-row,dx=r;
  while(dx>0&&dx*dx+dy*dy>r*r)dx--;
  int inset=r-dx;
  maizo_video_rect_alpha(x+inset,y+row,w-2*inset,1,color,alpha);
  maizo_video_rect_alpha(x+inset,y+h-row-1,w-2*inset,1,color,alpha);
 }
}
static unsigned char ascii(unsigned char first,unsigned char last){
 if(first!=0xc3)return '?';
 if(last>=0x80&&last<=0x85)return 'A';
 if(last>=0xa0&&last<=0xa5)return 'a';
 if(last==0x87)return 'C';if(last==0xa7)return 'c';
 if(last>=0x88&&last<=0x8b)return 'E';
 if(last>=0xa8&&last<=0xab)return 'e';
 if(last>=0x8c&&last<=0x8f)return 'I';
 if(last>=0xac&&last<=0xaf)return 'i';
 if(last==0x91)return 'N';if(last==0xb1)return 'n';
 if(last>=0x92&&last<=0x96)return 'O';
 if(last>=0xb2&&last<=0xb6)return 'o';
 if(last>=0x99&&last<=0x9c)return 'U';
 if(last>=0xb9&&last<=0xbc)return 'u';
 return '?';
}
/* ---- Anti-aliased typography (GX and VI identical) ----
 * Glyphs are 4-bit coverage (include/ui_font.h). Runs of equal
 * coverage become one alpha rect; maizo_video_rect_alpha blends the
 * same way on GX (vertex alpha) and on the VI/YUYV fallback
 * (software blend), so text is smooth at 480p and, thanks to light
 * hinting plus a gentle alpha lift on mid levels, still legible on
 * an interlaced CRT. UTF-8 is decoded for real: accented game names
 * keep their accents instead of folding to the base letter. */
static unsigned text_alpha=255;
static const unsigned char coverage_alpha[16]={
 0,26,48,70,92,112,132,150,168,184,198,212,226,238,248,255
};
static int glyph_index(unsigned codepoint){
 if(codepoint>=32&&codepoint<=126)return (int)codepoint-32;
 if(codepoint>=0xc0&&codepoint<=0xff)
  return MAIZO_FONT_ASCII_GLYPHS+6+(int)codepoint-0xc0;
 for(int i=0;i<MAIZO_FONT_GLYPHS-MAIZO_FONT_ASCII_GLYPHS;i++)
  if(maizo_font_extra_codepoints[i]==codepoint)
   return MAIZO_FONT_ASCII_GLYPHS+i;
 return '?' -32;
}
/* Decode one UTF-8 codepoint; returns bytes consumed (1 on error). */
static int utf8_decode(const char*s,unsigned*codepoint){
 unsigned char c=(unsigned char)s[0];
 if(c<0x80){*codepoint=c;return 1;}
 if((c&0xe0)==0xc0&&(s[1]&0xc0)==0x80){
  *codepoint=((unsigned)(c&0x1f)<<6)|((unsigned char)s[1]&0x3f);
  return 2;
 }
 if((c&0xf0)==0xe0&&(s[1]&0xc0)==0x80&&(s[2]&0xc0)==0x80){
  *codepoint=((unsigned)(c&0x0f)<<12)|
             (((unsigned char)s[1]&0x3f)<<6)|((unsigned char)s[2]&0x3f);
  return 3;
 }
 *codepoint='?';return 1;
}
static void modern_txt(float x,float y,const char*s,float scale,
                       unsigned col,int max,int bold){
 const uint8_t (*glyphs)[MAIZO_FONT_HEIGHT][MAIZO_FONT_ROW_BYTES]=
  bold?maizo_font_bold:maizo_font_regular;
 const uint8_t *widths=bold?maizo_font_bold_width:maizo_font_regular_width;
 const int8_t *left=bold?maizo_font_bold_left:maizo_font_regular_left;
 const uint8_t *advance=bold?maizo_font_bold_advance:maizo_font_regular_advance;
 for(int n=0;s&&*s&&n<max;n++){
  unsigned codepoint;int bytes=utf8_decode(s,&codepoint);s+=bytes;
  if(codepoint<32)codepoint='?';
  unsigned index=(unsigned)glyph_index(codepoint);
  for(int row=0;row<MAIZO_FONT_HEIGHT;row++){
   const uint8_t *bits=glyphs[index][row];
   int column=0;
   while(column<widths[index]){
    unsigned level=(column&1)?(bits[column/2]&15u):(bits[column/2]>>4);
    if(!level){column++;continue;}
    int start=column;
    while(column<widths[index]&&
          ((column&1)?(bits[column/2]&15u):(bits[column/2]>>4))==level)
     column++;
    unsigned alpha=coverage_alpha[level]*text_alpha/255u;
    float rx=x+(left[index]+start)*scale,ry=y+row*scale;
    float rw=(column-start)*scale;
    if(alpha>=255)quad(rx,ry,rw,scale,col,col);
    else if(alpha)maizo_video_rect_alpha(rx,ry,rw,scale,col,alpha);
   }
  }
  x+=advance[index]*scale;
 }
}
/* Real proportional measurement (advance widths), for centring and
 * ellipsis truncation instead of character-count guesses. */
static float txt_width(const char*s,float scale,int bold){
 const uint8_t *advance=bold?maizo_font_bold_advance:maizo_font_regular_advance;
 float width=0;
 for(int n=0;s&&*s&&n<96;n++){
  unsigned codepoint;s+=utf8_decode(s,&codepoint);
  if(codepoint<32)codepoint='?';
  width+=advance[glyph_index(codepoint)]*scale;
 }
 return width;
}
/* Draw text truncated with a real ellipsis to fit max_width pixels. */
static void clipped_fit(float x,float y,const char*s,float z,
                        unsigned col,float max_width,int bold){
 if(!s)return;
 if(txt_width(s,z,bold)<=max_width){modern_txt(x,y,s,z,col,96,bold);return;}
 char buf[128];int len=0;
 float ellipsis=txt_width("\xe2\x80\xa6",z,bold);
 while(s[len]&&len<120){
  unsigned codepoint;int bytes=utf8_decode(s+len,&codepoint);
  char trial[132];memcpy(trial,s,(size_t)len+bytes);trial[len+bytes]=0;
  if(txt_width(trial,z,bold)+ellipsis>max_width)break;
  len+=bytes;
 }
 memcpy(buf,s,(size_t)len);
 memcpy(buf+len,"\xe2\x80\xa6",4);
 modern_txt(x,y,buf,z,col,96,bold);
}
static void txt(float x,float y,const char *s,float scale,unsigned col,int max){
 if(scale<1.0f)scale*=text_scale; /* AC-06 large text for small labels */
 if(modern_typography){modern_txt(x,y,s,scale,col,max,0);return;}
 for(int n=0;s&&*s&&n<max;s++,n++){
  unsigned char ch=(unsigned char)*s;
  if(ch==0xc3&&s[1]){ch=ascii(ch,(unsigned char)s[1]);s++;}
  else if(ch>127)ch='?';
  for(int row=0;row<8;row++)
   for(int bit=0;bit<8;bit++)
    if(font8x8_basic[ch][row]&(1u<<bit))
     quad(x+bit*scale,y+row*scale,scale,scale,col,col);
  x+=8.0f*scale;
 }
}
static void label(float x,float y,const char*s,float z,unsigned col){txt(x,y,s,z,col,80);}
static void clipped(float x,float y,const char*s,float z,unsigned col,int max){
 txt(x,y,s,z,col,max);
}
static void title_text(float x,float y,const char*s,float z,unsigned col){
 if(modern_typography){
  unsigned saved=text_alpha;
  text_alpha=saved*150u/255u;
  modern_txt(x+1.0f,y+2.0f,s,z,0xff000000u,80,1);
  text_alpha=saved;
  modern_txt(x,y,s,z,col,80,1);
  return;
 }
 txt(x+(z>1?2:1),y+(z>1?2:1),s,z,0xff000000u,80);
 txt(x,y,s,z,col,80);
}
static void panel(float x,float y,float w,float h,unsigned fill){
 if(modern_typography){
  rounded_alpha(x+3,y+6,w,h,0xff010403u,104);
  rounded_alpha(x,y,w,h,0xff0c1a11u,168);
  rounded_alpha(x+1,y+1,w-2,h-2,fill,34);
  maizo_video_rect_alpha(x+w*0.58f,y+2,w*0.40f,h-4,accent,13);
  rounded_alpha(x+10,y+1,w-20,1,0xffeaffeeu,58);
  rounded_alpha(x+1,y+8,2,h-16,accent,118);
  rounded_alpha(x+10,y+h-2,w-20,1,accent,44);
  return;
 }
 rounded_alpha(x,y,w,h,fill,226);
 quad(x+10,y,w-20,1,mix_rgb(fill,accent,44),mix_rgb(fill,accent,44));
}

/* ---- Series X / PS5 style dashboard language (layout MODERNO) ----
 * Everything below is procedural: layered alpha glass, soft glow,
 * reflections and particles drawn with the existing rect/cover
 * primitives, so it renders identically on the hardware renderer
 * and degrades safely on the software VI fallback. No allocation,
 * no file I/O, bounded primitive counts per frame. */
/* ---- Motion language (Xbox/PS5 feel at Wii cost) ----
 * One easing curve everywhere: cubic ease-out, ~200 ms for focus,
 * ~230 ms for pages, ~270 ms for the fanart crossfade. State is a
 * handful of statics keyed by what is focused, updated once per
 * frame in ui_draw(); drawing code only reads focus_anim (0..1,
 * already eased) and focus_dir. No allocation, no timers, and the
 * same maths on GX and VI so both renderers move identically. */
static unsigned anim_frame;
static int motion_reduced; /* AC-07 calm mode */
static float focus_anim=1.0f;
static int focus_dir=1;
static float page_anim=1.0f;
static float ease_out_cubic(float t){
 if(t<0)t=0;
 if(t>1)t=1;
 float u=1.0f-t;return 1.0f-u*u*u;
}
static void motion_update(const State*u){
 if(motion_reduced){anim_frame=(unsigned)u->frame;focus_anim=1.0f;page_anim=1.0f;return;}
 anim_frame=(unsigned)u->frame;
 static int last_focus_key=-1;static unsigned focus_since;
 static int last_page=-1;static unsigned page_since;
 int key=((int)u->page<<24)|((int)u->system<<16)|
         ((u->selected&0xff)<<8)|(u->menu_row&0xff);
 key^=(u->settings_row&0xff)<<4^(u->search_index&0xff);
 key^=(u->covers_row&0xff)<<12^(u->calibration_row&0xff)<<20;
 key^=((u->home_row&3)<<28)|((u->home_card&7)<<25);
 if(key!=last_focus_key){
  focus_dir=(last_focus_key>=0&&key<last_focus_key)?-1:1;
  last_focus_key=key;focus_since=anim_frame;
 }
 focus_anim=ease_out_cubic((float)(anim_frame-focus_since)/12.0f);
 if((int)u->page!=last_page){last_page=(int)u->page;page_since=anim_frame;}
 page_anim=ease_out_cubic((float)(anim_frame-page_since)/14.0f);
}
/* Smooth list scrolling: when the visible window jumps (page jump,
 * long list), rows slide in from the travel direction instead of
 * teleporting. Returns a y offset to add to row positions. */
static float scroll_slide(const State*u,int value){
 if(motion_reduced)return 0;
 static int last_value=-100000,last_page=-1,dir=1;
 static unsigned since;
 if((int)u->page!=last_page){last_page=(int)u->page;last_value=value;}
 if(value!=last_value){
  dir=value>last_value?1:-1;last_value=value;since=anim_frame;
 }
 float t=ease_out_cubic((float)(anim_frame-since)/10.0f);
 return (1.0f-t)*16.0f*(float)dir;
}
static unsigned focus_pulse(unsigned frame){
 if(motion_reduced)return 0;
 /* Slow breathing glow, ~2.4 s period at 60 Hz. */
 float v=0.5f+0.5f*sinf((float)frame*0.043f);
 return (unsigned)(v*14.0f);
}
static void disc_alpha(int cx,int cy,int radius,unsigned color,unsigned alpha){
 if(radius<=0||!alpha)return;
 /* 3px bands: same soft look, a third of the primitives, and the
  * software VI fallback stays within its frame budget. */
 for(int dy=-radius;dy<=radius;dy+=3){
  int span=radius;
  while(span>0&&span*span+dy*dy>radius*radius)span--;
  maizo_video_rect_alpha((float)(cx-span),(float)(cy+dy),
                         (float)(span*2+1),3.0f,color,alpha);
 }
}
static void glass(float x,float y,float w,float h,unsigned tint,unsigned alpha){
 /* PF-04 minimal tier: flat panel, glass layers shed first. */
 if(!mz_prim_allow(mz_prim_global_tier(),MZ_PRIM_FEAT_GLASS)){
  rounded_alpha(x,y,w,h,0xff0a1710u,alpha);return;
 }
 /* Frosted panel: drop shadow, translucent body, top light edge,
  * accent spine and a faint diagonal sheen. */
 rounded_alpha(x+3,y+6,w,h,0xff010403u,110);
 rounded_alpha(x,y,w,h,0xff0a1710u,alpha);
 rounded_alpha(x+1,y+1,w-2,h-2,tint,26);
 maizo_video_rect_alpha(x+w*0.58f,y+2,w*0.40f,h-4,tint,16);
 rounded_alpha(x+10,y+1,w-20,1,0xffeaffeeu,64);
 rounded_alpha(x+1,y+8,2,h-16,accent,120);
 rounded_alpha(x+10,y+h-2,w-20,1,accent,42);
}
static void glow_frame(float x,float y,float w,float h,unsigned color,
                       unsigned frame){
 /* PF-04 minimal tier: crisp border only, halo shed. */
 if(!mz_prim_allow(mz_prim_global_tier(),MZ_PRIM_FEAT_GLOW)){
  maizo_video_rect_alpha(x-2,y-2,w+4,2,0xfff4fbffu,200);
  maizo_video_rect_alpha(x-2,y+h,w+4,2,0xfff4fbffu,200);
  maizo_video_rect_alpha(x-2,y,2,h,0xfff4fbffu,200);
  maizo_video_rect_alpha(x+w,y,2,h,0xfff4fbffu,200);
  return;
 }
 unsigned pulse=focus_pulse(frame);
 /* The halo grows in with the focus animation, then breathes. */
 unsigned grow=(unsigned)(90.0f+165.0f*focus_anim);
 rounded_alpha(x-7,y-7,w+14,h+14,color,(18+pulse/3)*grow/255u);
 rounded_alpha(x-4,y-4,w+8,h+8,color,(34+pulse/2)*grow/255u);
 rounded_alpha(x-2,y-2,w+4,h+4,color,(150+pulse)*grow/255u);
 /* Crisp light border, the Xbox focus signature: obvious at 3 m
  * even over bright fanart, on GX and VI alike. */
 unsigned border=(unsigned)(120.0f+120.0f*focus_anim);
 maizo_video_rect_alpha(x-2,y-2,w+4,2,0xfff4fbffu,border);
 maizo_video_rect_alpha(x-2,y+h,w+4,2,0xfff4fbffu,border);
 maizo_video_rect_alpha(x-2,y,2,h,0xfff4fbffu,border);
 maizo_video_rect_alpha(x+w,y,2,h,0xfff4fbffu,border);
}
/* TOKENS (ecc_design_system): one spacing/radius/scrim language for
 * every dashboard surface -- Aurora coverflow, PS4 row, PS5 cards,
 * Xbox tiles, Guide overlay. Colours come from the theme table in
 * ui_draw(); surfaces must not invent new hex literals. */
#define TOK_RADIUS 10
#define TOK_GUTTER 28
#define TOK_CARD_GAP 9
#define TOK_DIM_UNFOCUSED 42
#define TOK_VEIL_BASE 64
#define TOK_FOCUS_LIFT 8
#define TOK_TITLE_SCALE 1.18f
#define TOK_META_CHIP_H 22
/* title_scrim: graduated dark veil behind text over fanart (PS5).
 * Stronger at the text baseline, feathered at the edges, so light
 * covers stay readable on CRT without hiding the art. */
static void title_scrim(float x,float y,float w,float h){
 for(int i=0;i<6;i++){
  unsigned a=(unsigned)(48+i*20);
  maizo_video_rect_alpha(x,y+h*(float)i/6.0f,w,h/6.0f+1,0xff020604u,a);
 }
}
static void cover_reflection(const Game*g,float x,float y,float w){
 if(!mz_prim_allow(mz_prim_global_tier(),MZ_PRIM_FEAT_REFLECTION))return;
 /* Mirrored sheen under a focused cover: the cover again, drowned
  * in a dark gradient so only a glossy hint survives. */
 if(!g)return;
 if(!cover_draw(g,x,y,w,8))return;
 for(int row=0;row<8;row++)
  maizo_video_rect_alpha(x,y+(float)row,w,1,0xff04100au,
                         150u+(unsigned)row*6u);
 maizo_video_rect_alpha(x,y,w,1,accent,90);
}
static void backdrop_orbs(unsigned frame,unsigned tint){
 if(motion_reduced)frame=0; /* static orbs, no particles/sweep drift */
 /* Big soft colour orbs + rising dust particles: the dynamic
  * wallpaper feel of current-gen dashboards, at Wii cost. */
 int drift=(int)(sinf((float)frame*0.006f)*18.0f);
 disc_alpha(548+drift,86,118,mix_rgb(tint,accent,60),20);
 disc_alpha(548+drift,86,74,mix_rgb(tint,accent,90),22);
 disc_alpha(66-drift,404,96,mix_rgb(tint,0xff0a2e1au,70),18);
 disc_alpha(66-drift,404,56,accent,14);
 if(motion_reduced)return; /* no particles, no sweep */
 if(!mz_prim_allow(mz_prim_global_tier(),MZ_PRIM_FEAT_PARTICLES))return;
 for(unsigned i=0;i<26;i++){
  unsigned seed=i*2654435761u;
  float px=(float)((seed>>8)%620u)+10.0f+
           sinf((float)frame*0.01f+(float)i)*6.0f;
  unsigned rise=(frame*(1u+(i%3u))/2u+(seed>>16)%480u)%480u;
  float py=478.0f-(float)rise;
  unsigned a=py<70.0f?8u:26u+(i%4u)*10u;
  maizo_video_rect_alpha(px,py,i%5u?2.0f:3.0f,i%5u?2.0f:3.0f,
                         i%4u?0xffd9ffe0u:accent,a);
 }
 /* Slow diagonal light sweep across the whole scene. */
 float sweep=(float)((frame*2u)%980u)-240.0f;
 for(int band=0;band<5;band++)
  maizo_video_rect_alpha(sweep+(float)band*14.0f,64,7,376,
                         0xffeaffeeu,band==2?13u:6u);
}

static const char *sys_short[SYSTEM_COUNT]={
 "WII","GC","PS1","SNES","NES","GBA","GBC","VID","HB"
};
static const char *layout_name[4]={"GRADE","LISTA","MODERNO","ORIGINAL"};
static const char *premium_themes[6]={"VIOLETA","TURQUESA","CORAL","GRAFITE","OLED","CLASSICO"};
static const char *sys_names[SYSTEM_COUNT]={
 "NINTENDO WII","GAMECUBE","PLAYSTATION","SUPER NINTENDO",
 "NINTENDO NES","GAME BOY ADV","GAME BOY","VIDEOS E MUSICAS","HOMEBREWS"
};
static int layout_of(const Config*c){return c->layout<4?(int)c->layout:2;}
static System ui_scope(const State*u){
 return u->search_global?SYSTEM_COUNT:u->system;
}
static int count_items(const State*u,const Library*l,int home){
 return home?SYSTEM_COUNT:library_total(l,ui_scope(u),u->search,u->favorites);
}
static const Game *game_at(const State*u,const Library*l,int home,int pos){
 int idx=home?library_visible(l,(System)pos,"",0,0):
  library_visible(l,ui_scope(u),u->search,u->favorites,pos);
 return idx>=0&&idx<l->count?&l->games[idx]:NULL;
}
static int system_at(const State*u,int home,int pos){
 return home?pos:(int)u->system;
}
static const char*item_name(const State*u,const Library*l,int home,int pos){
 if(home)return sys_names[pos];
 const Game*g=game_at(u,l,home,pos);
 return g?g->name:"SEM TÍTULO";
}
static int item_marked(const State*u,int home,int pos){
 return home?(int)u->system==pos:u->selected==pos;
}
static void modern_cover_fallback(const Game*,float,float,float,float);
static void art(const State*u,const Library*l,int home,int pos,
                float x,float y,float w,float h){
 int sys=system_at(u,home,pos);
 const Game*g=game_at(u,l,home,pos);
 /* Platform images are prebuilt from retro-game-console-icons; custom Wii fallback. */
 if(home){
  static const char *keys[SYSTEM_COUNT]={
   "IWII","IGC2","IPS1","ISNES","INES","IGBA","IGB","IMEDIA","IHB"
  };
  Game icon={0};
  icon.system=(System)sys;
  snprintf(icon.id,sizeof(icon.id),"%s",keys[sys]);
  if(cover_draw(&icon,x,y,w,h))return;
 }
 rounded(x,y,w,h,0xff344550u);
 if(g&&cover_draw(g,x+2,y+2,w-4,h-4))return;
 if(g&&!home){modern_cover_fallback(g,x,y,w,h);return;}
 /* Genre-color visual placeholder for unloaded artwork. */
 static const unsigned palette[SYSTEM_COUNT]={
 0xff386c78u,0xff5a617eu,0xff656183u,0xff6c7763u,
 0xff796a54u,0xff49796eu,0xff626a86u,0xff46707au,0xff424b4eu
 };
 quad(x+5,y+5,w-10,h-10,palette[sys],0xff26343cu);
 quad(x+9,y+9,w-18,3,accent,accent);
 float z=sys==SYSTEM_MEDIA?1.32f:sys==SYSTEM_SNES?1.46f:1.7f;
 clipped(x+14,y+h*.46f,sys_short[sys],z,ink,7);
}
/* Blend the accent into the OLED background: precomputed opaque pixels
 * resemble transparent tint, even on the YUYV/CRT software framebuffer. */
static unsigned mix_rgb(unsigned a,unsigned b,unsigned strength){
 unsigned color=0xff000000u;
 for(unsigned shift=0;shift<24;shift+=8){
  unsigned aa=(a>>shift)&255u,bb=(b>>shift)&255u;
  color|=((aa*(256u-strength)+bb*strength)>>8)<<shift;
 }
 return color;
}
/* Only the focused tab renders a two-tone circular halo. No textures,
 * framebuffers, antialiasing or shader allocation are needed. */
static void tab_halo(int center_x,int center_y){
 unsigned background=modern_typography?0xff101b12u:0xff10151au;
 const unsigned edge=mix_rgb(background,accent,146);
 const unsigned fill=mix_rgb(background,accent,46);
 for(int radius=21;radius>=19;radius-=2){
  unsigned color=radius==21?edge:fill;
  for(int dy=-radius;dy<=radius;dy++){
   int span=radius;
   while(span>0 && span*span+dy*dy>radius*radius)span--;
   quad(center_x-span,center_y+dy,span*2+1,1,color,color);
  }
 }
}
static void disc(int center_x,int center_y,int radius,unsigned color){
 for(int dy=-radius;dy<=radius;dy++){
  int span=radius;
  while(span>0&&span*span+dy*dy>radius*radius)span--;
  quad(center_x-span,center_y+dy,span*2+1,1,color,color);
 }
}
/* One icon for every platform, with a soft accent halo on selection.
 * Use the SAME pinned MZG1 console artwork as the home carousel.
 * Falls back to a short label only if icon assets are missing. */
static int topbar_phase=0;
static void topbar(const State*u,const Library*l,int hid){
 (void)l;(void)hid;
 static const char*codes[SYSTEM_COUNT]={
  "TWII","TGC2","TPS1","TSNES","TNES","TGBA","TGB","TMEDIA","THB"
 };
 const int dy=(8-topbar_phase)*-6;
 unsigned bar_a=modern_typography?0xff07110au:0xff0a1015u;
 unsigned bar_b=modern_typography?0xff0e1b10u:0xff151d24u;
 quad(0,0,640,(float)(66*topbar_phase)/8,bar_a,bar_b);
 quad(0,(float)(64*topbar_phase)/8,640,2,mix_rgb(bar_b,accent,70),mix_rgb(bar_b,accent,20));
 if(modern_typography){
  /* One brand only (right side); the system strip gets the whole
   * width so icons and labels stay readable on a CRT. */
  maizo_video_rect_alpha(0,0,640,64,0xff07140bu,112);
  for(int k=0;k<SYSTEM_COUNT;k++){
   float x=30+k*52;
   int selected=(int)u->system==k;
   if(selected){
    tab_halo((int)x+24,27+dy);
    rounded_alpha(x+1,5+dy,46,46,accent,40);
    rounded_alpha(x+3,7+dy,42,40,mix_rgb(0xff101b12u,accent,52),226);
    rounded_alpha(x+9,49+dy,30,3,accent,220);
   }
   Game icon={0};icon.system=(System)k;
   snprintf(icon.id,sizeof(icon.id),"%s",codes[k]);
   if(!cover_draw_icon(&icon,x+10,7+dy,28,32)){
    const char*name=sys_short[k];int n=(int)strlen(name);
    clipped(x+(48.0f-n*6.0f)*0.5f,17+dy,name,0.60f,
            selected?accent:ink,5);
   }
   const char*name=sys_short[k];int n=(int)strlen(name);
   clipped(x+(48.0f-n*5.4f)*0.5f,41+dy,name,0.54f,
           selected?ink:muted,5);
  }
  disc(532,27+dy,15,mix_rgb(0xff14231au,accent,95));
  label(527,21+dy,"M",0.66f,ink);
  clipped(554,15+dy,"MAIZO",0.60f,ink,8);
  clipped(554,34+dy,u->page==PAGE_HOME?"WII HOME":
          u->page==PAGE_LIBRARY?"BIBLIOTECA":
          u->page==PAGE_SETTINGS?"PREFERENCIAS":
          u->page==PAGE_DETAIL?"DETALHES":"SISTEMA",0.48f,muted,12);
  rounded_alpha(618,22+dy,8,8,0xff60e890u,210);
  return;
 }
 /* Brand is NOT part of the animated console strip. */
 label(144,28+dy,"<",0.95f,muted);
 for(int k=0;k<SYSTEM_COUNT;k++){
  float x=164+k*46;
  int selected=(int)u->system==k;
  if(selected){
   tab_halo((int)x+22,31+dy);
   rounded(x+2,12+dy,40,38,mix_rgb(0xff111a20u,accent,55));
   quad(x+6,48+dy,32,2,accent,accent);
  }
  Game icon={0};icon.system=(System)k;
  snprintf(icon.id,sizeof(icon.id),"%s",codes[k]);
  if(!cover_draw_icon(&icon,x+10,17+dy,24,30)){
   const char *name=sys_short[k];int n=(int)strlen(name);
   float z=n>3?0.78f:0.88f;
   label(x+(44.0f-n*8.0f*z)*0.5f,28+dy,name,z,selected?accent:ink);
  }
 }
 label(594,28+dy,">",0.95f,muted);
}
/* The always-on MAIZO brand stays in its original position (25,23).
 * Draw this AFTER pages, tabs and dialogs so nothing can obscure it.
 * A quiet backdrop protects legibility on 4:3 CRTs without rearranging UI. */
static void brand_overlay(void){
 if(modern_typography){
  rounded_alpha(14,13,120,42,0xff020806u,102);
  rounded_alpha(14,10,120,42,accent,47);
  rounded_alpha(16,11,116,39,0xff102018u,195);
  disc(29,30,12,mix_rgb(0xff15321fu,accent,90));
  label(25,25,"M",0.72f,ink);
  clipped(47,19,"MAIZO",0.78f,ink,10);
  clipped(48,36,"WII  /  GAME HUB",0.39f,muted,18);
  return;
 }
 rounded(14,11,118,44,0xff0f171eu);
 rounded(15,12,116,42,0xff18222au);
 quad(20,21,3,20,accent,accent);
 float logo_scale=modern_typography?1.35f:2.0f;
 label(26,24,"MAIZO",logo_scale,0xff000000u);
 label(25,23,"MAIZO",logo_scale,0xfff8fafcu);
 quad(28,46,78,2,mix_rgb(0xff10171eu,accent,130),
      mix_rgb(0xff10171eu,accent,40));
}
static void ambient_background(const State*u,const Config*c,unsigned hue){
 unsigned frame=(unsigned)u->frame;
 (void)c; /* Same dynamic wallpaper in every layout and page. */
 backdrop_orbs(frame,hue);
 float phase=(float)frame*0.010f;
 for(int band=0;band<3;band++){
  unsigned color=mix_rgb(0xff13833bu,accent,(unsigned)(band*18+18));
  for(int x=0;x<640;x+=10){
   float t=(float)x/640.0f;
   float angle=t*6.28318530718f;
   float curve=sinf(angle*0.74f+phase+(float)band*1.10f)*48.0f+
               sinf(angle*1.55f-phase*0.47f+(float)band*0.66f)*23.0f;
   float y=121.0f+(float)band*74.0f+curve;
   maizo_video_rect_alpha((float)x,y,10.0f,42.0f,color,
                          (unsigned)(40+band*3));
   maizo_video_rect_alpha((float)x,y+4.0f,10.0f,2.0f,
                          mix_rgb(0xff65df7au,accent,25),
                          (unsigned)(53+band*3));
  }
 }
 /* Perspective floor adds depth without a second framebuffer. */
 for(int row=0;row<7;row++){
  float y=320.0f+(float)(row*row)*3.3f;
  maizo_video_rect_alpha(0,y,640,1.0f,
                         mix_rgb(0xff15562bu,accent,28),16u+(unsigned)row);
 }
}
static void game_metadata(const Game*,float);
static void page_transition(const State*u){
 (void)u;
 if(page_anim>=1.0f)return;
 /* Content fades up from a dark veil while an accent sweep crosses
  * the page; chrome (footer/topbar) is drawn after, so it never
  * flickers. Same veil on GX and VI. */
 unsigned veil=(unsigned)((1.0f-page_anim)*118.0f);
 maizo_video_rect_alpha(0,64,640,376,0xff020604u,veil);
 int y=104+(int)(page_anim*300.0f);
 unsigned alpha=(unsigned)((1.0f-page_anim)*150.0f);
 maizo_video_rect_alpha(0,(float)y,640,1,accent,alpha);
 maizo_video_rect_alpha(0,(float)y+1,640,4,accent,alpha/6u);
}
/* ---- Hints that match the controller actually in hand ----
 * Callers pass the abstract GameCube-style key; this table renders
 * the physical button for the last device that produced input
 * (input.c last_device: 0 Wiimote, 1 Classic/Nunchuk, 2 GameCube,
 * 3 USB HID, 4 USB keyboard), exactly as include/input_map.h maps
 * them. "-" means that device honestly has no such action (a lone
 * Wiimote has no menu/favourite button; a keyboard has no details
 * key) instead of teaching a button that does nothing. */
static int hint_device=2;
static const char*hint_key(const char*key){
 static const char*table[][5]={
  {"A","A","A","A","ENTER"},
  {"B","B","B","B","ESC"},
  {"1","X","X","X","F2"},
  {"2","Y","Y","Y","-"},
  {"-","-","Z","SELECT","F"},
  {"-","+","START","START","F1"},
  {"-/+","L/R","L/R","L/R","Q/E"},
  {"D-PAD","D-PAD","D-PAD","D-PAD","SETAS"},
  {"SETAS","SETAS","SETAS","SETAS","SETAS"},
  {"ESQ/DIR","ESQ/DIR","ESQ/DIR","ESQ/DIR","SETAS"},
 };
 static const char*semantic[]={
  "A","B","X","Y","Z","START","L/R","D-PAD","UP/DN","LEFT/RIGHT"
 };
 int device=hint_device>=0&&hint_device<5?hint_device:2;
 for(int i=0;i<10;i++)
  if(!strcmp(key,semantic[i]))return table[i][device];
 return key;
}
static void modern_hint(float x,const char*key,const char*action,float key_width){
 const char*physical=hint_key(key);
 /* Pill grows to fit ENTER/SELECT instead of clipping them. */
 float needed=txt_width(physical,0.62f,0)+12.0f;
 if(needed>key_width)key_width=needed;
 rounded_alpha(x,448,key_width,22,0xffd9ffe0u,45);
 rounded_alpha(x+1,449,key_width-2,20,0xff102018u,158);
 clipped(x+6,453,physical,0.62f,0xffe7ffeau,12);
 clipped(x+key_width+7,453,action,0.68f,ink,18);
}
/* Xbox-style hints: one quiet pill at the bottom-right corner,
 * two actions at most. The full hint bar stays on utility pages. */
static void xbox_hint_pill(const char*key1,const char*action1,
                           const char*key2,const char*action2){
 const char*k1=hint_key(key1),*k2=hint_key(key2);
 float w1=txt_width(k1,0.58f,0)+14.0f,w2=txt_width(k2,0.58f,0)+14.0f;
 if(w1<24)w1=24;
 if(w2<24)w2=24;
 float total=w1+8+txt_width(action1,0.66f,0)+18+
             w2+8+txt_width(action2,0.66f,0)+14;
 float x=626.0f-total;
 rounded_alpha(x,438,total,30,0xff020604u,150);
 rounded_alpha(x+1,439,total-2,28,0xff0a1710u,120);
 rounded_alpha(x+8,443,w1,20,mix_rgb(0xff0a1710u,accent,80),255);
 clipped(x+8+(w1-txt_width(k1,0.58f,0))*0.5f,447,k1,0.58f,ink,8);
 clipped(x+8+w1+8,447,action1,0.66f,ink,16);
 float x2=x+8+w1+8+txt_width(action1,0.66f,0)+18;
 rounded_alpha(x2,443,w2,20,mix_rgb(0xff0a1710u,accent,80),255);
 clipped(x2+(w2-txt_width(k2,0.58f,0))*0.5f,447,k2,0.58f,ink,8);
 clipped(x2+w2+8,447,action2,0.66f,ink,16);
}
static void modern_cover_fallback(const Game*g,float x,float y,float w,float h){
 static const unsigned palette[SYSTEM_COUNT]={
  0xff267f45u,0xff6a4e9bu,0xff4777a3u,0xffa65e36u,
  0xff9a5a36u,0xff398b75u,0xff4f72a0u,0xff277d8au,0xff508053u
 };
 unsigned seed=2166136261u;
 for(const unsigned char*p=(const unsigned char*)g->name;*p;p++)
  seed=(seed^*p)*16777619u;
 unsigned hue=palette[(unsigned)g->system%SYSTEM_COUNT];
 unsigned primary=mix_rgb(hue,accent,28u+(seed%55u));
 unsigned dark=mix_rgb(primary,0xff07130bu,138);
 rounded(x,y,w,h,dark);
 rounded_alpha(x+2,y+2,w-4,h-4,primary,208);
 rounded_alpha(x+4,y+h*0.60f,w-8,h*0.34f,dark,94);
 quad(x+7,y+7,w-14,2,mix_rgb(primary,ink,58),primary);
 for(int i=0;i<4;i++){
  float stripe=x+8.0f+(float)((seed>>(i*5))%(unsigned)(w-16.0f));
  maizo_video_rect_alpha(stripe,y+12,2,h-24,ink,
                         (unsigned)(15+(i%2)*7));
 }
 clipped(x+8,y+13,sys_short[g->system],0.48f,ink,7);
 char mark[2]={'?',0};
 unsigned char initial=(unsigned char)g->name[0];
 if(initial==0xc3&&g->name[1])initial=ascii(initial,(unsigned char)g->name[1]);
 if(initial>='a'&&initial<='z')initial=(unsigned char)(initial-'a'+'A');
 if(initial>=32&&initial<=126)mark[0]=(char)initial;
 title_text(x+w*0.39f,y+h*0.31f,mark,1.65f,ink);
}
static void footer(const State*u,const Config*c){
 if(c->layout==2&&u->page==PAGE_HOME){
  if(u->home_row==1)xbox_hint_pill("A",mz_str(MZ_STR_OPEN),"UP/DN","Prateleira");
  else xbox_hint_pill("A",mz_str(MZ_STR_START),"Y",mz_str(MZ_STR_FAVORITES));
  return;
 }
 if(c->layout==2&&u->page==PAGE_LIBRARY){
  xbox_hint_pill("A",mz_str(MZ_STR_OPEN),"Y",mz_str(MZ_STR_DETAILS));return;
 }
 if(c->layout==2&&u->page==PAGE_DETAIL){
  xbox_hint_pill("A",mz_str(MZ_STR_START),"B",mz_str(MZ_STR_BACK));return;
 }
 if(c->layout==2&&(u->page==PAGE_SETTINGS||u->page==PAGE_MENU||u->page==PAGE_SEARCH)){
  xbox_hint_pill("A",mz_str(MZ_STR_OPEN),"B",mz_str(MZ_STR_BACK));return;
 }
 if(modern_typography){
  rounded_alpha(14,440,612,32,0xff020806u,104);
  rounded_alpha(15,439,610,31,0xff102018u,186);
  rounded_alpha(20,440,600,1,0xffdcffe3u,46);
  if(u->page==PAGE_HOME&&c->layout==2){
   modern_hint(25,"A",mz_str(MZ_STR_START),21);
   modern_hint(139,"Y",mz_str(MZ_STR_LIBRARY),21);
   modern_hint(286,"UP/DN",mz_str(MZ_STR_CATEGORIES),39);
   modern_hint(449,"LEFT/RIGHT",mz_str(MZ_STR_GAMES),85);
  }else if(u->page==PAGE_HOME){
   modern_hint(25,"A",mz_str(MZ_STR_ENTER),21);
   modern_hint(139,"SETAS","PLATAFORMAS",39);
   modern_hint(330,"START","MENU",37);
   modern_hint(470,"Z","REINDEXAR",21);
  }else if(u->page==PAGE_LIBRARY){
   modern_hint(25,"A",mz_str(MZ_STR_OPEN),21);
   modern_hint(116,"Y",mz_str(MZ_STR_DETAILS),21);
   modern_hint(232,"X",mz_str(MZ_STR_SEARCH),21);
   modern_hint(330,"Z",mz_str(MZ_STR_FAVORITE),21);
   modern_hint(424,"START","MENU",37);
   modern_hint(540,"L/R",mz_str(MZ_STR_SYSTEMS),33);
  }else if(u->page==PAGE_SETTINGS){
   modern_hint(25,"UP/DN",mz_str(MZ_STR_SELECT),39);
   modern_hint(176,"LEFT/RIGHT",mz_str(MZ_STR_CHANGE),79);
   modern_hint(352,"A",mz_str(MZ_STR_APPLY),21);
   modern_hint(473,"B",mz_str(MZ_STR_BACK),21);
  }else if(u->page==PAGE_DETAIL){
   modern_hint(35,"A",mz_str(MZ_STR_START),21);
   modern_hint(156,"Y",mz_str(MZ_STR_MENU),21);
   modern_hint(279,"X",mz_str(MZ_STR_FAVORITE),21);
   modern_hint(402,"B",mz_str(MZ_STR_LIBRARY),21);
  }else if(u->page==PAGE_SEARCH){
   modern_hint(25,"D-PAD","NAVEGAR",42);
   modern_hint(163,"A",mz_str(MZ_STR_WRITE),21);
   modern_hint(291,"B",mz_str(MZ_STR_ERASE),21);
   modern_hint(407,"START","RESULTADOS",37);
  }else if(u->page==PAGE_MENU){
   modern_hint(35,"UP/DN",mz_str(MZ_STR_SELECT),39);
   modern_hint(180,"A",mz_str(MZ_STR_OPEN),21);
   modern_hint(300,"B",mz_str(MZ_STR_BACK),21);
 }else if(u->page==PAGE_COVER_PICK){
   modern_hint(35,"UP/DN",mz_str(MZ_STR_SELECT),39);
   modern_hint(180,"A","MARCAR",21);
   modern_hint(300,"B",mz_str(MZ_STR_BACK),21);
  }else if(u->page==PAGE_COVERS){
   modern_hint(35,"B",mz_str(MZ_STR_CANCEL),21);
   modern_hint(190,"A",mz_str(MZ_STR_BACK),21);
  }else if(u->page==PAGE_REMAP){
   modern_hint(25,"UP/DN",mz_str(MZ_STR_SELECT),39);
   modern_hint(190,"A","CAPTURAR",21);
   modern_hint(330,"B","VOLTAR",21);
  }else if(u->page==PAGE_HID_WIZARD){
   modern_hint(25,"A","CONFIRMAR",21);
   modern_hint(190,"LEFT/RIGHT","VOLTAR/PULAR",79);
   modern_hint(420,"B","CANCELAR",21);
  }else if(u->page==PAGE_CALIBRATION){
   modern_hint(25,"UP/DN",mz_str(MZ_STR_SELECT),39);
   modern_hint(176,"LEFT/RIGHT",mz_str(MZ_STR_CHANGE),79);
   modern_hint(352,"A",mz_str(MZ_STR_APPLY),21);
   modern_hint(473,"B",mz_str(MZ_STR_BACK),21);
  }else{
   modern_hint(35,"UP/DN",mz_str(MZ_STR_SELECT),39);
   modern_hint(178,"A",mz_str(MZ_STR_CONFIRM),21);
   modern_hint(326,"B",mz_str(MZ_STR_BACK),21);
  }
  return;
 }
 rounded(18,444,604,30,0xff0f171eu);
 rounded(19,445,602,28,surface);
 quad(19,445,602,1,mix_rgb(surface,accent,70),mix_rgb(surface,accent,70));
 const char *msg="A ABRIR  B VOLTAR  L/R SISTEMA  START MENU";
 if(u->page==PAGE_LIBRARY)
  msg="A ABRIR  Y DETALHES  X BUSCA  Z FAVORITO  START MENU";
 else if(u->page==PAGE_HOME)
  msg=c->layout==2?
   "A INICIAR  Y TODOS OS JOGOS  CIMA/BAIXO CATEGORIAS  ESQ/DIR JOGOS":
   "A ENTRAR  SETAS PLATAFORMAS  START MENU  Z REINDEXAR";
 else if(u->page==PAGE_DETAIL)
  msg="A INICIAR  Y OPÇÕES DO JOGO  X FAVORITO  B VOLTAR  START MENU";
 else if(u->page==PAGE_SETTINGS)
  msg="SETAS ALTERAM  A CONFIRMA  B SALVA  Z DIAGNÓSTICO";
 else if(u->page==PAGE_COVER_PICK)
  msg="A MARCAR  B VOLTAR  SELECIONE INICIAR NO FIM";
 else if(u->page==PAGE_COVERS)
  msg="B CANCELAR   A VOLTAR AO FINAL";
 else if(u->page==PAGE_SEARCH)
  msg="A ESCREVER  B APAGAR  START RESULTADOS";
 else if(u->page==PAGE_INFO)msg="A / B VOLTAR";
 else if(u->page==PAGE_CALIBRATION)
  msg="SETAS AJUSTAR  A APLICAR  B SALVAR";
 clipped(30,454,msg,modern_typography?0.62f:0.86f,0xffd7e3e8u,
          modern_typography?72:90);
}
static void game_metadata(const Game *g,float y){
 if(!g)return;
 char region[28]="REGIÃO: --";
 if((g->system==SYSTEM_WII||g->system==SYSTEM_GC)&&strlen(g->id)==6){
  char code=g->id[3];
  const char *value=code=='E'?"NTSC-U":code=='J'?"NTSC-J":
    (code=='P'||code=='D'||code=='F'||code=='I'||code=='S')?"PAL":NULL;
  if(value)snprintf(region,sizeof(region),"REGIÃO: %s",value);
 }
 if(g->region[0])snprintf(region,sizeof(region),"REGIÃO: %s",g->region);
 char year[28]="ANO: --";if(g->year)snprintf(year,sizeof(year),"ANO: %u",(unsigned)g->year);
 char genre[40]="GÊNERO: --";
 if(g->genre[0])snprintf(genre,sizeof(genre),"GÊNERO: %s",g->genre);
 const char *values[]={sys_short[g->system],year,genre,region};
 const float widths[]={96.0f,145.0f,141.0f,164.0f};
 float x=27;
 for(int k=0;k<4;k++){
  rounded_alpha(x,y,widths[k],25,k==0?accent:0xffd9ffe0u,k==0?44:20);
  rounded_alpha(x+1,y+1,widths[k]-2,23,0xff08130cu,150);
  quad(x+5,y+7,4,11,k==0?accent:muted,k==0?accent:muted);
  clipped(x+14,y+7,values[k],0.56f,k==0?accent:muted,26);
  x+=widths[k]+6;
 }
}
static void section_title(const State*u,const Library*l,const Config*c,int home){
 char s[110];
 int n=count_items(u,l,home);
 int layout=layout_of(c);
 title_text(26,76,home&&layout!=2?"ESCOLHA UMA PLATAFORMA":
    home?"MAIZO GAME HUB":system_title(u->system),
    home&&layout==2?1.30f:1.08f,ink);
 snprintf(s,sizeof(s),"%s  -  %d %s  -  %s",
    home&&layout==2?"COLECAO EM FOCO":layout_name[layout],n,
    home?"SISTEMAS":"ITENS",l->scanning?"INDEXANDO...":"PRONTO");
 clipped(28,108,s,0.62f,muted,84);
 /* Storage snapshot: zero FAT I/O in this frame. Particularly useful on
  * Priiloader cold autoboot when the USB device arrives late. */
 glass(421,74,195,40,accent,168);
 disc(436,94,4,u->storage_usb?0xff70ddaau:0xffdf9b83u);
 label(446,87,"USB",0.56f,muted);
 label(476,87,u->storage_usb?"OK":"--",0.56f,
       u->storage_usb?0xff77d5a6u:0xffe2a68au);
 disc(508,94,4,u->storage_sd?0xff70ddaau:0xffdf9b83u);
 label(518,87,"SD",0.56f,muted);
 label(540,87,u->storage_sd?"OK":"--",0.56f,
       u->storage_sd?0xff77d5a6u:0xffe2a68au);
 unsigned renderer=c->video_backend?accent:0xff53616au;
 rounded_alpha(566,84,42,23,renderer,c->video_backend?232:190);
 if(c->video_backend)
  rounded(566,84,2,23,accent);
 label(576,89,c->video_backend?"GX":"VI",0.54f,
       c->video_backend?0xff10171bu:muted);
}
static void grid_tile(const State*u,const Library*l,int home,int pos,
                      float x,float y){
 int selected=item_marked(u,home,pos);
 if(selected){float grow=focus_anim*3.0f;x-=grow;y-=grow;}
 if(selected)glow_frame(x,y,124,145,accent,(unsigned)u->frame);
 glass(x,y,124,145,selected?accent:0xff2a4a36u,selected?196:158);
 art(u,l,home,pos,x+21,y+6,82,108);
 if(selected&&!home){
  const Game*sg=game_at(u,l,0,pos);
  if(sg)cover_reflection(sg,x+21,y+116,82);
 }
 rounded_alpha(x+5,y+122,114,18,0xff04100au,168);
 clipped_fit(x+10,y+126,item_name(u,l,home,pos),0.52f,selected?ink:muted,104,0);
 if(home){
  int ready=module_available((System)pos);
  quad(x+112,y+8,6,6,ready?0xff6fdab0u:0xffd88876u,
       ready?0xff6fdab0u:0xffd88876u);
 }else{
  const Game*g=game_at(u,l,0,pos);
  if(g&&g->favorite)disc((int)x+112,(int)y+12,4,accent);
 }
}
static void grid(const State*u,const Library*l,const Config*c,int home){
 int n=count_items(u,l,home);
 if(!n)return;
 int start=home?0:u->scroll;
 for(int i=0;i<8;i++){
  int pos=start+i;
  if(pos>=n)break;
  float x=30+(i%4)*151.0f;
  float y=133+(i/4)*153.0f+scroll_slide(u,start);
  grid_tile(u,l,home,pos,x,y);
 }
}
static void split_list(const State*u,const Library*l,int home){
 int n=count_items(u,l,home);
 int selected=home?(int)u->system:u->selected;
 int start=home?0:u->scroll;
 glass(27,132,341,301,accent,158);
 glass(377,132,235,301,accent,172);
 for(int i=0;i<8;i++){
  int pos=start+i;
  if(pos>=n)break;
  float y=142+i*35.0f+scroll_slide(u,start);
  int focused=selected==pos;
  float row_w=focused?325.0f*(0.965f+0.035f*focus_anim):325.0f;
  if(focused)glow_frame(35,y,row_w,32,accent,(unsigned)u->frame);
  rounded_alpha(35,y,row_w,32,focused?accent:(i&1?0xffd9ffe0u:0xff8fb89au),
                focused?52:14);
  rounded_alpha(36,y+1,row_w-2,30,0xff08130cu,focused?120:150);
  if(focused)quad(35,y+4,3,24,accent,accent);
  clipped_fit(47,y+9,item_name(u,l,home,pos),0.62f,focused?ink:muted,300,0);
 }
 if(n){
  glow_frame(430,148,130,191,accent,(unsigned)u->frame);
  art(u,l,home,selected,430,148,130,191);
  if(!home){
   const Game*rg=game_at(u,l,0,selected);
   if(rg)cover_reflection(rg,430,341,130);
  }
  clipped_fit(393,362,item_name(u,l,home,selected),0.72f,ink,212,0);
  if(home){
   clipped(394,392,module_available((System)selected)?
       "PRONTO PARA ABRIR":"MODULO NAO ENCONTRADO",0.56f,muted,29);
  }else{
   const Game*g=game_at(u,l,home,selected);
   if(g)clipped(394,392,g->path,0.48f,muted,32);
  }
 }
}
static void carousel_deck(const State*u,const Library*l,int home,int focused){
 glass(42,367,556,69,accent,182);
 label(61,374,home?"SISTEMA EM FOCO":"JOGO EM FOCO",0.52f,accent);
 const char*name=item_name(u,l,home,focused);
 float scale=txt_width(name,0.96f,1)>500.0f?0.66f:
             txt_width(name,0.96f,1)>360.0f?0.78f:0.96f;
 title_text(320.0f-txt_width(name,scale,1)*0.5f,386,name,scale,ink);
 if(home){
  char games[64];
  snprintf(games,sizeof(games),"%d JOGOS  /  %s",
    library_total(l,(System)focused,"",0),
    module_available((System)focused)?"PRONTO PARA ABRIR":"MODULO AUSENTE");
  clipped(61,414,games,0.56f,muted,54);
 }else{
  const Game*g=game_at(u,l,home,focused);
  if(g)game_metadata(g,407);
 }
 int total=count_items(u,l,home);
 char position[16];
 snprintf(position,sizeof(position),"%02d / %02d",focused+1,total);
 label(532,374,position,0.52f,muted);
}
/* Aurora/Freestyle coverflow: seven tilted covers on a floor line,
 * centre cover upright with reflection, neighbours shrinking away.
 * GX tilts for real; VI uses the same geometry (tilt is a quad
 * transform in both backends, no extra texture passes). */
static void carousel(const State*u,const Library*l,int home){
 static const int order[7]={-3,3,-2,2,-1,1,0};
 static const int deltas[7]={-3,-2,-1,0,1,2,3};
 static const int width[7]={56,80,112,160,112,80,56};
 static const int height[7]={78,110,154,220,154,110,78};
 static const int center[7]={52,102,182,320,458,538,588};
 int n=count_items(u,l,home);
 if(n<=0)return;
 int focused=home?(int)u->system:u->selected;
 if(focused<0)focused=0;
 if(focused>=n)focused=n-1;
 /* Aurora filter chips: system / scope / position, always visible. */
 {
  char chip[64];
  snprintf(chip,sizeof(chip),"%s",home?"PLATAFORMAS":
   u->search_global?"TODOS OS SISTEMAS":sys_names[u->system]);
  rounded_alpha(28,78,190,24,accent,44);
  clipped(40,84,chip,0.58f,ink,30);
  snprintf(chip,sizeof(chip),"%s  %02d/%02d",
   u->favorites?"SO FAVORITOS":"TODOS",focused+1,n);
  rounded_alpha(228,78,170,24,0xffd9ffe0u,20);
  clipped(240,84,chip,0.58f,muted,28);
 }
 /* Floor line the covers stand on (Aurora shelf). */
 maizo_video_rect_alpha(16,350,608,2,accent,90);
 maizo_video_rect_alpha(16,352,608,10,0xff020604u,70);
 int span=n>=7?3:(n-1)/2;
 for(int i=0;i<7;i++){
  int delta=order[i];
  if(delta>span||delta<-span)continue;
  int slot=delta+3;
  (void)deltas;
  int pos=(focused+delta+n)%n; /* wrap: ponta nunca some */
  float tile_w=(float)width[slot],tile_h=(float)height[slot];
  float tile_x=(float)center[slot]-tile_w*0.5f;
  float tile_y=347.0f-tile_h;
  if(delta==0){tile_x-=10;tile_y-=10;tile_w+=20;tile_h+=20;}
  rounded_alpha(tile_x+4,tile_y+8,tile_w,tile_h,0xff010403u,120);
  if(delta==0)glow_frame(tile_x,tile_y,tile_w,tile_h,accent,
                         (unsigned)u->frame);
  glass(tile_x-3,tile_y-3,tile_w+6,tile_h+6,
        delta==0?accent:0xff2a4a36u,delta==0?150:120);
  if(!home){
   const Game*cg=game_at(u,l,0,pos);
   if(cg&&cover_draw_tilted(cg,tile_x,tile_y,tile_w,tile_h,
                            (float)delta*4.0f)){
    if(delta==0)cover_reflection(cg,tile_x,tile_y+tile_h+5,tile_w);
   }else art(u,l,home,pos,tile_x,tile_y,tile_w,tile_h);
  if(delta)maizo_video_rect_alpha(tile_x,tile_y,tile_w,tile_h,0xff020604u,(unsigned)(36+ (delta<0?-delta:delta)*26));
  }else art(u,l,home,pos,tile_x,tile_y,tile_w,tile_h);
  if(delta)maizo_video_rect_alpha(tile_x,tile_y,tile_w,tile_h,0xff020604u,(unsigned)(36+ (delta<0?-delta:delta)*26));
  if(delta==0){
   maizo_video_rect_alpha(tile_x,tile_y,tile_w,17,0xfff4fbffu,18);
   maizo_video_rect_alpha(tile_x,tile_y+tile_h-13,tile_w,13,0xff081017u,48);
   quad(tile_x+4,tile_y+4,2,tile_h-8,
        mix_rgb(0xff29343du,accent,72),mix_rgb(0xff29343du,accent,12));
  }
 }
 carousel_deck(u,l,home,focused);
}
/* ================= Xbox Series style home / library ========== * One big square tile on the left, a baseline-aligned row of smaller
 * square tiles, a second row of wide cards, a minimal top strip and
 * a full-screen backdrop. The backdrop is the focused game's cover
 * blown up and darkened (fake fanart) on the GX renderer; on the VI
 * software fallback a 640x480 cover plus alpha overlays every frame
 * would blow the frame budget, so VI keeps the procedural waves and
 * orbs from ambient_background(). No allocation, no file I/O. */
#define XB_BIG_X 28.0f
#define XB_BIG_Y 104.0f
#define XB_BIG_S 192.0f
#define XB_SMALL_Y 208.0f
#define XB_SMALL_S 88.0f
#define XB_CARD_Y 308.0f
#define XB_CARD_H 96.0f

static void platform_game(Game*icon,int sys,int top){
 static const char *keys[SYSTEM_COUNT]={
  "IWII","IGC2","IPS1","ISNES","INES","IGBA","IGB","IMEDIA","IHB"
 };
 static const char *tops[SYSTEM_COUNT]={
  "TWII","TGC2","TPS1","TSNES","TNES","TGBA","TGB","TMEDIA","THB"
 };
 memset(icon,0,sizeof(*icon));
 icon->system=(System)sys;
 snprintf(icon->id,sizeof(icon->id),"%s",top?tops[sys]:keys[sys]);
}

static void xbox_backdrop(const State*u,const Library*l,const Config*c,const Game*g){
 /* PS5-style fanart: focusing a game crossfades the whole screen to
  * its art. GX blends the two covers; VI (software YUYV) cannot
  * afford a full-screen blend, so it keeps the ambient backdrop and
  * pulses a dark veil with the same easing -- same perceived
  * transition, no frame-budget blow-up. */
 static const Game*current=NULL,*previous=NULL;
 static unsigned since;
 if(g!=current){previous=current;current=g;since=anim_frame;}
 float t=ease_out_cubic((float)(anim_frame-since)/16.0f);
 if(c->video_backend&&g){
  int drawn=0;
  if(previous&&previous!=g&&t<1.0f&&previous>=l->games&&previous<l->games+l->count){
   drawn=cover_draw_fill(previous,0,0,640,480);
   if(drawn)
    drawn=cover_draw_fill_alpha(g,0,0,640,480,(unsigned)(255.0f*t));
  }
  if(!drawn)drawn=cover_draw_fill(g,0,0,640,480);
  if(drawn){
   /* Darken like a dashboard wallpaper: readable tiles, art still
    * recognisable in the open upper area. */
   /* Adaptive scrim: bright covers get a stronger veil so muted
    * text keeps contrast on CRT (ecc_accessibility). */
   unsigned tint=cover_tint(g);
   unsigned lum=tint?(((tint>>16)&255u)*3u+((tint>>8)&255u)*6u+(tint&255u))/10u:90u;
   unsigned veil=TOK_VEIL_BASE+(lum>110u?(lum-110u)/3u:0u);
   if(veil>128u)veil=128u;
   maizo_video_rect_alpha(0,0,640,480,0xff020604u,veil);
   for(int i=0;i<8;i++)
    maizo_video_rect_alpha(0,480-16*(i+1),640,16,0xff020604u,
                           (unsigned)(96-i*11));
   for(int i=0;i<6;i++)
    maizo_video_rect_alpha(0,16*i,640,16,0xff020604u,
                           (unsigned)(72-i*11));
   /* A few dust particles over the art, Xbox-home style. */
   unsigned frame=(unsigned)u->frame;
   for(unsigned i=0;i<18;i++){
    unsigned seed=i*2654435761u;
    float px=(float)((seed>>8)%620u)+10.0f+
             sinf((float)frame*0.01f+(float)i)*6.0f;
    unsigned rise=(frame*(1u+(i%3u))/2u+(seed>>16)%480u)%480u;
    float py=478.0f-(float)rise;
    maizo_video_rect_alpha(px,py,2,2,0xffd9ffe0u,py<70.0f?8u:30u);
   }
   return;
  }
 }
 if(!c->video_backend&&t<1.0f)
  maizo_video_rect_alpha(0,64,640,376,0xff020604u,
                         (unsigned)((1.0f-t)*64.0f));
 /* VI fallback / no cover: ambient_background() already painted the
  * layered waves and orbs behind this page. */
}

/* Minimal Xbox top strip: avatar + name left, system icons centre,
 * storage/renderer status right. Exactly one MAIZO mark. */
static void xbox_topbar(const State*u,const Library*l,const Config*c){
 disc(43,34,16,mix_rgb(0xff0a1710u,accent,85));
 disc_alpha(43,34,19,accent,36);
 label(38,27,"M",0.72f,ink);
 clipped(66,20,"MAIZO",0.72f,ink,8);
 char sub[48];
 int count=library_total(l,u->system,"",0);
 snprintf(sub,sizeof(sub),"%s  ·  %d %s",sys_names[u->system],count,
          count==1?"jogo":"jogos");
 clipped(66,40,sub,0.54f,muted,30);
 for(int k=0;k<SYSTEM_COUNT;k++){
  float x=238+k*30;
  int selected=(int)u->system==k;
  if(selected){
   disc_alpha((int)x+14,32,17,accent,52);
   rounded_alpha(x+4,52,20,3,accent,225);
  }
  Game icon;platform_game(&icon,k,1);
  if(!cover_draw_icon(&icon,x+2,18,24,28))
   clipped(x+3,26,sys_short[k],0.50f,selected?accent:muted,5);
  if(!selected)maizo_video_rect_alpha(x+2,18,24,28,0xff020604u,70);
 }
 /* Status cluster, right-aligned like the Xbox clock area. */
 disc(522,32,4,u->storage_usb?0xff70ddaau:0xff5a6a5eu);
 clipped(530,25,"USB",0.54f,u->storage_usb?ink:muted,4);
 disc(566,32,4,u->storage_sd?0xff70ddaau:0xff5a6a5eu);
 clipped(574,25,"SD",0.54f,u->storage_sd?ink:muted,3);
 rounded_alpha(596,22,30,20,accent,c->video_backend?210:70);
 clipped(601,26,c->video_backend?"GX":"VI",0.54f,
         c->video_backend?0xff0a1710u:ink,3);
}

static void dim_unfocused(float x,float y,float w,float h){
 /* PS5/Xbox: unfocused art recedes so focus reads instantly. */
 maizo_video_rect_alpha(x,y,w,h,0xff020604u,TOK_DIM_UNFOCUSED);
 maizo_video_rect_alpha(x,y,w,1,0xffeaffeeu,26);
}
static void meta_chip(float x,float y,const char*text,unsigned col){
 float w=txt_width(text,0.52f,0)+22.0f; if(w>190)w=190;
 rounded_alpha(x,y,w,TOK_META_CHIP_H,0xff020604u,150);
 rounded_alpha(x,y,w,1,col,120);
 clipped_fit(x+11,y+5,text,0.52f,ink,w-18,0);
}
static void xbox_tile_shadow(float x,float y,float w,float h){
 rounded_alpha(x+3,y+6,w,h,0xff010403u,120);
}

/* Square game tile, cover filling the whole tile, name on a dark
 * strip at the bottom (focused tile only, like Xbox). */
static void xbox_game_tile(const State*u,const Library*l,int pos,
                           float x,float y,float s,int focused){
 const Game*g=game_at(u,l,0,pos);
 if(focused){
  /* Focus grow: the big tile scales up into place with easing. */
  float inset=(1.0f-focus_anim)*6.0f;
  x+=inset;y+=inset;s-=inset*2.0f;
 }
 xbox_tile_shadow(x,y,s,s);
 if(focused)glow_frame(x,y,s,s,accent,(unsigned)u->frame);
 if(!g||!cover_draw_fill(g,x,y,s,s)){
  if(g)modern_cover_fallback(g,x,y,s,s);
  else rounded(x,y,s,s,card);
 }
 if(focused){
  for(int i=0;i<4;i++)maizo_video_rect_alpha(x,y+s-44+i*11,s,11,0xff020604u,70+i*38);
  maizo_video_rect_alpha(x,y,s,22,0xffeaffeeu,34);
  clipped_fit(x+10,y+s-26,g?g->name:"SEM TÍTULO",0.68f,ink,s-20,0);
  rounded_alpha(x,y,s,2,0xffeaffeeu,70);
 }
 if(!focused)dim_unfocused(x,y,s,s);
 if(g&&g->favorite){disc_alpha((int)(x+s-12),(int)(y+12),7,0xff020604u,160);disc((int)(x+s-12),(int)(y+12),4,accent);}
}

/* Square platform tile (empty-library shelf + system shortcuts). */
static void xbox_platform_tile(int sys,float x,float y,float s,int focused){
 Game icon;platform_game(&icon,sys,0);
 xbox_tile_shadow(x,y,s,s);
 if(focused)glow_frame(x,y,s,s,accent,0);
 if(!cover_draw_fill(&icon,x,y,s,s)){
  rounded(x,y,s,s,card);
  clipped(x+10,y+s*0.42f,sys_short[sys],0.90f,ink,6);
 }
 if(!focused)dim_unfocused(x,y,s,s-26);
 maizo_video_rect_alpha(x,y+s-26,s,26,0xff020604u,150);
 clipped(x+8,y+s-19,sys_short[sys],0.56f,ink,8);
}

/* Wide second-row card: art or solid tint, glyph, label bottom-left. */
static void xbox_card_focused(const Game*art_game,float x,const char*glyph,
                      const char*title,const char*detail,unsigned tint,
                      int focused){
 float y=XB_CARD_Y,w=140,h=XB_CARD_H;
 if(focused){y-=TOK_FOCUS_LIFT;} /* PS5 card lift */
 xbox_tile_shadow(x,y,w,h);
 if(focused)glow_frame(x,y,w,h,accent,0);
 if(!art_game||!cover_draw_fill(art_game,x,y,w,h)){
  quad(x,y,w,h,mix_rgb(0xff0a1710u,tint,66),mix_rgb(0xff0a1710u,tint,30));
  disc_alpha((int)(x+w-36),(int)(y+30),34,tint,26);
 }
 if(!focused)dim_unfocused(x,y,w,h-46);
 maizo_video_rect_alpha(x,y,w,18,0xffeaffeeu,focused?30:14);
 maizo_video_rect_alpha(x,y+h-46,w,46,0xff020604u,158);
 disc_alpha((int)(x+24),(int)(y+26),19,tint,focused?86:44); disc_alpha((int)(x+24),(int)(y+26),15,0xff020604u,120);
 clipped(x+17,y+18,glyph,0.66f,ink,4);
 clipped(x+10,y+h-38,title,0.62f,ink,22);
 clipped(x+10,y+h-18,detail,0.50f,muted,26);
}

/* Title block in the open fanart area above the small tiles. */
static void xbox_title_block(const char*title,const char*line1,
                             const char*line2){
 /* Title arrives with the fanart: short slide + fade, eased. */
 float dx=(1.0f-focus_anim)*16.0f*(float)focus_dir;
 title_scrim(216,96,412,104);
 unsigned saved=text_alpha;
 text_alpha=(unsigned)(110.0f+145.0f*focus_anim);
 if(txt_width(title,TOK_TITLE_SCALE,1)>384.0f){
  /* Long names shrink one step, then ellipsis-truncate. */
  clipped_fit(232+dx,112,title,0.92f,ink,384,1);
 }else title_text(232+dx,112,title,TOK_TITLE_SCALE,ink);
 if(line1)clipped_fit(234+dx,146,line1,0.62f,muted,380,0);
 if(line2)meta_chip(232+dx,168,line2,accent);
 text_alpha=saved;
}

/* Home (layout MODERNO): Xbox dashboard. Left/right picks the game,
 * up/down or L/R changes platform (main.c), A starts, Y library. */
static void shelf_dashboard(const State*u,const Library*l,const Config*c){
 const int system=(int)u->system;
 int count=library_total(l,u->system,"",0);
 int selected=u->selected;
 if(selected<0)selected=0;
 if(count>0&&selected>=count)selected=count-1;
 const Game*g=count>0?game_at(u,l,0,selected):NULL;
 xbox_backdrop(u,l,c,g);

 if(g){
  xbox_game_tile(u,l,selected,XB_BIG_X,XB_BIG_Y,XB_BIG_S,1); cover_reflection(g,XB_BIG_X,XB_BIG_Y+XB_BIG_S+3,XB_BIG_S);
  for(int slot=0;slot<4;slot++){
   float x=232+slot*96+(1.0f-focus_anim)*26.0f*(float)focus_dir;
   if(slot<count-1)
    xbox_game_tile(u,l,(selected+slot+1)%count,x,XB_SMALL_Y,XB_SMALL_S,0);
   else
    xbox_platform_tile((system+slot+1)%SYSTEM_COUNT,x,XB_SMALL_Y,XB_SMALL_S,0);
  }
 }else{
  /* Empty system: the platform itself is the big Xbox tile. */
  Game icon;platform_game(&icon,system,0);
  xbox_tile_shadow(XB_BIG_X,XB_BIG_Y,XB_BIG_S,XB_BIG_S);
  glow_frame(XB_BIG_X,XB_BIG_Y,XB_BIG_S,XB_BIG_S,accent,(unsigned)u->frame);
  if(!cover_draw_fill(&icon,XB_BIG_X,XB_BIG_Y,XB_BIG_S,XB_BIG_S))
   rounded(XB_BIG_X,XB_BIG_Y,XB_BIG_S,XB_BIG_S,card);
  maizo_video_rect_alpha(XB_BIG_X,XB_BIG_Y+XB_BIG_S-64,XB_BIG_S,64,
                         0xff020604u,186);
  clipped(XB_BIG_X+10,XB_BIG_Y+XB_BIG_S-56,"Nenhum titulo ainda",0.66f,ink,24);
  clipped(XB_BIG_X+10,XB_BIG_Y+XB_BIG_S-34,
          l->scanning?"Indexando USB/SD...":"Adicione jogos no USB ou SD",
          0.54f,muted,30);
  clipped(XB_BIG_X+10,XB_BIG_Y+XB_BIG_S-16,"A abre esta biblioteca",
          0.54f,accent,26);
  for(int slot=0;slot<4;slot++)
   xbox_platform_tile((system+slot+1)%SYSTEM_COUNT,
                      232+slot*96+(1.0f-focus_anim)*26.0f*(float)focus_dir,
                      XB_SMALL_Y,XB_SMALL_S,0);
 }

 char line1[64],line2[64];
 int ready=module_available((System)system);
 snprintf(line1,sizeof(line1),"%d %s  ·  %s",count,
          count==1?"jogo":"jogos",ready?"Nucleo pronto":"Nucleo ausente");
 snprintf(line2,sizeof(line2),"%02d / %02d  ·  %s",
          system+1,SYSTEM_COUNT,ready?"Nucleo pronto":"Nucleo ausente");
 xbox_title_block(g?g->name:sys_names[system],line1,line2);

 /* Xbox-style shelves with real data: the most recent launch across
  * every system and the favorites count, not decorative cards. */
 const Game*recent=NULL;const Game*favorite=NULL;int favorites=0;
 for(int i=0;i<l->count;i++){
  const Game*it=&l->games[i];
  if(it->recent_rank&&(!recent||it->recent_rank<recent->recent_rank))
   recent=it;
  if(it->favorite){favorites++;if(!favorite)favorite=it;}
 }
 char fav_detail[48];
 if(favorites)snprintf(fav_detail,sizeof(fav_detail),
   "%d %s - START > Mostrar so favoritos",favorites,
   favorites==1?"favorito":"favoritos");
 else snprintf(fav_detail,sizeof(fav_detail),"Marque com Z na biblioteca");
 /* Focusable card shelf: DOWN from the games row lands here. */
 int card_focus=u->home_row==1?u->home_card:-1;
 /* UI-10 shelf: card shows the 3 newest recents, A launches newest. */
 char recent_detail[96];
 if(recent){
  const Game*top[3]={0};int nt=0;
  for(int i=0;i<l->count;i++){const Game*it=&l->games[i];
   if(!it->recent_rank)continue;
   int pos=nt<3?nt++:2;
   if(nt==3&&it->recent_rank>=top[2]->recent_rank)continue;
   while(pos>0&&top[pos-1]&&it->recent_rank<top[pos-1]->recent_rank){top[pos]=top[pos-1];pos--;}
   top[pos]=it;
  }
  snprintf(recent_detail,sizeof(recent_detail),"%s%s%s%s%s",
   top[0]?top[0]->name:"",top[1]?" · ":"",top[1]?top[1]->name:"",
   top[2]?" · ":"",top[2]?top[2]->name:"");
 }else snprintf(recent_detail,sizeof(recent_detail),"Nenhum jogo ainda");
 xbox_card_focused(recent,28,"R","Continuar jogando",
           recent_detail,accent,card_focus==0);
 xbox_card_focused(favorite,177,"F",mz_str(MZ_STR_FAVORITES),fav_detail,accent,card_focus==1);
 xbox_card_focused(g,326,"Y","Meus jogos e apps",mz_str(MZ_STR_LIBRARY),accent,card_focus==2);
 xbox_card_focused(NULL,475,"S",mz_str(MZ_STR_SETTINGS_GENERAL),"Guide / opções",accent,card_focus==3);
}

/* Library (layout MODERNO): same Xbox dashboard, focused game big,
 * next games small, actions as wide cards. A opens, Y details,
 * X search, Z home, START options (main.c). */
static void dashboard(const State*u,const Library*l,const Config*c){
 int n=count_items(u,l,0);
 if(n<=0)return;
 int focused=u->selected;
 if(focused<0)focused=0;
 if(focused>=n)focused=n-1;
 const Game*g=game_at(u,l,0,focused);
 xbox_backdrop(u,l,c,g);

 xbox_game_tile(u,l,focused,XB_BIG_X,XB_BIG_Y,XB_BIG_S,1); cover_reflection(g,XB_BIG_X,XB_BIG_Y+XB_BIG_S+3,XB_BIG_S);
 for(int slot=0;slot<4;slot++){
  float x=232+slot*96+(1.0f-focus_anim)*26.0f*(float)focus_dir;
  if(slot<n-1)
   xbox_game_tile(u,l,(focused+slot+1)%n,x,XB_SMALL_Y,XB_SMALL_S,0);
  else
   xbox_platform_tile(((int)u->system+slot+1)%SYSTEM_COUNT,x,
                      XB_SMALL_Y,XB_SMALL_S,0);
 }

 char line1[80],line2[80];
 int ready=module_available(u->system);
 if(g&&g->year)
  snprintf(line1,sizeof(line1),"%s  ·  %u  ·  %s",sys_names[g->system],
           (unsigned)g->year,g->region[0]?g->region:"--");
 else
  snprintf(line1,sizeof(line1),"%s  ·  %d %s",u->search_global?"TODOS OS SISTEMAS":sys_names[u->system],n,
           n==1?"item":"itens");
 if(u->search[0])
  snprintf(line2,sizeof(line2),"Busca: %s  ·  %s",u->search,
           ready?"Pronto para iniciar":"Módulo ausente");
 else
  snprintf(line2,sizeof(line2),"%s%s",ready?"Pronto para iniciar":"Módulo ausente",
           g&&g->favorite?"  ·  Favorito":"");
 xbox_title_block(g?g->name:"SEM TÍTULO",line1,line2);

 xbox_card_focused(g,28,"Y",mz_str(MZ_STR_DETAILS),"Capa, dados e opções",accent,0);
 xbox_card_focused(NULL,177,"X",mz_str(MZ_STR_SEARCH),mz_str(MZ_STR_ALL_GAMES),accent,0);
 xbox_card_focused(NULL,326,"S",mz_str(MZ_STR_SYSTEM_OPTIONS),"START > Guide",accent,0);
 xbox_card_focused(NULL,475,"B",mz_str(MZ_STR_BACK),"Home do Maizo",accent,0);
}

static void no_items(const State*u,const Library*l){
 if(modern_typography){
  panel(38,137,564,266,surface);
  rounded_alpha(59,160,102,201,accent,32); disc_alpha(110,230,34,accent,60); disc(110,230,22,mix_rgb(0xff0c1a11u,accent,80)); label(104,220,"?",0.90f,ink);
  title_text(186,174,l->scanning?"Preparando sua biblioteca":
             "Nenhum jogo encontrado",1.02f,ink);
  clipped(188,208,l->scanning?l->status:
          "Confira o USB/SD, as pastas e os formatos aceitos.",
          0.67f,muted,57);
  rounded_alpha(188,246,168,30,accent,46);
  clipped(201,257,"START  CONFIGURAÇÕES",0.53f,ink,28);
  if(!u->storage_usb||!u->storage_sd)
   clipped(188,300,"Os dispositivos conectados aparecem aqui automaticamente.",
           0.60f,muted,56);
  else clipped(188,300,"USB e SD conectados. Atualize a biblioteca para reler.",
               0.60f,muted,56);
  return;
 }
 rounded(44,140,552,270,surface);
 quad(44,140,552,4,accent,accent);
 label(75,186,l->scanning?"PROCURANDO JOGOS...":"NENHUM ARQUIVO ENCONTRADO",1.42f,ink);
 clipped(76,232,l->scanning?l->status:"CONFIRA USB/SD, PASTAS E FORMATOS ACEITOS.",1.02f,muted,56);
 label(75,272,"B  VOLTAR",0.98f,muted);
 label(75,296,"START  AJUSTES",0.98f,muted);
 if(!u->storage_usb)label(75,332,"USB NÃO MONTADO: CONECTE E AGUARDE A LEITURA.",0.92f,0xffe7ab89u);
 if(u->storage_usb)label(75,332,"USB PRONTO. SD TAMBÉM É SUPORTADO.",0.92f,0xff9fd7b0u);
}
static void catalog(const State*u,const Library*l,const Config*c,int home){
 if(home&&layout_of(c)==2){shelf_dashboard(u,l,c);return;}
 if(!home&&layout_of(c)==2&&count_items(u,l,0)>0){dashboard(u,l,c);return;}
 /* Shared title and live storage status on BOTH home and game libraries. */
 section_title(u,l,c,home);
 if(!count_items(u,l,home)){no_items(u,l);return;}
 switch(layout_of(c)){
  case 1:split_list(u,l,home);break;
  case 2:dashboard(u,l,c);break;
  case 3:carousel(u,l,home);break;
  default:grid(u,l,c,home);break;
 }
}
static void detail(const State*u,const Library*l,const Config*c){
 if(u->detail<0||u->detail>=l->count)return;
 const Game*g=&l->games[u->detail];
 /* Same fanart language as home/library: the game's art fills the
  * screen behind the glass panels (crossfades from the library). */
 xbox_backdrop(u,l,c,g);
 clipped(35,92,mz_str(MZ_STR_DETAILS),0.62f,accent,20); title_scrim(28,78,584,40);
 panel(32,126,206,288,surface);
 rounded_alpha(44,138,182,252,
               modern_typography?0xff17301fu:0xff2f4550u,
               modern_typography?176:255);
 quad(44,138,182,3,accent,accent);
 clipped(78,258,sys_short[g->system],1.66f,ink,8);
 /* Cover must always belong to the actual selected detail game. */
 if(modern_typography){
  glow_frame(47,141,176,236,accent,(unsigned)u->frame);
  if(!cover_draw_tilted(g,47,141,176,236,-3.0f))
   modern_cover_fallback(g,47,141,176,236);
  cover_reflection(g,47,379,176);
 }else cover_draw(g,47,141,176,236);
 panel(248,126,360,288,0xff1a262du);
 clipped_fit(266,142,g->name,1.30f,ink,332,1);
 {int present=module_variant_available(g->system,&u->game_config);
  const char*engine=g->system==SYSTEM_PS1?(u->game_config.ps1_engine?"WIISX 4.2.2":"WIISXRX"):
   g->system==SYSTEM_MEDIA?(u->game_config.media_player?"WIIMC ORIGINAL":"WIIMC-SSLC HID"):
   module_name(g->system);
  char mod[80];snprintf(mod,sizeof(mod),"MÓDULO  %s  ·  %s",engine,
                        present?"PRESENTE":"AUSENTE");
  clipped(266,184,mod,0.86f,present?muted:0xffe7ab89u,48);}
 {char id[80];
  if(g->id[0])snprintf(id,sizeof(id),"ID  %.6s%s%s",g->id,
    g->product_code[0]?"  ·  CÓDIGO ":"",g->product_code);
  else if(g->product_code[0])snprintf(id,sizeof(id),"CÓDIGO  %s",g->product_code);
  else snprintf(id,sizeof(id),"ID  --");
  /* Clip ID/code to its column: a long product_code must never
   * invade the TAMANHO field at x=430 (continuous round 1). */
  clipped_fit(266,212,id,0.92f,0xffd4e4e8u,156,0);}
 {char sz[64];
  if(g->size_kb>=1024*1024)snprintf(sz,sizeof(sz),"TAMANHO  %u.%u GB",g->size_kb/(1024*1024),(g->size_kb/(1024*1024/10))%10);
  else if(g->size_kb>=1024)snprintf(sz,sizeof(sz),"TAMANHO  %u MB",g->size_kb/1024);
  else if(g->size_kb)snprintf(sz,sizeof(sz),"TAMANHO  %u KB",g->size_kb);
  else snprintf(sz,sizeof(sz),"TAMANHO  --");
  label(430,212,sz,0.92f,0xffd4e4e8u);}
 clipped_fit(266,242,g->path,0.62f,muted,332,0);
 if(g->system==SYSTEM_HB && g->description[0])
  clipped(266,274,g->description,0.84f,muted,50);
 else if(g->system==SYSTEM_MEDIA){
  /* PAL-M/NTSC forced mode requires the rebuilt WiiMC adapter. */
  unsigned requested=u->game_config.tv_module[SYSTEM_MEDIA];
  requested=requested?requested-1:u->game_config.tv_global;
  static const char*tvnames[]={"AUTO","NTSC","PAL50","PAL60","PAL-M"};
  char line[72];
  const char *player=u->game_config.media_player?
    (u->game_config.media_autoboot?"WIIMC COMPAT / SEM HID (ESTÁVEL)":"WIIMC ORIGINAL (ESTÁVEL)"):
    "WIIMC HID (EXPERIMENTAL)";
  snprintf(line,sizeof(line),"VIDEO %s  |  %s", tvnames[requested<=4?requested:0],
           requested?(module_variant_available(SYSTEM_MEDIA,&u->game_config)?"WIIMC MOD":"FALTA WIIMC MOD"):
           player);
  clipped(266,274,line,0.82f,requested&&!module_variant_available(SYSTEM_MEDIA,&u->game_config)?0xffe7ab89u:muted,52);
  if(requested && !module_variant_available(SYSTEM_MEDIA,&u->game_config))
   clipped(266,296,"PAL-M/CRT precisa do WiiMC adaptado (não original).",0.72f,0xffe7ab89u,58);
  rounded(266,306,324,18,0xff15242au);
  quad(266,306,2,18,accent,accent);
  clipped(276,312,u->game_config.media_autoboot?
          (u->game_config.media_player?"DIRETO  /  SEM HID (ESTÁVEL)":"DIRETO  /  HID EXPERIMENTAL"):
          (u->game_config.media_player?"NAVEGADOR  /  SEM HID":"NAVEGADOR  /  HID EXPERIMENTAL"),0.72f,accent,40);
 }
 else {
  unsigned requested=u->game_config.tv_module[g->system];
  requested=requested?requested-1:u->game_config.tv_global;
  static const char*tvnames[]={"AUTO","NTSC","PAL50","PAL60","PAL-M"};
  char line[96]; snprintf(line,sizeof(line),"VÍDEO  %s  (FRONTEND; JOGO SEGUE O MÓDULO)", tvnames[requested<=4?requested:0]);
  /* WI-04/GC-05/PS-03/SN-03/GBA-04/GB-04: the honest per-system
   * declaration takes this line; TV standard stays in settings. */
  {MzDetailCtx ctx;memset(&ctx,0,sizeof(ctx));
   ctx.system=(int)g->system;ctx.path=g->path;ctx.id=g->id;
   ctx.cart_flags=g->cart_flags;
   ctx.ps1_engine=(int)u->game_config.ps1_engine;
   ctx.gc_multi=(int)u->game_config.gc_mc_multi;
   char note[192];
   if(mz_detail_note(&ctx,note,sizeof(note)))
    clipped_fit(266,274,note,0.72f,0xffd4e4e8u,332,0);
   else
    clipped_fit(266,274,line,0.82f,muted,332,0);
  }
  if(g->system==SYSTEM_PS1)
   clipped_fit(266,296,ps1_bios_present()?
    "BIOS PS1: ENCONTRADA (SUA COPIA)":
    "BIOS PS1: AUSENTE - COLOQUE SCPH1001.BIN EM WIISXRX/BIOS (NÃO DISTRIBUÍMOS BIOS)",
    0.72f,ps1_bios_present()?muted:0xffe7ab89u,332,0);
 }
 {char meta[112]="";
  if(g->publisher[0]||g->players)
   snprintf(meta,sizeof(meta),"%s%s%s%u JOGADOR%s",
    g->publisher,g->publisher[0]&&g->players?"  |  ":"",
    g->players?"":"",g->players,g->players>1?"ES":"");
  if(meta[0])clipped_fit(266,318,meta,0.78f,muted,332,0);
  else if(g->description[0]&&g->system!=SYSTEM_HB)
   clipped_fit(266,318,g->description,0.78f,muted,332,0);}
 if(g->dup_of>=0&&g->dup_of<l->count){
  /* CP-09: duplicate is visible, never hidden; primary copy path
   * tells the user which file this one duplicates. */
  char dup[96];
  snprintf(dup,sizeof(dup),"DUPLICADO DE %s",l->games[g->dup_of].path);
  clipped_fit(266,318,dup,0.72f,0xffe7ab89u,332,0);
 }
 if(g->system!=SYSTEM_MEDIA&&(g->favorite||g->recent_rank)){
  char marks[72];
  snprintf(marks,sizeof(marks),"%s%s%s",
   g->favorite?"FAVORITO":"",
   g->favorite&&g->recent_rank?"  |  ":"",
   g->recent_rank?"JOGADO RECENTEMENTE":"");
  label(266,300,marks,0.82f,accent);
 }
 int can=module_variant_available(g->system,&u->game_config);
 glow_frame(266,330,324,54,accent,(unsigned)u->frame);
 rounded_alpha(266,330,324,54,
               can?(modern_typography?mix_rgb(0xff17331fu,accent,54):
                    mix_rgb(0xff2d4a4fu,accent,40)):0xff6a4343u,
               modern_typography?205:255);
 quad(266,330,324,2,can?accent:0xffd07b7bu,can?accent:0xffd07b7bu);
 char start_label[40];snprintf(start_label,sizeof(start_label),"A   %s",mz_str(MZ_STR_START));
 label(292,348,can?start_label:"MÓDULO NÃO INSTALADO",1.24f,ink);
 game_metadata(g,393);
}
static void search_ui(const State*u,const Library*l){
 const char*alphabet=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
 title_text(36,88,mz_str(u->search_global?MZ_STR_SEARCH_ALL:MZ_STR_SEARCH),1.18f,ink);
 char count[45];snprintf(count,sizeof(count),"%d %s",count_items(u,l,0),mz_str(MZ_STR_RESULTS));
 clipped(450,94,count,0.90f,muted,20);
 panel(34,126,571,44,surface);
 quad(34,126,571,2,accent,accent);
 clipped(50,141,u->search[0]?u->search:mz_str(MZ_STR_TYPE_NAME),1.10f,u->search[0]?ink:muted,48);
 if(u->search[0]&&!count_items(u,l,0)){
  glass(34,398,571,36,accent,168);
  clipped_fit(50,408,mz_str(MZ_STR_NO_RESULTS),0.70f,ink,540,0);
  clipped_fit(320,408,mz_str(MZ_STR_ERASE_HINT),0.62f,muted,270,0);
 }
 int n=(int)strlen(alphabet);
 for(int i=0;i<n;i++){
  int col=i%8,row=i/8;
  float x=48+col*70.0f,y=184+row*43.0f;
  int sel=i==u->search_index;
  if(sel)glow_frame(x,y,56,35,accent,(unsigned)u->frame);
  rounded_alpha(x,y,56,35,sel?mix_rgb(0xff172d1eu,accent,75):surface,
                sel?216:176);
  if(sel)quad(x,y,56,2,0xfff2fbffu,0xfff2fbffu);
  char t[2]={alphabet[i]==' '?'_':alphabet[i],0};
  txt(x+21,y+11,t,1.25f,sel?0xff0f171bu:ink,1);
 }
}
static void welcome(const State*u,const Config*c){
 /* First-run guide (UI-16), Xbox/PS5 onboarding language: one focused
  * row at a time, value pills, folders and controls stated plainly.
  * Rows: IDIOMA / TEMA / LAYOUT / RENDERIZADOR / CONTINUAR (main.c). */
 disc_alpha(520,110,110,accent,26);
 title_text(44,88,mz_str(MZ_STR_WELCOME),1.18f,ink);
 clipped_fit(47,124,mz_str(MZ_STR_YOUR_WII),0.68f,muted,540,0);
 glass(42,152,559,238,accent,180);
 const char*labels[5]={mz_str(MZ_STR_LANGUAGE),mz_str(MZ_STR_THEME),
  mz_str(MZ_STR_LAYOUT),mz_str(MZ_STR_RENDERER),mz_str(MZ_STR_CONTINUE)};
 char values[5][40];
 snprintf(values[0],40,"%s",mz_lang_name((int)c->language));
 snprintf(values[1],40,"%s",premium_themes[c->theme%6]);
 snprintf(values[2],40,"%s",layout_name[layout_of(c)]);
 snprintf(values[3],40,"%s",c->video_backend?"GX (PADRÃO)":"VI SEGURO");
 snprintf(values[4],40,"%s",mz_str(MZ_STR_OPEN_HOME));
 for(int row=0;row<5;row++){
  float y=160+row*33;int sel=u->welcome_row==row;
  if(sel)glow_frame(62,y,515,30,accent,(unsigned)u->frame);
  rounded_alpha(62,y,515,30,row==4?accent:sel?mix_rgb(0xff172d1eu,accent,70):surface,row==4?(sel?235:170):sel?220:150);
  clipped_fit(80,y+9,labels[row],0.68f,row==4?0xff0a1710u:sel?ink:muted,230,0);
  clipped_fit(330,y+9,values[row],0.68f,sel?accent:ink,200,0);
  if(row<4)clipped(540,y+9,"< >",0.68f,muted,4);
 }
 for(int d=0;d<5;d++)disc(560+d*14,142,3,d==u->welcome_row?accent:muted);
 clipped(69,340,"JOGOS: wbfs/  games/  roms/  ps1/  media/  (USB ou SD)",0.66f,muted,66);
 clipped(69,364,"CONTROLES: WIIMOTE, CLASSIC, GAMECUBE, USB HID, TECLADO",0.66f,muted,66);
 clipped(69,386,"A ALTERA/CONFIRMA  ·  B VAI PARA CONTINUAR",0.66f,accent,66);
}
static void hid_page(const State*u){
 HidDiagnostics d;input_hid_diagnostics(&d);
 static const char*devices[]={"WIIMOTE","CLASSIC/NUNCHUK","GAMECUBE",
                              "USB HID","TECLADO USB"};
 title_text(42,90,mz_str(MZ_STR_DIAGNOSTICS),1.50f,ink);
 panel(34,124,572,292,surface);
 char s[160];
 snprintf(s,sizeof(s),"ULTIMO CONTROLE USADO: %s",
          devices[d.last_device>=0&&d.last_device<5?d.last_device:0]);
 label(48,146,s,1.00f,accent);
 snprintf(s,sizeof(s),"WIIMOTE/CLASSIC %08X   GAMECUBE %04X",
          d.wpad_held,d.pad_held);
 label(48,172,s,0.94f,ink);
 snprintf(s,sizeof(s),"USB HID %04X:%04X %s REL %u ERROS %u PERFIL %s MULTIIN %u",
   d.vid,d.pid,d.connected?"CONECTADO":"AUSENTE",d.reports,d.read_errors,
   d.profile_loaded==1?"INI":d.profile_loaded==2?"DESCRITOR":"-",
   d.multiin);
 label(48,198,s,0.94f,d.connected?0xff9fe7b8u:muted);
 snprintf(s,sizeof(s),"TECLADO USB %04X:%04X %s  RELATORIOS %u",
   d.keyboard_vid,d.keyboard_pid,
   d.keyboard_connected?"CONECTADO":"AUSENTE",d.keyboard_reports);
 label(48,224,s,0.94f,d.keyboard_connected?0xff9fe7b8u:muted);
 for(int i=0;i<4;i++){
  snprintf(s,sizeof(s),"USB PORTA %d  BOT: %04X   X %+4d   Y %+4d",
   i+1,d.held[i],d.stick_x[i],d.stick_y[i]);
  if(modern_typography){
   rounded_alpha(47,248+i*30,546,26,i==0?accent:0xffaaffbbu,i==0?42:20);
   rounded_alpha(48,249+i*30,544,24,i==0?0xff1c3625u:0xff122018u,
                 i==0?210:166);
  }else rounded(48,249+i*30,544,24,i==0?0xff22343au:0xff1b2830u);
  label(58,256+i*30,s,0.92f,ink);
 }
 snprintf(s,sizeof(s),"USB %s  /  SD %s  -  APERTE BOTOES PARA TESTAR",
  u->storage_usb?"MONTADO":"AUSENTE",u->storage_sd?"MONTADO":"AUSENTE");
 label(48,388,s,0.90f,u->storage_usb?0xff77d5a6u:0xffe2a68au);
 /* Honest limits (IN-07): say what cannot work before the user buys
  * or blames the frontend. XInput-only pads, generic Bluetooth and
  * receivers needing special init have no USB HID path here. */
 label(48,404,"NAO FUNCIONA: XINPUT SEM HID, BLUETOOTH GENERICO, RECEPTOR ESPECIAL",0.80f,0xffe2a68au);
 /* IN-08/IN-14 entry points: three focusable chips under the panel. */
 {static const char*rows[3]={"REMAPEAR BOTÕES","PERFIL HID ASSISTIDO","VOLTAR"};
  static const float xs[3]={42,238,452};
  static const float ws[3]={188,206,146};
  for(int row=0;row<3;row++){
   int sel=u->hid_row==row;
   if(sel)glow_frame(xs[row],418,ws[row],22,accent,(unsigned)u->frame);
   rounded_alpha(xs[row],418,ws[row],22,sel?accent:0xffd9ffe0u,sel?70:20);
   rounded_alpha(xs[row]+1,419,ws[row]-2,20,0xff08130cu,170);
   clipped(xs[row]+10,424,rows[row],0.66f,sel?ink:muted,24);
  }
 }
}

/* IN-08: capture screen. Each row shows target <- source action (the
 * button that produces that action today). Scope row cycles
 * global/system/game; support declaration is always visible. */
static void remap_page(const State*u,const Library*l){
 static const int actions[14]={
  MZ_RA_UP,MZ_RA_DOWN,MZ_RA_LEFT,MZ_RA_RIGHT,MZ_RA_ACCEPT,MZ_RA_BACK,
  MZ_RA_SEARCH,MZ_RA_DETAIL,MZ_RA_TAB_PREV,MZ_RA_TAB_NEXT,MZ_RA_SETTINGS,
  MZ_RA_REFRESH,MZ_RA_PAGE_UP,MZ_RA_PAGE_DOWN
 };
 title_text(42,84,"REMAPEAR BOTÕES",1.50f,ink);
 char s[192];
 const char*scope=u->remap_scope==MZ_REMAP_SCOPE_SYSTEM?"SISTEMA":
                  u->remap_scope==MZ_REMAP_SCOPE_GAME?"JOGO":"GLOBAL";
 if(u->remap_scope==MZ_REMAP_SCOPE_GAME&&
    u->detail>=0&&u->detail<l->count)
  snprintf(s,sizeof(s),"ESCOPO: JOGO - %.40s",l->games[u->detail].name);
 else if(u->remap_scope==MZ_REMAP_SCOPE_SYSTEM)
  snprintf(s,sizeof(s),"ESCOPO: SISTEMA - %s",system_title(u->system));
 else snprintf(s,sizeof(s),"ESCOPO: %s",scope);
 clipped(48,108,s,0.78f,accent,72);
 panel(34,126,572,272,surface);
 for(int row=0;row<17;row++){
  int col=row<9?0:1;
  int line=row<9?row:row-9;
  float x=col?330:48,y=136+line*29;
  int sel=u->remap_row==row;
  if(sel){
   glow_frame(x-4,y-3,262,25,accent,(unsigned)u->frame);
   rounded_alpha(x-4,y-3,262,25,accent,46);
  }
  if(row==0)snprintf(s,sizeof(s),"< ESCOPO: %s >",scope);
  else if(row==15)snprintf(s,sizeof(s),"RESTAURAR PADRAO DO ESCOPO");
  else if(row==16)snprintf(s,sizeof(s),"VOLTAR");
  else{
   int target=actions[row-1];
   snprintf(s,sizeof(s),"%s <- %s",mz_remap_action_label(target),
            mz_remap_action_label(u->remap_edit.src[target]));
  }
  clipped(x,y,s,0.66f,sel?ink:muted,34);
 }
 if(u->remap_capturing){
  glass(92,196,456,92,accent,210);
  snprintf(s,sizeof(s),"APERTE O BOTAO PARA %s",
           mz_remap_action_label(u->remap_target));
  clipped(116,224,s,0.92f,ink,52);
  clipped(116,252,"SOLTE TUDO ANTES. HOME OU 10S CANCELA.",0.68f,muted,56);
 }
 clipped(42,406,u->remap_msg,0.66f,accent,80);
 clipped(42,424,mz_remap_support_text((int)u->system),0.60f,
         0xffe2a68au,88);
}
/* IN-14: assisted profile wizard. The pad being profiled only feeds
 * raw reports; another controller drives the steps. */
static void wizard_page(const State*u){
 title_text(42,84,"PERFIL HID ASSISTIDO",1.50f,ink);
 HidDiagnostics d;input_hid_diagnostics(&d);
 char s[192];
 snprintf(s,sizeof(s),"USB %04X:%04X %s  RELATORIO %u BYTES  CAPTURADOS %d",
  d.raw_vid?d.raw_vid:d.vid,d.raw_pid?d.raw_pid:d.pid,
  d.raw_seq?"RECEBENDO":"AGUARDANDO",d.raw_len,
  mz_wiz_captured_count(&u->wiz));
 clipped(48,108,s,0.74f,accent,80);
 panel(34,126,572,252,surface);
 int step=u->wiz.step;
 snprintf(s,sizeof(s),"PASSO %d DE %d",step>17?17:step,17);
 clipped(48,142,s,0.72f,muted,40);
 clipped(48,168,mz_wiz_step_label(step),1.02f,ink,64);
 if(step==MZ_WIZ_BASELINE)
  clipped(48,200,"SOLTE TUDO NO USB E APERTE A NO WIIMOTE/GC/TECLADO.",
          0.72f,muted,76);
 else if(step>=MZ_WIZ_DONE)
  clipped(48,200,mz_wiz_can_save(&u->wiz)?
   "A SALVA controllers/VID_PID.ini E RECONECTA O HID.":
   "FALTAM BOTOES (A, B E 4 NO TOTAL): ESQUERDA VOLTA.",
          0.72f,muted,76);
 else
  clipped(48,200,"APERTE SO ESSE BOTAO/EIXO NO USB E SOLTE.",
          0.72f,muted,76);
 clipped(48,232,u->wiz_msg,0.70f,accent,80);
 clipped(48,272,"DIREITA PULA PASSO  ESQUERDA VOLTA  B CANCELA",
         0.70f,muted,76);
 clipped(48,300,"SO HID USB CLASSICO: XINPUT/VENDOR/BLUETOOTH NAO GERA PERFIL.",
         0.66f,0xffe2a68au,84);
 clipped(48,326,"EIXO INVERTIDO, FORA DO CENTRO OU 16 BITS E RECUSADO, NAO SALVO ERRADO.",
         0.66f,0xffe2a68au,88);
 clipped(48,352,"PERFIL VALE NO FRONTEND E NO MAIZOGAMECUBE (CONTROLLER.INI).",
         0.66f,muted,84);
 /* progress dots: one per capture step */
 for(int i=1;i<=17;i++){
  unsigned col=i<step?accent:i==step?ink:muted;
  disc(58+i*30,404,i==step?7:5,col);
 }
}
static void cover_pick_ui(const State*u,const Library*l,const Config*c){
 label(38,80,mz_str(MZ_STR_COVER_CENTER),1.55f,ink);
 static const char*systems[]={"WII","GAMECUBE","PLAYSTATION 1","SNES","NES","GBA","GB / GBC","MIDIA (POSTER LOCAL)","HOMEBREW (ICON.PNG)"};
 static const char*names[]={
  "WII","GAMECUBE","PLAYSTATION 1","SNES","NES","GBA","GB / GBC",
  "MIDIA (POSTER LOCAL)","HOMEBREW (ICON.PNG)",
  "SELECIONAR TODOS","LIMPAR SELECAO","ATUALIZAR EXISTENTES",
  "FONTE PREFERIDA","TIPO DE IMAGEM","REGIAO PRIORITARIA",
  "MODO DOWNLOAD","REDE / CERTIFICADO SSL","RECONSTRUIR CACHE RAM",
  "TRAVAR CAPA DO JOGO SELECIONADO","MODO OFFLINE (SEM REDE)","INICIAR DOWNLOAD"
 };
 int sys=u->covers_row<9?u->covers_row:(int)u->system;
 char stats[104];
 if(sys>=0&&sys<SYSTEM_COUNT)
  snprintf(stats,sizeof(stats),"%s: %d JOGOS  /  %d CAPAS  /  %d FALTANDO",
    systems[sys],u->covers_total[sys],u->covers_ready[sys],
    u->covers_total[sys]-u->covers_ready[sys]);
 else snprintf(stats,sizeof(stats),"WII / GC / PS1 / SNES / NES / GBA / GB / MIDIA / HB");
 clipped(38,109,stats,0.93f,muted,78);
 /* CP-11: offline database version/source/date, always visible
  * here; "sem database" is shown honestly when none was found. */
 {char db[200];maizo_database_info(db,sizeof(db));
  clipped_fit(38,404,db,0.62f,muted,560,0);}
 clipped_fit(38,428,mz_net_privacy_text(),0.66f,muted,560,0);
 int top=u->covers_row>9?u->covers_row-9:0;
 for(int row=top;row<21&&row<top+10;row++){
  int y=137+(row-top)*27+(int)scroll_slide(u,top);
  if(modern_typography&&u->covers_row==row){
   rounded_alpha(37,y-2,556,29,accent,72);
   rounded_alpha(39,y,552,25,0xff1a3826u,218);
  }else rounded(39,y,552,25,u->covers_row==row?0xff425d61u:surface);
  char mark[52]="";
  if(row<9)snprintf(mark,sizeof(mark),"[%c]",(u->covers_mask&(1u<<row))?'X':' ');
  else if(row==11)snprintf(mark,sizeof(mark),"[%c]",u->covers_update?'X':' ');
  else if(row==12){
   const char*v[]={"AUTO","GAMETDB","LIBRETRO"};
   snprintf(mark,sizeof(mark),"%s",v[c->cover_source%3]);
  }else if(row==13){
   const char*v[]={"FRONTAL","COMPLETA / SNAP","3D / TITULO"};
   snprintf(mark,sizeof(mark),"%s",v[c->cover_art%3]);
  }else if(row==14){
   const char*v[]={"AUTO","BR/PT","USA","EUROPA","JAPAO"};
   snprintf(mark,sizeof(mark),"%s",v[c->cover_region%5]);
  }else if(row==15){
   const char*v[]={"TODOS/FEITOS","JOGO SELECIONADO","REPETIR FALHAS"};
   snprintf(mark,sizeof(mark),"%s",v[u->covers_mode%3]);
  }else if(row==16){ /* RD-05: rotulo diz SEM TLS no legado */
   snprintf(mark,sizeof(mark),"%s",mz_cover_transport_label(c->cover_transport));
  }else if(row==19){
   snprintf(mark,sizeof(mark),"%s",c->offline_mode?"LIGADO - NADA SAI":"DESLIGADO");
  }else if(row==18){
   /* CP-14: cached lock state (main refreshes it between frames;
    * ui_draw never touches FAT). */
   (void)l;
   snprintf(mark,sizeof(mark),"%s",
            u->covers_lock_state>0?"TRAVADA":
            u->covers_lock_state==0?"LIVRE":"SEM JOGO");
  }
  clipped(52,y+8,names[row],0.91f,ink,30);
  clipped(389,y+8,mark,0.81f,accent,25);
 }
}
static void downloads_ui(void){
 MaizoCoverDownloadStatus d=maizo_cover_download_status();
 label(38,84,mz_str(MZ_STR_DOWNLOAD_COVERS),1.55f,ink);
 clipped(38,124,d.offline?"MODO OFFLINE: NENHUMA CONEXAO":
                  d.transport==1?"HTTPS VERIFICADO - CA MOZILLA":
                  d.transport==2?"MODO GX: HTTP LEGADO SEM TLS (SO CAPAS, OPT-IN)":
                  "HTTPS: GAMETDB + LIBRETRO + GITHUB (SEM HTTP)",0.94f,muted,72);
 if(d.ca_user_rejected)
  clipped_fit(38,444,"CACERT.PEM DO USUARIO INVALIDO - IGNORADO, USANDO CA EMBUTIDA.",0.66f,0xffe2a68au,560,0);
 else if(d.ca_stale)
  clipped_fit(38,444,"CA EMBUTIDA ANTIGA: ATUALIZE maizo/cacert.pem (CURL.SE) OU O FRONTEND.",0.66f,0xffe2a68au,560,0);
 if(modern_typography)panel(27,132,585,288,surface);
 char line[120];
 snprintf(line,sizeof(line),"VERIFICADOS %d / %d",d.processed,d.total);
 label(38,163,line,1.25f,ink);
 snprintf(line,sizeof(line),"NOVAS: %d   JÁ EXISTIAM: %d",d.downloaded,d.existing);
 label(38,202,line,1.05f,accent);
 snprintf(line,sizeof(line),"FALHAS %d   SSL %d   SEM TLS (HTTP GX) %d",d.failed,d.tls_errors,d.legacy_downloads);
 label(38,239,line,0.98f,ink);
 if(modern_typography){
  rounded_alpha(38,286,562,24,accent,46);
  rounded_alpha(40,288,558,20,0xff0c1710u,208);
 }else rounded(38,286,562,24,surface);
 if(d.total>0){
  int bar=d.processed*555/d.total;
  if(bar>555)bar=555;
  if(bar>0){
   if(modern_typography){
    rounded_alpha(40,288,(float)bar,20,accent,218);
    rounded_alpha(44,290,(float)(bar>12?bar-8:bar),2,
                  0xffeaffeeu,76);
   }else quad(41,290,bar,16,accent,accent);
  }
 }
 clipped_fit(38,331,d.current,1.0f,ink,560,0);
 if(!d.active&&d.failed>0){
  /* AC-09: plain cause + next step instead of a raw CURL/HTTP code;
   * the raw message stays in the diagnostic log/history detail. */
  char plain[256];
  mz_error_text(mz_i18n_lang(),mz_error_classify(d.message),NULL,
                plain,sizeof(plain));
  const char *cursor=plain;char line[160];
  for(int row=0;row<2&&mz_text_wrap(&cursor,line,sizeof(line),62);row++)
   clipped_fit(38,358+row*20,line,0.72f,0xffe2a68au,560,0);
 }else clipped_fit(38,364,d.message,0.96f,muted,560,0);
 char dl_hint[48];snprintf(dl_hint,sizeof(dl_hint),"%s",d.active?"B INTERROMPER DOWNLOAD":mz_str(MZ_STR_PRESS_AB_BACK));
 label(38,417,dl_hint,1.0f,ink);
}
/* VD-06 test pattern (MIRA): safe-area border, centre cross, grid and
 * circle so CRT overscan/geometry can be judged, not guessed. */
static void calibration_pattern(const Config*c){
 int ox=((int)c->video_x-50)*2,oy=((int)c->video_y-50)*2;
 float x=8+ox,y=8+oy,w=624.0f*c->video_w/100.0f,h=464.0f*c->video_h/100.0f;
 if(w>624)w=624;if(h>464)h=464;
 maizo_video_rect_alpha(x,y,w,2,accent,200);maizo_video_rect_alpha(x,y+h-2,w,2,accent,200);
 maizo_video_rect_alpha(x,y,2,h,accent,200);maizo_video_rect_alpha(x+w-2,y,2,h,accent,200);
 for(int i=1;i<8;i++)maizo_video_rect_alpha(x+w*i/8,y,1,h,0xffd9ffe0u,36);
 for(int i=1;i<6;i++)maizo_video_rect_alpha(x,y+h*i/6,w,1,0xffd9ffe0u,36);
 maizo_video_rect_alpha(319,120,2,240,0xffeaffeeu,140);
 maizo_video_rect_alpha(200,239,240,2,0xffeaffeeu,140);
 for(int a=0;a<360;a+=6){float r=110.0f;int px=320+(int)(r*cosf(a*0.0174533f));int py=240+(int)(r*sinf(a*0.0174533f));maizo_video_rect_alpha(px,py,3,3,accent,170);}
 clipped(16,16,"MIRA CRT: BORDA DEVE FICAR VISIVEL",0.6f,ink,48);
}
static void calibration_ui(const State*u,const Config*c){
 calibration_pattern(c);
 label(38,83,"CALIBRACAO DE VIDEO CRT",1.56f,ink);
 clipped(38,111,"VI 704 EM GERAIS: MODULOS ADAPTADOS; NAO QUALQUER HOMEBREW",0.94f,muted,77);
 const char*names[]={"CENTRO HORIZONTAL","CENTRO VERTICAL","LARGURA / VI","ALTURA DO CONTEUDO","MODO VIDEO SO FRONTEND","RESTAURAR PADRAO","SALVAR E VOLTAR"};
 const int vals[]={((int)c->video_x-50),((int)c->video_y-50),
                   (int)c->video_w,(int)c->video_h};
 for(int i=0;i<7;i++){
  int y=141+i*36;
  if(modern_typography&&i==u->calibration_row){
   rounded_alpha(37,y-2,561,39,accent,74);
   rounded_alpha(39,y,557,35,0xff1a3826u,218);
  }else rounded(39,y,557,35,i==u->calibration_row?0xff4a6e73u:surface);
  label(53,y+11,names[i],1.05f,ink);
  char value[32]="";
  if(i<2)snprintf(value,sizeof(value),"%+d",vals[i]);
  if(i>=2&&i<4)snprintf(value,sizeof(value),"%d%%",vals[i]);
   if(i==4){
    static const char *modes[]={"AUTO","480I/576I","240P/288P"};
    snprintf(value,sizeof(value),"%s",modes[c->frontend_video_mode%3]);
   }
  if(i<4)label(521,y+11,value,1.04f,ink);
   if(i==4)label(457,y+11,value,0.88f,ink);
 }
 if(u->video_preview_frames>0)
  label(40,414,"A CONFIRMA / B REVERTE MODO DE VIDEO",0.91f,0xffefbf88u);
}
static void hid_note(void){
 HidDiagnostics d;input_hid_diagnostics(&d);
 char s[128];snprintf(s,sizeof(s),"HID %04X:%04X   REL %u   ERROS %u",
   d.vid,d.pid,d.reports,d.read_errors);
 clipped(38,414,s,0.82f,muted,80);
}

/* Xbox Guide + PS5 Control Center: START/HOME opens a glass panel
 * OVER the current page (drawn underneath in ui_draw), never a
 * full-page menu that loses context. B/START closes, focus is
 * contained in the panel (main.c handle_menu). */
static void guide_overlay(const State*u,const Library*l,const Config*c){
 maizo_video_rect_alpha(0,0,640,480,0xff020604u,120);
 float x=352,w=260;
 glass(x,64,w,352,accent,196);
 disc_alpha((int)x+30,96,17,accent,54);
 clipped(x+23,89,"M",0.66f,ink,3);
 title_text(x+56,84,"GUIDE MAIZO",0.92f,ink);
 char status[64];
 snprintf(status,sizeof(status),"%s  ·  %s  ·  %s",
  u->storage_usb?"USB PRONTO":"USB AUSENTE",u->storage_sd?"SD PRONTO":"SD AUSENTE",
  c->video_backend?"GX":"VI");
 clipped(x+56,108,status,0.54f,muted,34);
 for(int row=0;row<MAIZO_MENU_COUNT;row++){
  float y=128+row*25; /* 11 rows fit above the footer */
  int selected=u->menu_row==row;
  if(selected){
   glow_frame(x+12,y,w-24,24,accent,(unsigned)u->frame);
   rounded_alpha(x+12,y,w-24,24,mix_rgb(0xff15271au,accent,60),224);
  }else{
   rounded_alpha(x+12,y,w-24,24,0xffd9ffe0u,12);
   rounded_alpha(x+13,y+1,w-26,22,0xff08130cu,140);
  }
  disc_alpha((int)x+28,(int)y+12,9,selected?accent:muted,selected?120:48);
  disc((int)x+28,(int)y+12,3,selected?ink:muted);
  if(row%3==0)rounded_alpha(x+24,y+4,8,2,selected?accent:muted,180);
  else if(row%3==1)rounded_alpha(x+24,y+18,8,2,selected?accent:muted,180);
  else rounded_alpha(x+36,y+8,2,8,selected?accent:muted,180);
  clipped_fit(x+46,y+7,menu_label(row,u->favorites),0.62f,
              selected?ink:muted,w-70,0);
 }
 clipped_fit(x+24,408,mz_str(MZ_STR_CLOSE_GUIDE),0.52f,muted,220,0);
 (void)l;
}
static void settings_ui(const State*u,const Config*c){
 title_text(39,86,mz_str(u->settings_for_game?MZ_STR_GAME_OPTIONS:u->settings_global?MZ_STR_SETTINGS_GENERAL:MZ_STR_SETTINGS_SYSTEM),1.18f,ink);
 char group[96];
 System scope=u->settings_global?SYSTEM_COUNT:u->system;
 snprintf(group,sizeof(group),"%s  /  %s",u->settings_global?"MAIZO":system_title(u->system),settings_category(scope,u->settings_row));
 clipped(39,112,group,0.90f,muted,72);
 panel(32,130,576,286,0xff172228u);
 int n=settings_count(scope);
 /* Work in VISIBLE rows: hiding theme/layout on per-system screens
  * must not make the selected row disappear near the end of a long list. */
 int limited=!u->settings_global;
 int first=limited?2:0;
 int count=n-first-(limited?1:0);
 int focus=u->settings_row-first;
 if(limited&&u->settings_row==n-1)focus--;
 if(focus<0)focus=0;
 int top=focus-7;if(top<0)top=0;
 if(top>count-9)top=count>9?count-9:0;
 int visible=0;
 for(int i=first;i<n;i++){
  if(limited&&i==n-2)continue;
  if(visible<top){visible++;continue;}
  if(visible>=top+9)break;
  int y=139+(visible++-top)*29+(int)scroll_slide(u,top);
  int selected=u->settings_row==i;
  if(selected){
   glow_frame(42,y,556,25,accent,(unsigned)u->frame);
   rounded_alpha(42,y,556,25,mix_rgb(0xff15271au,accent,60),224);
  }else{
   rounded_alpha(42,y,556,25,0xffd9ffe0u,12);
   rounded_alpha(43,y+1,554,23,0xff08130cu,140);
  }
  if(selected){quad(42,y,556,1,accent,accent);quad(42,y+24,556,1,accent,accent);quad(42,y+4,3,17,accent,accent);}
  /* Pixel-fit, not char-count: a longer translation ellipsizes
   * inside its row instead of overflowing into the value (AC-05). */
  clipped_fit(54,y+7,settings_label(scope,i),0.72f,selected?ink:muted,388,0);
  char val[56];settings_value(c,scope,i,val,sizeof(val));
  rounded_alpha(444,y+2,146,21,selected?accent:0xffd9ffe0u,selected?70:18);
  clipped_fit(456,y+7,val,0.66f,selected?ink:muted,128,0);
  if(selected)clipped(432,y+7,"<",0.66f,accent,2);
 }
 hid_note();
}
void ui_boot_message(const char*stage){
 modern_typography=1;
 maizo_video_clear();
 /* Boot is also a frontend screen: keep the branding at the same
  * top-left location while the loading message changes. */
 quad(0,0,640,480,0xff000000u,0xff000000u);
 /* Subtle edge bands keep the classic black boot splash but add depth. */
 quad(0,0,640,480,0xff04100au,0xff0a1f12u);
 disc_alpha(520,80,120,0xff1d7a46u,26);
 disc_alpha(90,410,100,0xff14532du,22);
 for(unsigned i=0;i<22;i++){
  unsigned seed=i*2654435761u;
  maizo_video_rect_alpha((float)((seed>>8)%620u)+10.0f,
                         (float)((seed>>16)%440u)+16.0f,
                         2,2,0xffd9ffe0u,20u+(i%4u)*12u);
 }
 glass(88,176,464,138,0xff53d878u,190);
 disc_alpha(320,150,26,0xff53d878u,60);
 disc(320,150,17,0xff14532du);
 label(314,143,"M",0.72f,0xfff7f8fau);
 title_text(128,214,mz_str(MZ_STR_PREPARING),1.56f,0xfff7f8fau);
 if(stage)clipped(130,258,stage,0.90f,0xffc2d3d9u,52);
 brand_overlay();
 if(stage){
  int count=(int)strlen(stage);if(count>57)count=57;
  float scale=0.82f;
  float px=608.0f-count*8.0f*scale;
  if(px<20.0f)px=20.0f;
  clipped(px,447,stage,scale,0xff9fb1bbu,count);
 }
 maizo_video_present();
}
int ui_init(void){return maizo_video_init();}
/* AC-08: visual channel of the redundant feedback plan. A pill with
 * a kind-specific icon/colour appears for confirm/back/error/
 * download even when sound is off; errors stay until the notice
 * page is dismissed. AC-11: unseen notices keep a badge visible. */
static void feedback_overlay(const State*u,const Config*c){
 static const unsigned role_colors[MZ_NOTICE_COUNT]={
  0xff82afb2u,0xff53d878u,0xffb1b7c6u,0xffe07c7cu,0xff37b9a4u,0xffe2a68au
 };
 int unseen=mz_notice_unseen(&u->notices);
 if(unseen>0&&u->page!=PAGE_INFO){
  disc(612,30,11,0xffe07c7cu);
  char badge[8];snprintf(badge,sizeof(badge),"%d",unseen>9?9:unseen);
  label(608,23,badge,0.62f,0xff10151au);
 }
 if(!u->feedback_active||u->page==PAGE_INFO)return;
 MzFeedback plan=mz_feedback_plan(u->feedback_kind,
                                  c->ui_sounds&&c->ui_sound_volume,
                                  c->reduce_motion>0);
 unsigned age_frames=(unsigned)(u->frame-(int)u->feedback_frame);
 unsigned age_ms=age_frames*1000u/60u;
 if(!plan.sticky&&age_ms>plan.visual_ms)return;
 unsigned color=role_colors[u->feedback_kind%MZ_NOTICE_COUNT];
 unsigned alpha=225;
 if(!plan.sticky&&!c->reduce_motion&&plan.visual_ms>300&&
    age_ms>plan.visual_ms-300)
  alpha=225*(plan.visual_ms-age_ms)/300;
 rounded_alpha(492,44,134,34,color,alpha/3);
 rounded_alpha(493,45,132,32,0xff08130cu,alpha);
 disc(514,61,11,color);
 clipped_fit(508,54,plan.icon,0.62f,0xff10151au,20,0);
 clipped_fit(532,54,u->feedback_text,0.56f,ink,88,0);
}
void ui_draw(const State*u,const Library*l,const Config*c,int hid){
 /* PF-04: count every primitive this frame emits, by page/backend. */
 mz_prim_global_begin((int)u->page,maizo_video_backend_active());
 unsigned prim_frame_start=prim_now_us();
 static const unsigned accents[]={0xff7772dbu,0xff37b9a4u,0xffe07c97u,0xff82afb2u,0xffb1b7c6u,0xffbad0d3u};
 /* One visual language for the whole app: every layout (Grade,
  * Lista, Moderno, Original) and every page share the modern
  * typography, glass panels and dynamic backdrop. Layouts only
  * change how the catalog is arranged, never the identity. */
 modern_typography=1;
 motion_reduced=c->reduce_motion>0;text_scale=c->reduce_motion>=2?1.25f:1.0f;motion_update(u);
 {HidDiagnostics d;input_hid_diagnostics(&d);hint_device=d.last_device;}
 accent=accents[c->theme%6];
 int graphite=c->theme==3,oled=c->theme==4,classic=c->theme==5;
 base=oled?0xff050607u:classic?0xff101a1eu:graphite?0xff0a1114u:0xff06140au;
 surface=oled?0xff101214u:classic?0xff1c2a30u:0xff132218u;
 card=oled?0xff17191cu:classic?0xff24363eu:0xff1a2b1fu;
 muted=classic?0xffc8d8dc:0xffb3c2b5u;
 maizo_video_clear();
 quad(0,0,640,480,base,mix_rgb(base,accent,26));
 /* Theme colors and cover tints drive a lightweight procedural backdrop. */
 static const unsigned ambience[SYSTEM_COUNT]={
  0xff1c323eu,0xff30294fu,0xff263753u,0xff393044u,
  0xff49352eu,0xff213d4au,0xff2b3445u,0xff2d3b46u,0xff26383eu
 };
 unsigned target=mix_rgb(0xff103219u,
                 ambience[(unsigned)u->system%SYSTEM_COUNT],90);
 if(u->page==PAGE_HOME&&c->layout==2){
  const Game*g=game_at(u,l,0,u->selected);
  if(g){unsigned tint=cover_tint(g);if(tint)target=mix_rgb(target,tint,64);}
 }
 if(u->page==PAGE_LIBRARY||u->page==PAGE_DETAIL){
  const Game*g=u->page==PAGE_DETAIL?(u->detail>=0&&u->detail<l->count?&l->games[u->detail]:NULL):game_at(u,l,0,u->selected);
  if(g){unsigned tint=cover_tint(g);if(tint)target=tint;}
 }
 if(oled)target=0xff17191eu;
 static unsigned previous=0;
 if(!previous)previous=target;
 if(previous!=target){
  unsigned a=previous,b=target,channels=0;
  for(int i=0;i<3;i++){
   unsigned shift=i*8,va=(a>>shift)&255,vb=(b>>shift)&255;
   int d=(int)vb-(int)va;int step=d>0?(d+7)/8:(d-7)/8;
   int v=(int)va+step;if((d>0&&v>(int)vb)||(d<0&&v<(int)vb))v=vb;
   channels|=((unsigned)v&255u)<<shift;
  }
  previous=0xff000000u|channels;
 }
 quad(0,104,640,304,base,previous);
 quad(0,408,640,72,previous,base);
 ambient_background(u,c,target);
 /* Paint the page first, including any overlays. */
 switch(u->page){
 case PAGE_HOME:catalog(u,l,c,1);break;
 case PAGE_LIBRARY:catalog(u,l,c,0);break;
 case PAGE_DETAIL:detail(u,l,c);break;
 case PAGE_SEARCH:search_ui(u,l);break;
 case PAGE_SETTINGS:settings_ui(u,u->settings_for_game?&u->game_config:c);break;
 case PAGE_MENU:
  /* Page underneath stays visible behind the Guide glass. */
  if(u->menu_return_page==PAGE_LIBRARY)catalog(u,l,c,0);
  else if(u->menu_return_page==PAGE_DETAIL)detail(u,l,c);
  else if(u->menu_return_page==PAGE_SEARCH)search_ui(u,l);
  else catalog(u,l,c,1);
  guide_overlay(u,l,c);
  break;
 case PAGE_HID:hid_page(u);break;
 case PAGE_REMAP:remap_page(u,l);break;
 case PAGE_HID_WIZARD:wizard_page(u);break;
  case PAGE_COVER_PICK:cover_pick_ui(u,l,c);break;
  case PAGE_COVERS:downloads_ui();break;
 case PAGE_CALIBRATION:calibration_ui(u,c);break;
 case PAGE_WELCOME:welcome(u,c);break;
 case PAGE_INFO:{
  glass(34,92,572,262,accent,196);
  disc_alpha(84,140,30,accent,44);
  disc(84,140,19,mix_rgb(0xff0c1a11u,accent,90));
  label(79,132,"!",0.80f,ink);
  char notice_title[40];
  snprintf(notice_title,sizeof(notice_title),"%s MAIZO",mz_str(MZ_STR_NOTICE));
  title_text(118,120,notice_title,1.10f,ink);
  { /* Word-wrap codepoint-safe: accented notices never split a
     * UTF-8 sequence or lose their tail (AC-04/AC-11). */
   const char *cursor=u->info;
   char line[160];
   for(int row=0;row<4&&mz_text_wrap(&cursor,line,sizeof(line),64);row++)
    clipped_fit(50,164+row*21,line,0.66f,muted,540,0);
  }
  if(u->notices.count>0){
   clipped_fit(50,256,mz_str(MZ_STR_RECENT_NOTICES),0.62f,accent,300,0);
   for(int i=0;i<3;i++){
    const MzNotice *n=mz_notice_get(&u->notices,i);
    if(!n)break;
    MzFeedback plan=mz_feedback_plan(n->kind,1,0);
    char entry[160];
    snprintf(entry,sizeof(entry),"%s  %s",plan.icon,n->text);
    clipped_fit(50,278+i*20,entry,0.58f,muted,540,0);
   }
  }
  rounded_alpha(50,316,300,30,accent,44);
  rounded_alpha(51,317,298,28,0xff08130cu,150);
  clipped_fit(66,324,mz_str(MZ_STR_PRESS_AB_BACK),0.62f,accent,270,0);
  break;}
 }
 page_transition(u);
 footer(u,c);
 if(c->layout==2){
  xbox_topbar(u,l,c);
 }else if(modern_typography||u->in_system){
  if(topbar_phase<8)topbar_phase++;
  topbar(u,l,hid);
 }
 else topbar_phase=0;
 /* No extra brand overlay: the topbar already carries the single
  * MAIZO mark (the old overlay duplicated it on the left). */
 /* Draw time only: present() waits for vsync and would mask cost. */
 mz_prim_global_end(prim_now_us()-prim_frame_start);
 feedback_overlay(u,c);
 maizo_video_present();
}
static s16 ui_sfx_samples[5][1024*2] __attribute__((aligned(32)));
static const unsigned ui_sfx_frequency[5]={660,990,440,220,880};
static int ui_sfx_ready;
static int ui_sfx_failed;
static u32 ui_sfx_last_navigation;
static void ui_sfx_init(void){
 for(unsigned event=0;event<5;event++){
  for(unsigned frame=0;frame<1024;frame++){
   float attack=frame<64?(float)frame/64.0f:1.0f;
   float release=frame>768?(float)(1024-frame)/256.0f:1.0f;
   float envelope=attack<release?attack:release;
   /* Error buzzes downward (220 -> 165 Hz) so it never reads as a
    * navigation tick; the other events keep a single pitch. */
   float freq=(float)ui_sfx_frequency[event];
   if(event==UI_SFX_ERROR&&frame>=512)freq=165.0f;
   /* Download done rises (880 -> 1320 Hz): never reads as error. */
   if(event==UI_SFX_DOWNLOAD&&frame>=512)freq=1320.0f;
   float phase=6.28318530718f*freq*(float)frame/48000.0f;
   s16 sample=(s16)(sinf(phase)*envelope*7800.0f);
   ui_sfx_samples[event][frame*2]=sample;
   ui_sfx_samples[event][frame*2+1]=sample;
  }
 }
 ASND_Init();
 ASND_Pause(0);
 ui_sfx_ready=1;
}
void ui_sfx_event(const Config*c,UiSfxEvent event){
 if(!c||!c->ui_sounds||!c->ui_sound_volume||ui_sfx_failed||
    event<UI_SFX_NAVIGATE||event>UI_SFX_DOWNLOAD)return;
 if(!ui_sfx_ready)ui_sfx_init();
 u32 now=ASND_GetTime();
 if(event==UI_SFX_NAVIGATE){
  if(ui_sfx_last_navigation&&(u32)(now-ui_sfx_last_navigation)<55u)return;
  ui_sfx_last_navigation=now;
 }
 s32 result=ASND_SetVoice(1,VOICE_STEREO_16BIT_BE,48000,0,
                          ui_sfx_samples[event],sizeof(ui_sfx_samples[event]),
                          (s32)(c->ui_sound_volume*64u/100u),
                          (s32)(c->ui_sound_volume*64u/100u),NULL);
 if(result!=SND_OK){
  ui_sfx_failed=1;
  fprintf(stderr,"MAIZO: ASND_SetVoice falhou (%ld)\n",(long)result);
 }
}
void ui_shutdown(void){
 maizo_video_fade_out(8);
 if(ui_sfx_ready){ASND_StopVoice(1);ASND_End();ui_sfx_ready=0;}
}
