/*
 * MAIZO Wii - per-DOL USB HID shim (GPL-2.0-or-later).
 * Adapter for standalone libogc applications, NOT a persistent IOS service.
 * Standard gamepads may use parsed HID report descriptors; Nintendont-style
 * controller.ini maps provide fallback for unusual layouts. Not every USB
 * receiver implements class HID or provides a conventional report descriptor.
 *
 * API is intentionally static: this file is included exactly once into the
 * module's input translation unit. No Makefile change or symbol collision.
 * Kernel HID settings/polling can differ from IOS libogc; Wii testing needed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gccore.h>
#include <ogc/usb.h>
#include "maizo_report.h"
#include "maizo_multi.h"
#include "maizo_remap.h"
#include <malloc.h>
#ifndef USB_CLASS_HID
#define USB_CLASS_HID 3
#endif
#ifndef USB_CLASS_VENDOR_SPEC
#define USB_CLASS_VENDOR_SPEC 0xff
#endif

typedef struct { int offset; unsigned mask; } MaizoBit;
typedef struct {
 int valid, nin, dpad_mode, multiin, multivalue, stickx, sticky, cstickx, csticky;
 MaizoBit buttons[9]; /* frontend slots: A B X Y L R Start Select Z */
 MaizoBit power;      /* Nintendont Power -> frontend HOME */
 MaizoBit dirs[8];    /* U R D L UR DR DL UL */
 int dpad_mask;
 int axis_deadzone[4];
} MaizoProfile;

static MaizoProfile mh_profile;
static MzrMap mh_auto;
static int mh_auto_active=0;
static volatile unsigned mh_report_count=0,mh_read_errors=0;
static volatile unsigned mh_last_report_id=0;
static s32 mh_fd=-1;
static u32 mh_device_id=0;
static u8 mh_ep=0x81, mh_len=8;
static unsigned mh_decode_size=0;
static u16 mh_vid=0,mh_pid=0,mh_seen_vid=0,mh_seen_pid=0;
static int mh_profile_source=0;
static unsigned char mh_report[128] ATTRIBUTE_ALIGN(32);
static volatile u32 mh_report_buttons[4]={0};
static volatile s8 mh_ax[4]={0},mh_ay[4]={0},mh_rx[4]={0},mh_ry[4]={0};
static volatile u8 mh_power[4]={0};
static volatile int mh_live[4]={0};
static volatile int mh_dead=0,mh_running=0;
static u32 mh_buttons[4]={0},mh_previous[4]={0},mh_frame=0;
static int maizo_hid_power_held(int port){return port>=0&&port<4&&mh_power[port];}
static int mh_enabled=1;
/* IN-14 raw capture: last interrupt report verbatim, for the assisted
 * profile wizard. mh_raw_only marks a device opened ONLY to capture
 * (unknown HID-class pad with no profile/descriptor): its reports are
 * never decoded into buttons, so it cannot drive menus by accident. */
static volatile unsigned char mh_raw_report[64];
static volatile unsigned mh_raw_len=0,mh_raw_seq=0;
static volatile unsigned mh_raw_vid=0,mh_raw_pid=0;
static int mh_raw_capture=0,mh_raw_only=0;
/* IN-08 inside adapted modules: remap from the maizo-launch.txt record,
 * applied to the HID PAD mask only. The frontend never loads it (it
 * remaps the abstract mask itself); native Wiimote/Classic/GameCube
 * handling in each module is not touched. Identity until loaded. */
static MzRemap mh_launch_remap;
static int mh_launch_remap_tried=0;
static unsigned mh_launch_remap_next_try=0;
static void mh_load_launch_remap(void){
 if(mh_launch_remap_tried)return;
 if(mh_frame<mh_launch_remap_next_try)return;
 mz_remap_identity(&mh_launch_remap);
#ifdef MAIZO_FRONTEND_KEYBOARD
 mh_launch_remap_tried=1; /* frontend remaps itself, never from record */
#else
 static const char *const roots[2]={"usb","sd"};
 for(int r=0;r<2;r++){
  char path[96];
  snprintf(path,sizeof(path),"%s:/maizo/maizo-launch.txt",roots[r]);
  FILE *f=fopen(path,"rb");if(!f)continue;
  char line[256];
  int known=fgets(line,sizeof(line),f)&&
            !strncmp(line,"MAIZO-LAUNCH/3",14);
  while(known&&fgets(line,sizeof(line),f)){
   if(!strncmp(line,"input_remap=",12)){
    MzRemap parsed;
    if(mz_remap_parse(line+12,&parsed))mh_launch_remap=parsed;
   }
  }
  fclose(f);
  if(known){mh_launch_remap_tried=1;return;}
 }
 mh_launch_remap_next_try=mh_frame+120; /* FAT may not be mounted yet */
#endif
}
extern char loadedFile[1024];

/* WiiMC media preference from the Maizo launch record.
 * The record is the only contract: require the exact header and
 * system=7, and when WiiMC received a file in argv require that exact
 * file. The argv device may be any mounted partition (usb1:/..usb9:/,
 * sd1:/..sd9:/): the missing-media preflight rewrites usb1:/ to the
 * partition that actually holds the file, so matching only usb1:/
 * silently ignored media_hid=0 for media on a later partition.
 * In browser mode loadedFile is empty but the frontend still wrote a
 * system=7 record for the selected title (and deletes the stale record
 * on the other device), so the preference must apply there too --
 * otherwise choosing "sem HID" was ignored whenever a forced TV
 * standard made the adapted DOL serve the browser. */
