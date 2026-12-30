/*
 * MaizoWii frontend input: every controller speaks the same language.
 *
 * Wiimote (+Nunchuk/Classic), GameCube pads (all 4 ports), generic
 * USB HID gamepads and USB boot keyboards are merged into one
 * abstract action mask (include/input_map.h). Any connected device
 * can drive every screen; the last device that produced input is
 * reported so footers/diagnostics can name it.
 */
#include "app.h"
#include "input_map.h"
#include "input_remap.h"
#include <wiiuse/wpad.h>
#include <ogc/usb.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#define MAIZO_FRONTEND_KEYBOARD 1
#include "../integrations/maizo_hid.inc"

/* The portable mapping header must never drift from libogc. */
_Static_assert(MZ_PAD_A==PAD_BUTTON_A&&MZ_PAD_B==PAD_BUTTON_B&&
               MZ_PAD_X==PAD_BUTTON_X&&MZ_PAD_Y==PAD_BUTTON_Y&&
               MZ_PAD_L==PAD_TRIGGER_L&&MZ_PAD_R==PAD_TRIGGER_R&&
               MZ_PAD_Z==PAD_TRIGGER_Z&&MZ_PAD_START==PAD_BUTTON_START&&
               MZ_PAD_UP==PAD_BUTTON_UP&&MZ_PAD_DOWN==PAD_BUTTON_DOWN&&
               MZ_PAD_LEFT==PAD_BUTTON_LEFT&&MZ_PAD_RIGHT==PAD_BUTTON_RIGHT,
               "PAD bits drifted");
_Static_assert((1u<<MZ_RA_ACCEPT)==MZ_ACT_ACCEPT&&
               (1u<<MZ_RA_HOME)==MZ_ACT_HOME&&
               (1u<<MZ_RA_PAGE_DOWN)==MZ_ACT_PAGE_DOWN&&
               (int)MZ_REMAP_PAD_A==(int)MZ_PAD_A,
               "remap action bits drifted");
enum { DEV_WIIMOTE=0,DEV_EXPANSION=1,DEV_GC=2,DEV_USB=3,DEV_KEYBOARD=4 };
static int last_device=DEV_WIIMOTE;
static unsigned diag_wpad_held=0,diag_pad_held=0,diag_kbd_held=0;
static unsigned tuning_delay=22,tuning_rate=6,tuning_deadzone=45;
static MzRemap active_remap;
static int active_remap_ready=0;
void input_set_remap(const MzRemap*r){
 if(r&&mz_remap_validate(r))active_remap=*r;
 else mz_remap_identity(&active_remap);
 active_remap_ready=1;
}
void input_set_tuning(unsigned delay,unsigned rate,unsigned deadzone){
 tuning_delay=delay<8?8:delay>45?45:delay;
 tuning_rate=rate<2?2:rate>14?14:rate;
 tuning_deadzone=deadzone<15?15:deadzone>80?80:deadzone;
}