static int mh_launch_file_matches(const char *record_file){
 if(!loadedFile[0])return 1; /* browser mode: system=7 record is ours */
 const char *prefix=NULL,*rest=NULL;
 char requested[1024];
 if(!strncmp(loadedFile,"usb",3)&&loadedFile[3]>='1'&&loadedFile[3]<='9'&&
    !strncmp(loadedFile+4,":/",2)){
  prefix="usb";rest=loadedFile+6;
 }else if(!strncmp(loadedFile,"sd",2)&&loadedFile[2]>='1'&&loadedFile[2]<='9'&&
    !strncmp(loadedFile+3,":/",2)){
  prefix="sd";rest=loadedFile+5;
 }else return 0;
 if(snprintf(requested,sizeof(requested),"%s:/%s",prefix,rest)>=(int)sizeof(requested))
  return 0;
 return !strcmp(record_file,requested);
}
static void maizo_hid_configure_from_launch(void){
 mh_load_launch_remap();
 static const char *const roots[2]={"usb","sd"};
 for(int r=0;r<2;r++){
  char path[96];
  snprintf(path,sizeof(path),"%s:/maizo/maizo-launch.txt",roots[r]);
  FILE *f=fopen(path,"rb");if(!f)continue;
  char line[1152];
  if(!fgets(line,sizeof(line),f)||strncmp(line,"MAIZO-LAUNCH/3",14)||
     (line[14]!='\n'&&line[14]!='\r'&&line[14]!=0)){fclose(f);continue;}
  int system_ok=0,file_ok=0,mode_found=0,enabled=1,duplicate=0;
  while(fgets(line,sizeof(line),f)){
   if(!strncmp(line,"system=",7)){
    if(system_ok)duplicate=1;
    system_ok=atoi(line+7)==7;
   }else if(!strncmp(line,"file=",5)){
    line[strcspn(line,"\r\n")]=0;
    file_ok=mh_launch_file_matches(line+5);
   }else if(!strncmp(line,"media_hid=",10)){
    if(mode_found)duplicate=1;
    char *end=NULL;
    unsigned long value=strtoul(line+10,&end,10);
    if(end!=line+10&&(*end=='\n'||*end=='\r'||*end==0)&&value<=1){
     enabled=(int)value;mode_found=1;
    }
   }
  }
  fclose(f);
  if(system_ok&&file_ok&&mode_found&&!duplicate){
   mh_enabled=enabled;
   return;
  }
 }
}

static int mh_load_profile(u16 vid,u16 pid) {
 char path[132]; FILE *f=NULL; int nin=0,universal=0;
 memset(&mh_profile,0,sizeof(mh_profile));
 for(int i=0;i<9;i++)mh_profile.buttons[i].offset=-1;
 mh_profile.power.offset=-1;
 for(int i=0;i<8;i++)mh_profile.dirs[i].offset=-1;
 mh_profile.dpad_mask=0x0F;
 memset(mh_profile.axis_deadzone,0,sizeof(mh_profile.axis_deadzone));
 mh_profile.stickx=mh_profile.sticky=mh_profile.cstickx=mh_profile.csticky=-1;
 /* Fixed wired XInput profile takes priority over a universal .ini for another pad. */
 if(vid==0x045E && pid==0x028E){
  mh_profile.valid=1;mh_profile.nin=1;mh_profile.multiin=0;
  mh_profile.multivalue=0;return 1;
 }
 /* Match Nintendont's lookup order: VID/PID-specific controller file,
  * then the universal /controller.ini (including Windows' .ini.ini).
  * USB first, SD second; Maizo-native profiles remain a last fallback. */
 for(int r=0;r<2&&!f;r++) {
  const char *dev=r?"sd":"usb";
  snprintf(path,sizeof(path),"%s:/controllers/%04X_%04X.ini",dev,vid,pid);
  f=fopen(path,"rb");if(f){nin=1;break;}
  snprintf(path,sizeof(path),"%s:/controller.ini",dev);
  f=fopen(path,"rb");if(f){nin=1;universal=1;break;}
  snprintf(path,sizeof(path),"%s:/controller.ini.ini",dev);
  f=fopen(path,"rb");if(f){nin=1;universal=1;break;}
  snprintf(path,sizeof(path),"%s:/maizo/controllers/%04X_%04X.ini",dev,vid,pid);
  f=fopen(path,"rb");if(f){nin=0;break;}
 }
  if(!f && vid==0x0079 && pid==0x0006) {
  /* Built-in layout equals the common Nintendont controller config.
   * DPAD = one 3-bit hat in the low nibble of report[5]. */
  mh_profile.valid=1;mh_profile.nin=1;mh_profile.dpad_mode=1;
  const int offs[]={5,5,5,5,6,6,6,6,6};
  const unsigned masks[]={0x40,0x80,0x20,0x10,1,2,0x20,0x10,0x08};
  for(int i=0;i<9;i++){mh_profile.buttons[i].offset=offs[i];mh_profile.buttons[i].mask=masks[i];}
  mh_profile.power.offset=6;mh_profile.power.mask=0x10;
  const unsigned hat[]={0,2,4,6,1,3,5,7};
  for(int i=0;i<8;i++){mh_profile.dirs[i].offset=5;mh_profile.dirs[i].mask=hat[i];}
  mh_profile.stickx=0;mh_profile.sticky=1;mh_profile.cstickx=3;mh_profile.csticky=4;
  return 1;
 }
 if(!f)return 0;
 mh_profile.nin=nin;mh_profile.dpad_mode=0; /* Nintendont DPAD default: individual button flags */
 char line[148];int got=0,badid=0,gotvid=0,gotpid=0;
 const char*button_keys[]={"A","B","X","Y","ZL","Z","L","R","S"};
 const char*dir_keys[]={"Up","Right","Down","Left","RightUp","DownRight","DownLeft","UpLeft"};
 while(fgets(line,sizeof(line),f)){
  char *p=line;while(*p==' '||*p=='\t')p++;
  if(!*p||*p=='#'||*p=='[')continue;
  char *eq=strchr(p,'=');if(!eq)continue;*eq++=0;
  p[strcspn(p," \r\n\t")]=0;eq[strcspn(eq," \r\n\t")]=0;
  if(!strcmp(p,"VID")){gotvid=1;badid|=(strtoul(eq,NULL,16)!=vid);continue;}
  if(!strcmp(p,"PID")){gotpid=1;badid|=(strtoul(eq,NULL,16)!=pid);continue;}
  if(!strcmp(p,"MultiIn")){
   int mode=(int)strtoul(eq,NULL,nin?16:0);
   if(mode>=0&&mode<=4)mh_profile.multiin=mode;
   continue;
  }
  if(!strcmp(p,"MultiInValue")){
   int value=(int)strtoul(eq,NULL,nin?16:0);
   if(value>=0&&value<=128)mh_profile.multivalue=value;
   continue;
  }
  if(!strcmp(p,"DPAD")){mh_profile.dpad_mode=atoi(eq);continue;}
  if(nin&&!strcmp(p,"Power")){char *comma=strchr(eq,',');if(comma){*comma++=0;int off=(int)strtoul(eq,NULL,16);unsigned long mask=strtoul(comma,NULL,16);if(off>=0&&off<64&&mask<=255){mh_profile.power.offset=off;mh_profile.power.mask=(unsigned)mask;got++;}}continue;}
  if(!nin){
   /* MAIZO profile syntax: a_offset=5, a_mask=0x40, ... */
   const char *keys[]={"a","b","x_button","y_button","l","r","start","select","z",
                       "up","right","down","left","right_up","down_right","down_left","up_left"};
   if(!strcmp(p,"x_offset")){mh_profile.stickx=atoi(eq);continue;}
   if(!strcmp(p,"y_offset")){mh_profile.sticky=atoi(eq);continue;}
   if(!strcmp(p,"rx_offset")){mh_profile.cstickx=atoi(eq);continue;}
   if(!strcmp(p,"ry_offset")){mh_profile.csticky=atoi(eq);continue;}
   if(!strcmp(p,"hat_offset")){
    int off=atoi(eq);if(off>=0&&off<64){
     for(int z=0;z<8;z++)mh_profile.dirs[z].offset=off;
     const unsigned hat[]={0,2,4,6,1,3,5,7};
     for(int z=0;z<8;z++)mh_profile.dirs[z].mask=hat[z];
     mh_profile.dpad_mode=1;got+=8;
    }
    continue;
   }
   for(int z=0;z<17;z++){
    char key[50];MaizoBit *bit=z<9?&mh_profile.buttons[z]:&mh_profile.dirs[z-9];
    snprintf(key,sizeof(key),"%s_offset",keys[z]);
    if(!strcmp(p,key)){bit->offset=atoi(eq);got++;break;}
    snprintf(key,sizeof(key),"%s_mask",keys[z]);
    if(!strcmp(p,key)){bit->mask=strtoul(eq,NULL,0);got++;break;}
   }
   continue;
  }
  int *axis=NULL;
  if(!strcmp(p,"StickX"))axis=&mh_profile.stickx;
  else if(!strcmp(p,"StickY"))axis=&mh_profile.sticky;
  else if(!strcmp(p,"CStickX"))axis=&mh_profile.cstickx;
  else if(!strcmp(p,"CStickY"))axis=&mh_profile.csticky;
  if(axis){
   int index=axis==&mh_profile.stickx?0:axis==&mh_profile.sticky?1:
             axis==&mh_profile.cstickx?2:3;
   char *comma=strchr(eq,',');
   if(comma){*comma++=0;char *comma2=strchr(comma,',');
    if(comma2){*comma2++=0;mh_profile.axis_deadzone[index]=(int)strtoul(comma,NULL,16);}
   }
   *axis=(int)strtoul(eq,NULL,16);continue;
  }
  MaizoBit *b=NULL;
  for(int i=0;i<9;i++)if(!strcmp(p,button_keys[i])){
   static const int slot[]={0,1,2,3,-1,8,4,5,6};
   if(slot[i]>=0)b=&mh_profile.buttons[slot[i]];
   break;
  }
  for(int i=0;i<8;i++)if(!strcmp(p,dir_keys[i])){b=&mh_profile.dirs[i];break;}
  if(!b)continue;
  char *comma=strchr(eq,',');if(!comma)continue;*comma++=0;
  int off=atoi(eq);unsigned long mask=strtoul(comma,NULL,16);
  if(off>=0&&off<64&&mask<=255){b->offset=off;b->mask=(unsigned)mask;got++;}
 }
 fclose(f);
 if(nin&&(!universal&&((gotvid&&gotpid)==0)||badid))return 0;
 if(mh_profile.dpad_mode==1){
  int same=mh_profile.dirs[0].offset>=0;unsigned used=0;
  for(int i=0;i<8;i++){
   if(mh_profile.dirs[i].offset<0||mh_profile.dirs[i].offset!=mh_profile.dirs[0].offset)same=0;
   used|=mh_profile.dirs[i].mask;
  }
  mh_profile.dpad_mask=same?used:0xFFFF;
  if(same&&(mh_profile.dpad_mask&0xF0)==0)mh_profile.dpad_mask=0x0F;
  if(same&&(mh_profile.dpad_mask&0x0F)==0)mh_profile.dpad_mask=0xF0;
 }
 if(got<4)return 0;
 mh_profile.valid=1;return 1;
}
static int mh_byte(int pos){return pos>=0&&pos<(int)mh_decode_size;}
static int mh_active(MaizoBit b,const unsigned char*d){
 return mh_byte(b.offset)&&((d[b.offset]&b.mask)==b.mask)&&b.mask!=0;
}
static s8 mh_x360_axis(unsigned char high) {
 int v=(s8)high;
 int scaled=(v*96)/127;
 if(scaled<-96)scaled=-96;if(scaled>96)scaled=96;
 return (s8)scaled;
}
static s8 mh_axis(const unsigned char*d,int i,int deadzone) {
 if(!mh_byte(i))return 0;
 if(deadzone<0)deadzone=0;if(deadzone>96)deadzone=96;
 int delta=(int)d[i]-128,magnitude=delta<0?-delta:delta;
 if(magnitude<=deadzone)return 0;
 int v=(magnitude-deadzone)*96/(128-deadzone);
 if(v>96)v=96;
 return (s8)(delta<0?-v:v);
}
static void mh_decode(const unsigned char*d,int chan,int size){
 mh_decode_size=size; /* logical slice length, never the advertised endpoint size */
 if(mh_vid==0x045E && mh_pid==0x028E){
  /* XInput report: 00 14, buttons at 2..3, LT/RT at 4..5,
   * signed 16-bit little-endian axes at 6..13. */
  if(size<20||d[0]!=0x00||d[1]!=0x14){
   mh_report_buttons[chan]=0;mh_power[chan]=0;
   mh_ax[chan]=mh_ay[chan]=mh_rx[chan]=mh_ry[chan]=0;
   return; /* ignore short startup/status reports */
  }
  u32 mask=0;
  if(d[2]&0x01)mask|=PAD_BUTTON_UP;
  if(d[2]&0x02)mask|=PAD_BUTTON_DOWN;
  if(d[2]&0x04)mask|=PAD_BUTTON_LEFT;
  if(d[2]&0x08)mask|=PAD_BUTTON_RIGHT;
  if(d[2]&0x10)mask|=PAD_BUTTON_START;
  if(d[2]&0x20)mask|=PAD_BUTTON_B; /* Back -> frontend back */
  if(d[2]&0x40)mask|=PAD_TRIGGER_Z; /* L3 -> refresh */
  if(d[2]&0x80)mask|=PAD_TRIGGER_Z; /* R3 -> refresh */
  if(d[3]&0x01)mask|=PAD_TRIGGER_L; /* LB */
  if(d[3]&0x02)mask|=PAD_TRIGGER_R; /* RB */
  if(d[3]&0x10)mask|=PAD_BUTTON_A;
  if(d[3]&0x20)mask|=PAD_BUTTON_B;
  if(d[3]&0x40)mask|=PAD_BUTTON_X;
  if(d[3]&0x80)mask|=PAD_BUTTON_Y;
  if(d[4]>=30)mask|=PAD_TRIGGER_L; /* LT -> frontend L */
  if(d[5]>=30)mask|=PAD_TRIGGER_R; /* RT -> frontend R */
  mh_power[chan]=0; /* Guide was not individually validated in the capture. */
  mh_ax[chan]=mh_x360_axis(d[7]);
  mh_ay[chan]=-mh_x360_axis(d[9]);
  mh_rx[chan]=mh_x360_axis(d[11]);
  mh_ry[chan]=-mh_x360_axis(d[13]);
  mh_report_buttons[chan]=mz_remap_apply_pad(&mh_launch_remap,mask);
  return;
 }
 if(mh_auto_active){
  MzrState st;
  if(!mzr_decode(&mh_auto,d,(size_t)size,&st)){
   mh_report_buttons[chan]=0;mh_ax[chan]=mh_ay[chan]=0;
   mh_rx[chan]=mh_ry[chan]=0;mh_power[chan]=0;mh_read_errors++;return;
  }
  /* Generic order: 1=A 2=B 3=X 4=Y 5=L 6=R 7=Select 8=Start 9=L3 10=R3 */
  const u16 buttons[]={PAD_BUTTON_A,PAD_BUTTON_B,PAD_BUTTON_X,
   PAD_BUTTON_Y,PAD_TRIGGER_L,PAD_TRIGGER_R,PAD_TRIGGER_Z,
   PAD_BUTTON_START,PAD_TRIGGER_L,PAD_TRIGGER_R};
  u32 mask=0;
  for(unsigned i=0;i<10;i++)
   if(st.buttons&(1u<<i))mask|=buttons[i];
  if(st.up||st.y < -60)mask|=PAD_BUTTON_UP;
  if(st.down||st.y > 60)mask|=PAD_BUTTON_DOWN;
  if(st.left||st.x < -60)mask|=PAD_BUTTON_LEFT;
  if(st.right||st.x > 60)mask|=PAD_BUTTON_RIGHT;
  mh_ax[chan]=st.x;mh_ay[chan]=-st.y;
  mh_rx[chan]=st.rx;mh_ry[chan]=-st.ry;
  mh_report_buttons[chan]=mz_remap_apply_pad(&mh_launch_remap,mask);
  return;
 }

 const u16 bits[]={PAD_BUTTON_A,PAD_BUTTON_B,PAD_BUTTON_X,PAD_BUTTON_Y,
                   PAD_TRIGGER_L,PAD_TRIGGER_R,PAD_BUTTON_START,0,PAD_TRIGGER_Z};
 u32 mask=0;
 mh_power[chan]=(u8)mh_active(mh_profile.power,d);
 for(int i=0;i<9;i++)if(mh_active(mh_profile.buttons[i],d))mask|=bits[i];
 if(mh_profile.dpad_mode==1){
  /* Nintendont DPAD=1 uses exact hat value for eight directions, 7=neutral
   * on some devices. Require the offset and compare the complete low nibble. */
  for(int i=0;i<8;i++){
   MaizoBit b=mh_profile.dirs[i];
   if(mh_byte(b.offset)&&((d[b.offset]&mh_profile.dpad_mask)==(b.mask&mh_profile.dpad_mask))){
    if(i==0||i==4||i==7)mask|=PAD_BUTTON_UP;
    if(i==1||i==4||i==5)mask|=PAD_BUTTON_RIGHT;
    if(i==2||i==5||i==6)mask|=PAD_BUTTON_DOWN;
    if(i==3||i==6||i==7)mask|=PAD_BUTTON_LEFT;
   }
  }
 }else{
  const u16 dir[]={PAD_BUTTON_UP,PAD_BUTTON_RIGHT,PAD_BUTTON_DOWN,PAD_BUTTON_LEFT};
  for(int i=0;i<4;i++)if(mh_active(mh_profile.dirs[i],d))mask|=dir[i];
 }
 mh_ax[chan]=mh_axis(d,mh_profile.stickx,mh_profile.axis_deadzone[0]);
 mh_ay[chan]=-mh_axis(d,mh_profile.sticky,mh_profile.axis_deadzone[1]);
 mh_rx[chan]=mh_axis(d,mh_profile.cstickx,mh_profile.axis_deadzone[2]);
 mh_ry[chan]=-mh_axis(d,mh_profile.csticky,mh_profile.axis_deadzone[3]);
 if(mh_ax[chan]>60)mask|=PAD_BUTTON_RIGHT;
 if(mh_ax[chan]< -60)mask|=PAD_BUTTON_LEFT;
 if(mh_ay[chan]>60)mask|=PAD_BUTTON_UP;
 if(mh_ay[chan]< -60)mask|=PAD_BUTTON_DOWN;
 mh_report_buttons[chan]=mz_remap_apply_pad(&mh_launch_remap,mask);
}
static s32 mh_report_cb(s32 result,void *unused){
 (void)unused;
 if(!mh_running||mh_fd<0)return 0;
 if(result>=0){
  mh_report_count++;
  {unsigned received=result>0?(unsigned)result:(unsigned)mh_len;
   if(received>mh_len)received=mh_len;
   unsigned copy=received>sizeof(mh_raw_report)?
                 (unsigned)sizeof(mh_raw_report):received;
   for(unsigned i=0;i<copy;i++)mh_raw_report[i]=mh_report[i];
   mh_raw_len=copy;mh_raw_vid=mh_vid;mh_raw_pid=mh_pid;mh_raw_seq++;
   if(mh_raw_only){
    mh_live[0]=1;mh_report_buttons[0]=0;mh_power[0]=0;
    mh_ax[0]=mh_ay[0]=mh_rx[0]=mh_ry[0]=0;
    memset(mh_report,0,sizeof(mh_report));
    if(USB_ReadIntrMsgAsync(mh_fd,mh_ep,mh_len,mh_report,mh_report_cb,NULL)<0){
     mh_read_errors++;mh_dead=1;
    }
    return 0;
   }
  }
  if(mh_auto_active)mh_last_report_id=mh_auto.has_id?mh_report[0]:0;
  /* MultiIn modes are defined by Nintendont's actual packet convention,
   * not just the VID/PID of the adapter. Mode 3 carries multiple logical
   * controllers in the SAME report. Use actual transfer length to avoid
   * decoding stale bytes after a short interrupt transfer. */
  MaizoReportRouting routes;
  unsigned received=result>0?(unsigned)result:(unsigned)mh_len;
  if(received>mh_len)received=mh_len;
  if(mh_vid==0x045E && mh_pid==0x028E){
   /* XInput is one logical pad; do not apply generic HID MultiIn slicing. */
   mh_live[0]=1;mh_decode(mh_report,0,(int)received);
  }else if(!maizo_route_reports(mh_profile.multiin,mh_profile.multivalue,
                               mh_report,received,&routes)){
   for(int i=0;i<4;i++){mh_report_buttons[i]=0;mh_power[i]=0;}
   mh_read_errors++;
  }else{
   for(unsigned i=0;i<routes.count;i++){
    MaizoReportSlice p=routes.slice[i];
    if(p.port>=4||p.length==0||
       (unsigned)p.offset+p.length>received)continue;
    mh_live[p.port]=1;mh_decode(mh_report+p.offset,(int)p.port,(int)p.length);
   }
  }
  memset(mh_report,0,sizeof(mh_report));
  if(USB_ReadIntrMsgAsync(mh_fd,mh_ep,mh_len,mh_report,mh_report_cb,NULL)<0){
   mh_read_errors++;mh_dead=1;
  }
 }else{
  for(int i=0;i<4;i++){mh_live[i]=0;mh_report_buttons[i]=0;mh_power[i]=0;}
  mh_dead=1;mh_read_errors++;
 }
 return 0;
}
static void mh_attach(void){
 /* First use IOS HID host; only if nothing matched, inspect vendor
  * interfaces carrying an explicitly provided Nintendont controller.ini.
  * Unknown mass storage/vendor peripherals are never opened in pass 2. */
 for(int pass=0;pass<2;pass++){
  usb_device_entry list[32] ATTRIBUTE_ALIGN(32);u8 count=0;
  u8 filter=pass?0:USB_CLASS_HID;
  if(USB_GetDeviceList(list,32,filter,&count)<0)continue;
 for(int i=0;i<count&&i<32;i++){
  int known=mh_load_profile(list[i].vid,list[i].pid);
  if(pass&&!known)continue;
  mh_seen_vid=list[i].vid;mh_seen_pid=list[i].pid;
  mh_auto_active=0;
  memset(&mh_auto,0,sizeof(mh_auto));
  s32 fd=-1;
  if(USB_OpenDevice(list[i].device_id,list[i].vid,list[i].pid,&fd)<0||fd<0)continue;
  usb_devdesc desc;int ok=0;memset(&desc,0,sizeof(desc));
  if(USB_GetDescriptors(fd,&desc)>=0){
   for(int c=0;c<desc.bNumConfigurations&&!ok;c++){
    usb_configurationdesc*cfg=&desc.configurations[c];
    for(int j=0;j<cfg->bNumInterfaces&&!ok;j++){
     usb_interfacedesc*it=&cfg->interfaces[j];
     int x360=(list[i].vid==0x045E && list[i].pid==0x028E);
     if(x360){
      /* Match the captured wired XInput interface, not any vendor interface
       * on a composite device with the same VID/PID. */
      if(it->bInterfaceClass!=USB_CLASS_VENDOR_SPEC ||
         it->bInterfaceSubClass!=0x5D || it->bInterfaceProtocol!=0x01)
       continue;
     }else if(it->bInterfaceClass!=USB_CLASS_HID &&
              !(known && it->bInterfaceClass==USB_CLASS_VENDOR_SPEC))
      continue;
     /* Do not mistake a keyboard/mouse for a controller. For devices
      * without a controller.ini, require an actual gamepad HID descriptor.
      * Exception (IN-14): while the profile wizard is armed, an unknown
      * HID-class interface (never boot keyboard/mouse, never vendor
      * class) may be opened raw-only so its reports can be captured. */
     if(!known&&mh_raw_capture){
      if(it->bInterfaceClass!=USB_CLASS_HID)continue;
      if(it->bInterfaceSubClass==1&&
         (it->bInterfaceProtocol==1||it->bInterfaceProtocol==2))continue;
      /* Composite device: a real gamepad descriptor still wins over
       * raw-only capture of an earlier non-gamepad HID interface. */
      u8 descriptor[512] ATTRIBUTE_ALIGN(32);
      usb_hiddesc hid;
      memset(&hid,0,sizeof(hid));
      if(USB_GetHIDDescriptor(fd,it->bInterfaceNumber,&hid,sizeof(hid))>=0){
       int size=hid.descr[0].wDescriptorLength;
       if(hid.descr[0].bDescriptorType==USB_DT_REPORT&&
          size>0&&size<=(int)sizeof(descriptor)&&
          USB_GetGenericDescriptor(fd,USB_DT_REPORT,0,it->bInterfaceNumber,
                                   descriptor,(u32)size)>=0&&
          mzr_parse(descriptor,(size_t)size,&mh_auto))
        mh_auto_active=1;
      }
     }else if(!known){
      u8 descriptor[512] ATTRIBUTE_ALIGN(32);
      usb_hiddesc hid;
      memset(&hid,0,sizeof(hid));
      if(USB_GetHIDDescriptor(fd,it->bInterfaceNumber,&hid,sizeof(hid))<0)
       continue;
      int size=hid.descr[0].wDescriptorLength;
      if(hid.descr[0].bDescriptorType!=USB_DT_REPORT ||
         size<=0||size>(int)sizeof(descriptor))continue;
      /* Both current libogc and libogc2 expose the generic descriptor
       * accessor; the newer report-specific helpers are not in libogc2. */
      if(USB_GetGenericDescriptor(fd,USB_DT_REPORT,0,it->bInterfaceNumber,
                                  descriptor,(u32)size)<0)continue;
      if(!mzr_parse(descriptor,(size_t)size,&mh_auto))continue;
      mh_auto_active=1;
     }
     for(int k=0;k<it->bNumEndpoints;k++){
      usb_endpointdesc*e=&it->endpoints[k];
      if((e->bEndpointAddress&0x80)&&(e->bmAttributes&3)==3){
       unsigned packet=e->wMaxPacketSize&0x07ffu;
       if(!packet||packet>sizeof(mh_report))continue;
       if(x360&&(packet<20||packet>64))continue;
       mh_ep=e->bEndpointAddress;mh_len=(u8)packet;
       if(known&&mh_len<7)continue;
       if(mh_raw_capture&&!known&&(packet<4||packet>64))continue;
       ok=1;break;
      }
     }
    }
   }
   USB_FreeDescriptors(&desc);
  }
  /* Nintendont MultiIn=4 needs <=32 byte reports; no guessing on
   * larger packets which would overlap its 32-byte logical pad slots. */
  if(!known && !mh_auto_active && !mh_raw_capture)ok=0;
  if(known&&mh_profile.multiin==4 &&
     (mh_len>32 || mh_profile.multivalue<1 || mh_profile.multivalue>4))ok=0;
  if(known&&mh_profile.multiin==3 &&
     (mh_profile.multivalue<1 || mh_profile.multivalue>mh_len))ok=0;
  if(!ok){mh_auto_active=0;USB_CloseDevice(&fd);continue;}
  mh_fd=fd;mh_device_id=list[i].device_id;mh_vid=list[i].vid;mh_pid=list[i].pid;mh_dead=0;
  mh_raw_only=mh_raw_capture&&!known&&!mh_auto_active;
  mh_profile_source=known?1:(mh_auto_active?2:(mh_raw_only?3:0));
  for(int j=0;j<4;j++){mh_live[j]=0;mh_report_buttons[j]=0;mh_power[j]=0;
   mh_buttons[j]=0;mh_previous[j]=0;}
  if(USB_ReadIntrMsgAsync(fd,mh_ep,mh_len,mh_report,mh_report_cb,NULL)<0){
   mh_read_errors++;mh_fd=-1;mh_auto_active=0;USB_CloseDevice(&fd);
   continue;
  }
  return; /* Found and armed one HID-compatible USB device. */
 }
 } /* fallback to known vendor-class device only after HID pass */
}