void input_hid_diagnostics(HidDiagnostics*out){
 if(!out)return;
 memset(out,0,sizeof(*out));
 out->vid=mh_fd>=0?mh_vid:mh_seen_vid;
 out->pid=mh_fd>=0?mh_pid:mh_seen_pid;
 out->reports=mh_report_count;
 out->read_errors=mh_read_errors;
 out->connected=mh_live[0]||mh_live[1]||mh_live[2]||mh_live[3];
 out->profile_loaded=mh_profile_source;
 out->last_report_id=mh_last_report_id;
 out->endpoint=mh_ep;out->packet_size=mh_len;
 out->multiin=mh_profile.multiin;
 out->connected_ports=0;
 for(int port=0;port<4;port++){
  out->held[port]=(unsigned)maizo_hid_held(port);
  out->stick_x[port]=mh_ax[port];out->stick_y[port]=mh_ay[port];
  if(mh_live[port])out->connected_ports++;
 }
 out->keyboard_connected=maizo_kbd_connected();
 out->keyboard_vid=mk_vid;out->keyboard_pid=mk_pid;
 out->keyboard_reports=mk_reports;
 out->last_device=last_device;
 out->wpad_held=diag_wpad_held;
 out->pad_held=diag_pad_held;
 out->keyboard_held=diag_kbd_held;
 out->raw_len=mh_raw_len;out->raw_seq=mh_raw_seq;
 out->raw_vid=mh_raw_vid;out->raw_pid=mh_raw_pid;
 out->raw_capture_armed=mh_raw_capture;
}
void input_hid_raw_capture_arm(int armed){
 maizo_hid_raw_capture_arm(armed);
}
void input_hid_reattach(void){maizo_hid_force_reattach();}
int input_hid_raw_snapshot(unsigned char*buf,size_t cap,int*len,
                           unsigned*vid,unsigned*pid,unsigned*seq){
 return maizo_hid_raw_snapshot(buf,cap,len,vid,pid,seq);
}
static unsigned input_frames=0;
static int skip_hid=0;
static int hid_started=0;
/* HID is an IOS USB-class interface, NOT a FAT volume. */
void input_storage_ready(int ready){(void)ready;}
static int has_file(const char*name){
 FILE*f=fopen(name,"rb");
 if(!f)return 0;
 fclose(f);return 1;
}
void input_init(void){
 input_frames=0;hid_started=0;last_device=DEV_WIIMOTE;
 skip_hid=has_file("sd:/maizo/disable-hid.flag")||
          has_file("usb:/maizo/disable-hid.flag");
 PAD_Init();WPAD_Init();
 for(int i=0;i<4;i++)WPAD_SetDataFormat(i,WPAD_FMT_BTNS_ACC_IR);
}
void input_shutdown(void){
 if(hid_started)maizo_hid_shutdown();
 WPAD_Shutdown();
}


/* Translate the toolchain's WPAD bits (they differ between libogc
 * generations) into the stable normalized layout of input_map.h. */
static uint32_t normalize_wpad(u32 w,int expansion){
 uint32_t m=0;
 if(w&WPAD_BUTTON_UP)m|=MZ_WPAD_UP;
 if(w&WPAD_BUTTON_DOWN)m|=MZ_WPAD_DOWN;
 if(w&WPAD_BUTTON_LEFT)m|=MZ_WPAD_LEFT;
 if(w&WPAD_BUTTON_RIGHT)m|=MZ_WPAD_RIGHT;
 if(w&WPAD_BUTTON_A)m|=MZ_WPAD_A;
 if(w&WPAD_BUTTON_B)m|=MZ_WPAD_B;
 if(w&WPAD_BUTTON_1)m|=MZ_WPAD_1;
 if(w&WPAD_BUTTON_2)m|=MZ_WPAD_2;
 if(w&WPAD_BUTTON_MINUS)m|=MZ_WPAD_MINUS;
 if(w&WPAD_BUTTON_PLUS)m|=MZ_WPAD_PLUS;
 if(w&WPAD_BUTTON_HOME)m|=MZ_WPAD_HOME;
 if(expansion==2){
  if(w&WPAD_CLASSIC_BUTTON_UP)m|=MZ_CLASSIC_UP;
  if(w&WPAD_CLASSIC_BUTTON_DOWN)m|=MZ_CLASSIC_DOWN;
  if(w&WPAD_CLASSIC_BUTTON_LEFT)m|=MZ_CLASSIC_LEFT;
  if(w&WPAD_CLASSIC_BUTTON_RIGHT)m|=MZ_CLASSIC_RIGHT;
  if(w&WPAD_CLASSIC_BUTTON_A)m|=MZ_CLASSIC_A;
  if(w&WPAD_CLASSIC_BUTTON_B)m|=MZ_CLASSIC_B;
  if(w&WPAD_CLASSIC_BUTTON_X)m|=MZ_CLASSIC_X;
  if(w&WPAD_CLASSIC_BUTTON_Y)m|=MZ_CLASSIC_Y;
  if(w&WPAD_CLASSIC_BUTTON_ZL)m|=MZ_CLASSIC_ZL;
  if(w&WPAD_CLASSIC_BUTTON_ZR)m|=MZ_CLASSIC_ZR;
  if(w&WPAD_CLASSIC_BUTTON_PLUS)m|=MZ_CLASSIC_PLUS;
  if(w&WPAD_CLASSIC_BUTTON_MINUS)m|=MZ_CLASSIC_MINUS;
  if(w&WPAD_CLASSIC_BUTTON_HOME)m|=MZ_CLASSIC_HOME;
#ifdef WPAD_CLASSIC_BUTTON_L
  if(w&WPAD_CLASSIC_BUTTON_L)m|=MZ_CLASSIC_L;
  if(w&WPAD_CLASSIC_BUTTON_R)m|=MZ_CLASSIC_R;
#else
  if(w&WPAD_CLASSIC_BUTTON_FULL_L)m|=MZ_CLASSIC_L;
  if(w&WPAD_CLASSIC_BUTTON_FULL_R)m|=MZ_CLASSIC_R;
#endif
 }else if(expansion==1){
  if(w&WPAD_NUNCHUK_BUTTON_Z)m|=MZ_NUNCHUK_Z;
  if(w&WPAD_NUNCHUK_BUTTON_C)m|=MZ_NUNCHUK_C;
 }
 return m;
}