#ifdef MAIZO_FRONTEND_KEYBOARD
/* ---- USB keyboard (HID boot protocol), frontend only ----
 * A second HID device next to the gamepad: the IOS USB stack allows
 * several open devices, so a keyboard and a gamepad (or a hub with
 * both) work together. Only boot-protocol keyboards are claimed
 * (interface class 3, subclass 1, protocol 1); report-protocol-only
 * keyboards are left alone instead of guessed. Adapted DOLs do not
 * define MAIZO_FRONTEND_KEYBOARD and are unchanged. */
static s32 mk_fd=-1;
static u8 mk_ep=0x81,mk_len=8;
static u16 mk_vid=0,mk_pid=0;
static volatile unsigned mk_reports=0;
static volatile int mk_dead=0,mk_live=0;
static unsigned char mk_report[16] ATTRIBUTE_ALIGN(32);
static volatile unsigned char mk_keys[6]={0,0,0,0,0,0};
static volatile unsigned char mk_mod=0;
/* Newly pressed usages (with shift flag in bit 8) for typing. */
static volatile unsigned mk_queue[32];
static volatile unsigned mk_q_head=0,mk_q_tail=0;
static s32 mk_cb(s32 result,void *unused){
 (void)unused;
 if(!mh_running||mk_fd<0)return 0;
 if(result>=0){
  unsigned received=result>0?(unsigned)result:(unsigned)mk_len;
  if(received>=8){
   mk_reports++;mk_live=1;
   unsigned char mod=mk_report[0];
   for(int i=0;i<6;i++){
    unsigned char usage=mk_report[2+i];
    if(usage<4)continue; /* 0 empty, 1 rollover error */
    int was=0;
    for(int j=0;j<6;j++)if(mk_keys[j]==usage)was=1;
    if(!was){
     unsigned next=(mk_q_head+1)&31;
     if(next!=mk_q_tail){
      mk_queue[mk_q_head]=usage|((mod&0x22)?0x100u:0u);
      mk_q_head=next;
     }
    }
   }
   for(int i=0;i<6;i++)mk_keys[i]=mk_report[2+i];
   mk_mod=mod;
  }
  if(USB_ReadIntrMsgAsync(mk_fd,mk_ep,mk_len,mk_report,mk_cb,NULL)<0)
   mk_dead=1;
 }else{
  mk_live=0;mk_dead=1;
  for(int i=0;i<6;i++)mk_keys[i]=0;
  mk_mod=0;
 }
 return 0;
}
static void mk_attach(void){
 usb_device_entry list[32] ATTRIBUTE_ALIGN(32);u8 count=0;
 if(USB_GetDeviceList(list,32,USB_CLASS_HID,&count)<0)return;
 for(int i=0;i<count&&i<32;i++){
  if(mh_fd>=0&&list[i].device_id==mh_device_id)continue;
  s32 fd=-1;
  if(USB_OpenDevice(list[i].device_id,list[i].vid,list[i].pid,&fd)<0||fd<0)
   continue;
  usb_devdesc desc;int ok=0;memset(&desc,0,sizeof(desc));
  u8 iface=0;
  if(USB_GetDescriptors(fd,&desc)>=0){
   for(int c=0;c<desc.bNumConfigurations&&!ok;c++){
    usb_configurationdesc*cfg=&desc.configurations[c];
    for(int j=0;j<cfg->bNumInterfaces&&!ok;j++){
     usb_interfacedesc*it=&cfg->interfaces[j];
     if(it->bInterfaceClass!=USB_CLASS_HID||
        it->bInterfaceSubClass!=1||it->bInterfaceProtocol!=1)
      continue; /* boot keyboard only */
     for(int k=0;k<it->bNumEndpoints;k++){
      usb_endpointdesc*e=&it->endpoints[k];
      if((e->bEndpointAddress&0x80)&&(e->bmAttributes&3)==3){
       unsigned packet=e->wMaxPacketSize&0x07ffu;
       if(packet<8||packet>sizeof(mk_report))continue;
       mk_ep=e->bEndpointAddress;mk_len=(u8)packet;
       iface=it->bInterfaceNumber;ok=1;break;
      }
     }
    }
   }
   USB_FreeDescriptors(&desc);
  }
  if(!ok){USB_CloseDevice(&fd);continue;}
  /* SET_PROTOCOL(boot) + SET_IDLE(0): standard HID class requests.
   * Failure is non-fatal; many keyboards default to boot reports. */
  USB_WriteCtrlMsg(fd,0x21,0x0b,0,iface,0,NULL);
  USB_WriteCtrlMsg(fd,0x21,0x0a,0,iface,0,NULL);
  mk_fd=fd;mk_vid=list[i].vid;mk_pid=list[i].pid;mk_dead=0;mk_live=0;
  for(int j=0;j<6;j++)mk_keys[j]=0;
  mk_mod=0;mk_q_head=mk_q_tail=0;
  if(USB_ReadIntrMsgAsync(fd,mk_ep,mk_len,mk_report,mk_cb,NULL)<0){
   mk_fd=-1;USB_CloseDevice(&fd);continue;
  }
  return;
 }
}
static void mk_tick(void){
 if(mk_dead&&mk_fd>=0){
  s32 fd=mk_fd;mk_fd=-1;mk_dead=0;mk_live=0;
  for(int i=0;i<6;i++)mk_keys[i]=0;
  mk_mod=0;
  USB_CloseDevice(&fd);
 }
 if(mk_fd<0&&(mh_frame%120==61))mk_attach();
}
static void mk_shutdown(void){
 s32 fd=mk_fd;mk_fd=-1;mk_dead=0;mk_live=0;
 for(int i=0;i<6;i++)mk_keys[i]=0;
 mk_mod=0;
 if(fd>=0)USB_CloseDevice(&fd);
}
static int maizo_kbd_connected(void){return mk_fd>=0&&mk_live;}
static unsigned maizo_kbd_pop(void){ /* usage|shift<<8, 0 = empty */
 if(mk_q_tail==mk_q_head)return 0;
 unsigned v=mk_queue[mk_q_tail];
 mk_q_tail=(mk_q_tail+1)&31;
 return v;
}
#endif /* MAIZO_FRONTEND_KEYBOARD */

/* Attach backoff: a failed scan is not free. With only a USB disk
 * mounted (or an unrecognized pad), every scan enumerates devices and
 * probes controller.ini paths on FAT; retrying that every 120 frames
 * forever stalls the GUI loop next to the mounted disk. First attempt
 * is immediate, then 120/240/480 frames, capped at 600 (~10 s), so a
 * replugged pad is still found without a permanent enumeration tax.
 * A successful attach or a disconnect resets the interval, so replug
 * after a real session is retried immediately. */
static unsigned mh_attach_wait=0,mh_attach_interval=120;
/* IN-14 wizard controls (frontend only; adapted modules never arm). */
static void maizo_hid_force_reattach(void) __attribute__((unused));
static void maizo_hid_force_reattach(void){
 if(mh_fd>=0){
  s32 fd=mh_fd;mh_fd=-1;
  for(int i=0;i<4;i++){mh_live[i]=0;mh_report_buttons[i]=0;mh_power[i]=0;
   mh_buttons[i]=mh_previous[i]=0;}
  USB_CloseDevice(&fd);
 }
 mh_auto_active=0;mh_raw_only=0;mh_dead=0;
 mh_attach_wait=0;mh_attach_interval=120;
}
static void maizo_hid_raw_capture_arm(int armed) __attribute__((unused));
static void maizo_hid_raw_capture_arm(int armed){
 mh_raw_capture=!!armed;
 if(armed&&mh_fd<0)mh_attach_wait=0; /* scan now, not after backoff */
 if(!armed&&mh_raw_only)maizo_hid_force_reattach();
}
static int maizo_hid_raw_snapshot(unsigned char*buf,size_t cap,int*len,
                                  unsigned*vid,unsigned*pid,unsigned*seq)
 __attribute__((unused));