void input_poll(Input*out){
 if(!out)return;
 memset(out,0,sizeof(*out));
 PAD_ScanPads();WPAD_ScanPads();
 /* Let GX finish displaying the first screens before any IOS USB query. */
 if(input_frames<0xffffffffu)input_frames++;
 if(!skip_hid && input_frames>90){
  hid_started=1;
  maizo_hid_tick();
 }
 const int dz=(int)tuning_deadzone;
 uint32_t per_device[5]={0,0,0,0,0};
 diag_wpad_held=0;diag_pad_held=0;diag_kbd_held=0;
 for(int port=0;port<4;port++){
  unsigned gc=PAD_ButtonsHeld(port);
  if(PAD_TriggerL(port)>90)gc|=PAD_TRIGGER_L;
  if(PAD_TriggerR(port)>90)gc|=PAD_TRIGGER_R;
  diag_pad_held|=gc;
  per_device[DEV_GC]|=mz_map_gc(gc);
  per_device[DEV_GC]|=mz_axis_dirs(PAD_StickX(port),PAD_StickY(port),dz);
  per_device[DEV_GC]|=mz_cstick_dirs(PAD_SubStickX(port),
                                     PAD_SubStickY(port),dz+15);
  u32 w=WPAD_ButtonsHeld(port);
  diag_wpad_held|=w;
  u32 expansion=WPAD_EXP_NONE;
  WPAD_Probe(port,&expansion);
  int dev=expansion==WPAD_EXP_CLASSIC||expansion==WPAD_EXP_NUNCHUK?
          DEV_EXPANSION:DEV_WIIMOTE;
  int exp_kind=expansion==WPAD_EXP_NUNCHUK?1:
               expansion==WPAD_EXP_CLASSIC?2:0;
  per_device[dev]|=mz_map_wpad(normalize_wpad(w,exp_kind),exp_kind);
  WPADData *data=WPAD_Data(port);
  /* wiiuse joysticks report angle (0=up, clockwise) + magnitude 0..1 */
  if(data&&expansion==WPAD_EXP_CLASSIC){
   float la=data->exp.classic.ljs.ang*0.01745329f;
   float ra=data->exp.classic.rjs.ang*0.01745329f;
   int lx=(int)(sinf(la)*data->exp.classic.ljs.mag*100.0f);
   int ly=(int)(cosf(la)*data->exp.classic.ljs.mag*100.0f);
   int rx=(int)(sinf(ra)*data->exp.classic.rjs.mag*100.0f);
   int ry=(int)(cosf(ra)*data->exp.classic.rjs.mag*100.0f);
   per_device[dev]|=mz_axis_dirs(lx,ly,dz);
   per_device[dev]|=mz_cstick_dirs(rx,ry,dz+15);
   if(data->exp.classic.l_shoulder>0.45f)per_device[dev]|=MZ_ACT_TAB_PREV;
   if(data->exp.classic.r_shoulder>0.45f)per_device[dev]|=MZ_ACT_TAB_NEXT;
  }else if(data&&expansion==WPAD_EXP_NUNCHUK){
   float ja=data->exp.nunchuk.js.ang*0.01745329f;
   int jx=(int)(sinf(ja)*data->exp.nunchuk.js.mag*100.0f);
   int jy=(int)(cosf(ja)*data->exp.nunchuk.js.mag*100.0f);
   per_device[dev]|=mz_axis_dirs(jx,jy,dz);
  }
  if(maizo_hid_connected(port)){
   per_device[DEV_USB]|=mz_map_gc(maizo_hid_held(port));
   if(maizo_hid_power_held(port))per_device[DEV_USB]|=MZ_ACT_HOME;
   per_device[DEV_USB]|=mz_axis_dirs(maizo_hid_stickX(port,0),
                                     maizo_hid_stickY(port,0),dz);
   per_device[DEV_USB]|=mz_cstick_dirs(maizo_hid_substickX(port,0),
                                       maizo_hid_substickY(port,0),dz+15);
  }
 }
 for(int i=0;i<6;i++){
  unsigned usage=mk_keys[i];
  if(usage>=4){
   diag_kbd_held|=1u<<(usage&31);
   per_device[DEV_KEYBOARD]|=mz_map_key_usage(usage);
  }
 }
 unsigned popped;
 while((popped=maizo_kbd_pop())!=0){
  unsigned usage=popped&0xff;
  int shift=(popped&0x100)!=0;
  char c=mz_key_char(usage,shift);
  if(c&&!out->typed)out->typed=c;
  if(usage==0x2a)out->typed='\b';
 }
 uint32_t raw_held=0;
 for(int d=0;d<5;d++)raw_held|=per_device[d];
 if(!active_remap_ready)input_set_remap(NULL);
 /* IN-08: one abstract mask for every device, remapped once here.
  * Wiimote/Nunchuk/Classic/GameCube/HID/keyboard paths above are
  * untouched; capture screens read raw_* instead. */
 uint32_t held=mz_remap_apply(&active_remap,raw_held);
 static uint32_t previous_raw=0;
 out->raw_held=raw_held;
 out->raw_pressed=raw_held&~previous_raw;
 previous_raw=raw_held;
 static MzRepeat repeat={0,0};
 uint32_t pressed=mz_repeat_step(&repeat,held,tuning_delay,tuning_rate);
 static uint32_t previous_per_device[5]={0,0,0,0,0};
 for(int d=0;d<5;d++){
  if(per_device[d]&~previous_per_device[d])last_device=d;
  previous_per_device[d]=per_device[d];
 }
 if(out->typed)last_device=DEV_KEYBOARD;
 out->device=last_device;
 out->up=!!(pressed&MZ_ACT_UP);out->down=!!(pressed&MZ_ACT_DOWN);
 out->left=!!(pressed&MZ_ACT_LEFT);out->right=!!(pressed&MZ_ACT_RIGHT);
 out->accept=!!(pressed&MZ_ACT_ACCEPT);out->back=!!(pressed&MZ_ACT_BACK);
 out->favorite=!!(pressed&MZ_ACT_DETAIL);out->search=!!(pressed&MZ_ACT_SEARCH);
 out->settings=!!(pressed&MZ_ACT_SETTINGS);
 out->refresh=!!(pressed&MZ_ACT_REFRESH);
 out->home=!!(pressed&MZ_ACT_HOME);
 out->page_up=!!(pressed&MZ_ACT_PAGE_UP);
 out->page_down=!!(pressed&MZ_ACT_PAGE_DOWN);
 out->tab_prev=!!(pressed&MZ_ACT_TAB_PREV);
 out->tab_next=!!(pressed&MZ_ACT_TAB_NEXT);
 out->hid_present=mh_live[0]||mh_live[1]||mh_live[2]||mh_live[3];
}