static int maizo_hid_raw_snapshot(unsigned char*buf,size_t cap,int*len,
                                  unsigned*vid,unsigned*pid,unsigned*seq){
 if(!buf||cap<mh_raw_len||!mh_raw_seq||mh_fd<0)return 0;
 unsigned before=mh_raw_seq;
 for(unsigned i=0;i<mh_raw_len;i++)buf[i]=mh_raw_report[i];
 if(mh_raw_seq!=before){ /* report landed mid-copy: take the new one */
  before=mh_raw_seq;
  for(unsigned i=0;i<mh_raw_len;i++)buf[i]=mh_raw_report[i];
 }
 if(len)*len=(int)mh_raw_len;
 if(vid)*vid=mh_raw_vid;
 if(pid)*pid=mh_raw_pid;
 if(seq)*seq=before;
 return 1;
}
static void maizo_hid_tick(void){
 static int initialized=0;mh_frame++;
 mh_load_launch_remap();
 if(!mh_enabled){
  for(int i=0;i<4;i++){mh_previous[i]=mh_buttons[i];mh_buttons[i]=0;}
  return;
 }
 if(!initialized){USB_Initialize();initialized=1;mh_running=1;}
 if(mh_dead&&mh_fd>=0){
  s32 fd=mh_fd;mh_fd=-1;mh_dead=0;
  for(int i=0;i<4;i++){mh_live[i]=0;mh_report_buttons[i]=0;}
  USB_CloseDevice(&fd);
  mh_auto_active=0;mh_raw_only=0;
  mh_attach_wait=0;mh_attach_interval=120;
 }
 for(int i=0;i<4;i++){
  mh_previous[i]=mh_buttons[i];
  mh_buttons[i]=mh_live[i]?mh_report_buttons[i]:0;
 }
 if(mh_fd<0){
  if(mh_attach_wait)mh_attach_wait--;
  else{
   mh_attach();
   if(mh_fd<0){
    mh_attach_wait=mh_attach_interval;
    if(mh_attach_interval<600){
     mh_attach_interval*=2;
     if(mh_attach_interval>600)mh_attach_interval=600;
    }
   }else{mh_attach_wait=0;mh_attach_interval=120;}
  }
 }
#ifdef MAIZO_FRONTEND_KEYBOARD
 mk_tick();
#endif
}
/* Playback snapshot (WiiMC MPlayer): the already-attached interrupt
 * endpoint keeps reporting asynchronously, so the hot loop only copies
 * four button masks -- no USB enumeration, no FAT probes, no descriptor
 * reads while MPlayer streams from the same USB bus. Must still honor
 * mh_enabled: media_hid=0 means the pad must not drive playback even
 * if a report somehow arrived. Disconnect during playback zeroes the
 * snapshot via mh_live; re-attach waits for the GUI tick (backoff). */
static void maizo_hid_tick_attached(void) __attribute__((unused));
static void maizo_hid_tick_attached(void){
 mh_frame++;
 for(int i=0;i<4;i++){
  mh_previous[i]=mh_buttons[i];
  mh_buttons[i]=(mh_enabled&&mh_live[i])?mh_report_buttons[i]:0;
 }
}
static int maizo_hid_connected(int chan){return chan>=0&&chan<4&&mh_live[chan];}
static u16 maizo_hid_held(int chan){return maizo_hid_connected(chan)?(u16)mh_buttons[chan]:0;}
static u16 maizo_hid_down(int chan){return maizo_hid_connected(chan)?(u16)(mh_buttons[chan]&~mh_previous[chan]):0;}
static u16 maizo_hid_up(int chan){return chan>=0&&chan<4?(u16)(mh_previous[chan]&~mh_buttons[chan]):0;}
static s8 maizo_hid_stickX(int chan,s8 native){return maizo_hid_connected(chan)?mh_ax[chan]:native;}
static s8 maizo_hid_stickY(int chan,s8 native){return maizo_hid_connected(chan)?mh_ay[chan]:native;}
static s8 maizo_hid_substickX(int chan,s8 native){return maizo_hid_connected(chan)?mh_rx[chan]:native;}
static s8 maizo_hid_substickY(int chan,s8 native){return maizo_hid_connected(chan)?mh_ry[chan]:native;}

/* Every DOL owns its own USB stack; avoid leaving async HID reads alive when
 * an application shuts down or replaces its IOS. */
static void maizo_hid_shutdown(void){
#ifdef MAIZO_FRONTEND_KEYBOARD
 mk_shutdown();
#endif
 int was_running=mh_running;
 mh_running=0;mh_dead=0;
 s32 fd=mh_fd;mh_fd=-1;
 for(int i=0;i<4;i++){
  mh_live[i]=0;mh_report_buttons[i]=0;
  mh_buttons[i]=mh_previous[i]=0;
 }
 if(fd>=0)USB_CloseDevice(&fd);
 mh_auto_active=0;mh_raw_only=0;mh_raw_capture=0;
 if(was_running)USB_Deinitialize();
}

/* Exit detach for adapted DOLs (WiiMC): stop the async interrupt read
 * and close only the HID device. Deliberately NOT USB_Deinitialize():
 * the host app may still be flushing settings/media on the USB disk in
 * its own exit path, and killing the whole USB stack from an atexit
 * handler could corrupt that. mh_running=0 first so a callback already
 * in flight cannot re-arm a read on the closing descriptor. */
static void maizo_hid_detach(void) __attribute__((unused));
static void maizo_hid_detach(void){
 mh_running=0;mh_dead=0;
 s32 fd=mh_fd;mh_fd=-1;
 for(int i=0;i<4;i++){
  mh_live[i]=0;mh_report_buttons[i]=0;
  mh_buttons[i]=mh_previous[i]=0;
 }
 if(fd>=0)USB_CloseDevice(&fd);
 mh_auto_active=0;
 mh_attach_wait=0;mh_attach_interval=120;
}
static void maizo_hid_register_exit_detach(void) __attribute__((unused));
static void maizo_hid_register_exit_detach(void){
 static int registered=0;
 if(registered)return;
 registered=1;
 (void)atexit(maizo_hid_detach);
}

/* Explicit reinitialization after a deliberate IOS reload by an installer.
 * This is not an IOS-resident HID service; USB is opened afresh under the
 * newly selected IOS, with its own compatibility limitations. */
static void maizo_hid_resume(void){
 if(!mh_enabled)return;
 USB_Initialize();
 mh_fd=-1;mh_dead=0;mh_auto_active=0;mh_running=1;mh_frame=0;
 mh_attach_wait=0;mh_attach_interval=120;
}
