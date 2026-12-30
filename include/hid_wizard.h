/*
 * MaizoWii assisted HID profile wizard core (IN-14, GPL-2.0-or-later).
 *
 * Turns raw USB HID input reports into a Nintendont-style
 * controller.ini (controllers/VID_PID.ini) that the existing frontend
 * loader (integrations/maizo_hid.inc mh_load_profile) and
 * MaizoGameCube already parse: VID/PID in hex, button offset in
 * decimal + mask in hex, DPAD=0 individual bits or DPAD=1 hat nibble,
 * StickX/CStickX axis byte offsets in hex.
 *
 * Portable: production UI (source/main.c) feeds it the last raw report
 * captured by the HID shim; host tests feed it synthetic reports.
 * Nothing here talks to USB or FAT.
 *
 * Honest limits (declared in the UI):
 *  - buttons must be single bits that turn ON against the neutral
 *    baseline; multi-bit/analog-trigger buttons are rejected as
 *    ambiguous instead of guessed;
 *  - the D-pad is either individual bits or a standard 8-way hat
 *    nibble (cardinals 0/2/4/6 steps); other hat encodings are
 *    rejected, diagonals are derived only for the standard pattern;
 *  - axes must be single 8-bit bytes centred near 128 that INCREASE
 *    to the right/down (the loader's convention); inverted or
 *    off-centre or 16-bit axes are rejected, never saved wrong;
 *  - MultiIn adapters, report-ID multiplexing and vendor/XInput
 *    devices that never expose a HID-class interrupt report cannot be
 *    profiled this way.
 */
#ifndef MAIZO_HID_WIZARD_H
#define MAIZO_HID_WIZARD_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
 MZ_WIZ_BASELINE=0, MZ_WIZ_A, MZ_WIZ_B, MZ_WIZ_X, MZ_WIZ_Y,
 MZ_WIZ_L, MZ_WIZ_R, MZ_WIZ_Z, MZ_WIZ_START, MZ_WIZ_POWER,
 MZ_WIZ_UP, MZ_WIZ_RIGHT, MZ_WIZ_DOWN, MZ_WIZ_LEFT,
 MZ_WIZ_STICKX, MZ_WIZ_STICKY, MZ_WIZ_CSTICKX, MZ_WIZ_CSTICKY,
 MZ_WIZ_DONE
};
#define MZ_WIZ_BUTTONS 13 /* A..LEFT */
#define MZ_WIZ_AXES 4
#define MZ_WIZ_REPORT_MAX 64
enum {
 MZ_WIZ_OK=0, MZ_WIZ_ERR_NO_BASELINE, MZ_WIZ_ERR_LEN,
 MZ_WIZ_ERR_AMBIGUOUS, MZ_WIZ_ERR_DUPLICATE, MZ_WIZ_ERR_INVERTED,
 MZ_WIZ_ERR_CENTER, MZ_WIZ_ERR_HAT, MZ_WIZ_ERR_TOO_FEW
};
typedef struct { int8_t offset; uint8_t mask,press_val; int captured,hat; }
 MzWizButton;
typedef struct {
 uint16_t vid,pid;
 uint8_t len,baseline[MZ_WIZ_REPORT_MAX];
 int step,phase,last_error; /* phase: 0 wait release, 1 wait press */
 int cand_offset,cand_count;
 uint8_t cand_mask,cand_press;
 MzWizButton button[MZ_WIZ_BUTTONS];
 int8_t axis_offset[MZ_WIZ_AXES];
 int axis_captured[MZ_WIZ_AXES];
} MzWiz;

static __attribute__((unused)) void mz_wiz_init(MzWiz*w,uint16_t vid,uint16_t pid){
 if(!w)return;
 memset(w,0,sizeof(*w));
 w->vid=vid;w->pid=pid;w->step=MZ_WIZ_BASELINE;
 for(int i=0;i<MZ_WIZ_BUTTONS;i++)w->button[i].offset=-1;
 for(int i=0;i<MZ_WIZ_AXES;i++)w->axis_offset[i]=-1;
}
static __attribute__((unused)) const char*mz_wiz_step_label(int step){
 switch(step){
 case MZ_WIZ_BASELINE:return "SOLTE TUDO NO CONTROLE USB";
 case MZ_WIZ_A:return "APERTE A (CONFIRMAR)";
 case MZ_WIZ_B:return "APERTE B (VOLTAR)";
 case MZ_WIZ_X:return "APERTE X";
 case MZ_WIZ_Y:return "APERTE Y";
 case MZ_WIZ_L:return "APERTE L / LB";
 case MZ_WIZ_R:return "APERTE R / RB";
 case MZ_WIZ_Z:return "APERTE Z / SELECT";
 case MZ_WIZ_START:return "APERTE START";
 case MZ_WIZ_POWER:return "APERTE POWER / HOME / GUIA";
 case MZ_WIZ_UP:return "APERTE D-PAD CIMA";
 case MZ_WIZ_RIGHT:return "APERTE D-PAD DIREITA";
 case MZ_WIZ_DOWN:return "APERTE D-PAD BAIXO";
 case MZ_WIZ_LEFT:return "APERTE D-PAD ESQUERDA";
 case MZ_WIZ_STICKX:return "ANALOGICO ESQUERDO: TODO PARA DIREITA";
 case MZ_WIZ_STICKY:return "ANALOGICO ESQUERDO: TODO PARA BAIXO";
 case MZ_WIZ_CSTICKX:return "ANALOGICO DIREITO: TODO PARA DIREITA";
 case MZ_WIZ_CSTICKY:return "ANALOGICO DIREITO: TODO PARA BAIXO";
 default:return "REVISAR E SALVAR";
 }
}
static __attribute__((unused)) const char*mz_wiz_error_text(int error){
 switch(error){
 case MZ_WIZ_ERR_AMBIGUOUS:return "MAIS DE UM BOTAO/EIXO MUDOU: SOLTE E TENTE SO UM";
 case MZ_WIZ_ERR_DUPLICATE:return "ESSE BOTAO JA FOI USADO EM OUTRO PASSO";
 case MZ_WIZ_ERR_INVERTED:return "EIXO INVERTIDO: O LOADER NAO SUPORTA, PULE ESTE EIXO";
 case MZ_WIZ_ERR_CENTER:return "EIXO FORA DO CENTRO 128: NAO DA PARA SALVAR CERTO, PULE";
 case MZ_WIZ_ERR_HAT:return "D-PAD HAT FORA DO PADRAO 8 VIAS: PULE O D-PAD";
 case MZ_WIZ_ERR_LEN:return "TAMANHO DO RELATORIO MUDOU: RECONECTE E RECOMECE";
 case MZ_WIZ_ERR_TOO_FEW:return "FALTAM BOTOES: A, B E PELO MENOS 4 NO TOTAL";
 default:return "AGUARDANDO CONTROLE USB";
 }
}
static __attribute__((unused)) int mz_wiz_set_baseline(MzWiz*w,const uint8_t*report,int len){
 if(!w||!report||!w->vid||!w->pid)return 0;
 if(len<4||len>MZ_WIZ_REPORT_MAX)return 0;
 memcpy(w->baseline,report,(size_t)len);
 w->len=(uint8_t)len;w->step=MZ_WIZ_A;w->phase=1;
 w->cand_count=0;w->last_error=MZ_WIZ_OK;
 return 1;
}
static __attribute__((unused)) int mz_wiz_captured_count(const MzWiz*w){
 int n=0;
 if(!w)return 0;
 for(int i=0;i<MZ_WIZ_BUTTONS;i++)if(w->button[i].captured)n++;
 for(int i=0;i<MZ_WIZ_AXES;i++)if(w->axis_captured[i])n++;
 return n;
}
static __attribute__((unused)) int mz_wiz_is_axis_step(int step){
 return step>=MZ_WIZ_STICKX&&step<=MZ_WIZ_CSTICKY;
}
/* Neutral = back to baseline, tolerating small analog jitter. */
static __attribute__((unused)) int mz_wiz_neutral(const MzWiz*w,const uint8_t*report){
 for(int i=0;i<w->len;i++){
  int d=(int)report[i]-(int)w->baseline[i];
  /* Only a byte centred like an axis may jitter; a button byte that
   * changed by 1 is a pressed low bit, not noise. */
  int axis_like=w->baseline[i]>=96&&w->baseline[i]<=160;
  if(axis_like?(d<-12||d>12):d!=0)return 0;
 }
 return 1;
}
static __attribute__((unused)) int mz_wiz_reject(MzWiz*w,int error){
 w->last_error=error;w->phase=0;w->cand_count=0;
 return -1;
}
static __attribute__((unused)) int mz_wiz_advance(MzWiz*w){
 w->step++;w->phase=0;w->cand_count=0;w->last_error=MZ_WIZ_OK;
 return 1;
}
/* Extract one button/hat candidate. Returns 1 candidate, 0 still
 * neutral, -1 rejected (last_error set). */
static __attribute__((unused)) int mz_wiz_button_candidate(MzWiz*w,const uint8_t*report,
                                   int*offset,uint8_t*mask,
                                   uint8_t*press,int*hat){
 int changed=-1,changed_count=0,on_bits=0,on_offset=-1;
 uint8_t on_mask=0;
 for(int i=0;i<w->len;i++){
  if(report[i]==w->baseline[i])continue;
  int d=(int)report[i]-(int)w->baseline[i];
  int axis_like=w->baseline[i]>=96&&w->baseline[i]<=160;
  if(axis_like&&d>=-8&&d<=8)continue; /* analog jitter, not a button */
  changed=i;changed_count++;
  uint8_t on=(uint8_t)(report[i]&~w->baseline[i]);
  for(int b=0;b<8;b++)if(on&(1u<<b)){on_bits++;on_offset=i;on_mask=(uint8_t)(1u<<b);}
 }
 if(!changed_count)return 0;
 *hat=0;
 if(on_bits==1&&changed_count==1&&
    (uint8_t)(report[changed]&~w->baseline[changed])==
    (uint8_t)(report[changed]^w->baseline[changed])){
  *offset=on_offset;*mask=on_mask;*press=report[changed];
  return 1;
 }
 /* Hat: one byte, change confined to one nibble, D-pad steps only. */
 if(w->step>=MZ_WIZ_UP&&w->step<=MZ_WIZ_LEFT&&changed_count==1){
  uint8_t diff=(uint8_t)(report[changed]^w->baseline[changed]);
  uint8_t nibble=(diff&0x0f)&&!(diff&0xf0)?0x0f:
                 (diff&0xf0)&&!(diff&0x0f)?0xf0:0;
  if(nibble){
   *offset=changed;*mask=(uint8_t)(report[changed]&nibble);
   *press=*mask;*hat=1;
   return 1;
  }
 }
 return mz_wiz_reject(w,MZ_WIZ_ERR_AMBIGUOUS);
}
static __attribute__((unused)) int mz_wiz_axis_candidate(MzWiz*w,const uint8_t*report,int*offset){
 int best=-1,best_delta=0,strong=0;
 for(int i=0;i<w->len;i++){
  int d=(int)report[i]-(int)w->baseline[i];
  if(d>=32||d<=-32){strong++;if(d>best_delta||d<-best_delta){
   best=i;best_delta=d;}}
 }
 if(!strong)return 0;
 if(strong>1)return mz_wiz_reject(w,MZ_WIZ_ERR_AMBIGUOUS);
 if(w->baseline[best]<96||w->baseline[best]>160)
  return mz_wiz_reject(w,MZ_WIZ_ERR_CENTER);
 if(best_delta<0)return mz_wiz_reject(w,MZ_WIZ_ERR_INVERTED);
 *offset=best;
 return 1;
}
/* Feed one raw report. 1 = step captured and advanced, 0 = waiting
 * (release/press/confirmation), -1 = rejected, retry the same step.
 * A candidate must repeat in 2 consecutive reports before it counts,
 * so a single noisy report never becomes a profile entry. */
static __attribute__((unused)) int mz_wiz_feed(MzWiz*w,const uint8_t*report,int len){
 if(!w||!report)return -1;
 if(w->step==MZ_WIZ_BASELINE||w->step>=MZ_WIZ_DONE){
  w->last_error=MZ_WIZ_ERR_NO_BASELINE;return -1;
 }
 if(len!=w->len)return mz_wiz_reject(w,MZ_WIZ_ERR_LEN);
 if(w->phase==0){
  if(mz_wiz_neutral(w,report)){w->phase=1;w->cand_count=0;}
  return 0;
 }
 int offset=-1,hat=0;uint8_t mask=0,press=0;int got;
 if(mz_wiz_is_axis_step(w->step))
  got=mz_wiz_axis_candidate(w,report,&offset);
 else
  got=mz_wiz_button_candidate(w,report,&offset,&mask,&press,&hat);
 if(got<=0){if(got==0)w->cand_count=0;return got;}
 if(w->cand_count&&w->cand_offset==offset&&w->cand_mask==mask&&
    w->cand_press==press)
  w->cand_count++;
 else{
  w->cand_offset=offset;w->cand_mask=mask;w->cand_press=press;
  w->cand_count=1;
  return 0;
 }
 if(w->cand_count<2)return 0;
 if(mz_wiz_is_axis_step(w->step)){
  int axis=w->step-MZ_WIZ_STICKX;
  for(int i=0;i<MZ_WIZ_AXES;i++)
   if(i!=axis&&w->axis_captured[i]&&w->axis_offset[i]==offset)
    return mz_wiz_reject(w,MZ_WIZ_ERR_DUPLICATE);
  w->axis_offset[axis]=(int8_t)offset;w->axis_captured[axis]=1;
  return mz_wiz_advance(w);
 }
 int idx=w->step-MZ_WIZ_A;
 for(int i=0;i<MZ_WIZ_BUTTONS;i++){
  if(i==idx||!w->button[i].captured)continue;
  if(w->button[i].offset!=offset)continue;
  if(hat&&w->button[i].hat){
   if(w->button[i].press_val==press)
    return mz_wiz_reject(w,MZ_WIZ_ERR_DUPLICATE);
  }else if(!hat&&!w->button[i].hat&&w->button[i].mask==mask)
   return mz_wiz_reject(w,MZ_WIZ_ERR_DUPLICATE);
 }
 w->button[idx].offset=(int8_t)offset;
 w->button[idx].mask=mask;w->button[idx].press_val=press;
 w->button[idx].hat=hat;w->button[idx].captured=1;
 return mz_wiz_advance(w);
}
static __attribute__((unused)) int mz_wiz_skip(MzWiz*w){
 if(!w||w->step<=MZ_WIZ_BASELINE||w->step>=MZ_WIZ_DONE)return 0;
 return mz_wiz_advance(w);
}
static __attribute__((unused)) int mz_wiz_back(MzWiz*w){
 if(!w||w->step<=MZ_WIZ_A)return 0;
 if(w->step>MZ_WIZ_DONE)w->step=MZ_WIZ_DONE;
 w->step--;
 if(mz_wiz_is_axis_step(w->step)){
  int axis=w->step-MZ_WIZ_STICKX;
  w->axis_captured[axis]=0;w->axis_offset[axis]=-1;
 }else if(w->step>=MZ_WIZ_A){
  int idx=w->step-MZ_WIZ_A;
  memset(&w->button[idx],0,sizeof(w->button[idx]));
  w->button[idx].offset=-1;
 }
 w->phase=0;w->cand_count=0;w->last_error=MZ_WIZ_OK;
 return 1;
}
/* 0 = individual D-pad bits (or no D-pad), 1 = standard hat,
 * -1 = partial/non-standard hat that must not be saved as DPAD=1. */
static __attribute__((unused)) int mz_wiz_dpad_mode(const MzWiz*w){
 int hat=0,individual=0,captured=0;
 for(int i=MZ_WIZ_UP-MZ_WIZ_A;i<=MZ_WIZ_LEFT-MZ_WIZ_A;i++){
  if(!w->button[i].captured)continue;
  captured++;
  if(w->button[i].hat)hat++;else individual++;
 }
 if(!hat)return 0;
 if(individual||captured<4)return -1;
 int offset=w->button[MZ_WIZ_UP-MZ_WIZ_A].offset;
 for(int i=MZ_WIZ_UP-MZ_WIZ_A;i<=MZ_WIZ_LEFT-MZ_WIZ_A;i++)
  if(w->button[i].offset!=offset)return -1;
 /* Standard 8-way pattern in nibble units: R=U+2, D=U+4, L=U+6. */
 unsigned up=w->button[MZ_WIZ_UP-MZ_WIZ_A].press_val;
 unsigned right=w->button[MZ_WIZ_RIGHT-MZ_WIZ_A].press_val;
 unsigned down=w->button[MZ_WIZ_DOWN-MZ_WIZ_A].press_val;
 unsigned left=w->button[MZ_WIZ_LEFT-MZ_WIZ_A].press_val;
 unsigned unit=(up|right|down|left)&0xf0?16u:1u;
 if(((right/unit-up/unit)&7u)!=2u)return -1;
 if(((down/unit-up/unit)&7u)!=4u)return -1;
 if(((left/unit-up/unit)&7u)!=6u)return -1;
 return 1;
}
static __attribute__((unused)) int mz_wiz_can_save(const MzWiz*w){
 if(!w||!w->vid||!w->pid)return 0;
 if(!w->button[0].captured||!w->button[1].captured)return 0;
 int buttons=0;
 for(int i=0;i<MZ_WIZ_BUTTONS;i++)if(w->button[i].captured)buttons++;
 if(buttons<4)return 0; /* loader requires got>=4 */
 return mz_wiz_dpad_mode(w)>=0;
}
static __attribute__((unused)) int mz_wiz_append(char*buf,size_t cap,size_t*used,const char*text){
 size_t n=strlen(text);
 if(*used+n>=cap)return 0;
 memcpy(buf+*used,text,n+1);*used+=n;
 return 1;
}
/* Serialize exactly the dialect mh_load_profile parses. Returns the
 * byte length, or 0 without writing a partial profile claim. */
static __attribute__((unused)) int mz_wiz_serialize(const MzWiz*w,char*buf,size_t cap){
 if(!buf||cap<256||!mz_wiz_can_save(w))return 0;
 static const char*keys[MZ_WIZ_BUTTONS]={
  "A","B","X","Y","L","R","Z","S","Power","Up","Right","Down","Left"
 };
 static const char*axis_keys[MZ_WIZ_AXES]={
  "StickX","StickY","CStickX","CStickY"
 };
 int mode=mz_wiz_dpad_mode(w);
 char line[192];size_t used=0;buf[0]=0;
 snprintf(line,sizeof(line),
  "# MaizoWii perfil HID assistido (IN-14). Editar a mao: offset decimal, mascara hex.\n"
  "VID=%04X\nPID=%04X\nMultiIn=00\nDPAD=%d\n",w->vid,w->pid,mode);
 if(!mz_wiz_append(buf,cap,&used,line))return 0;
 for(int i=0;i<MZ_WIZ_BUTTONS;i++){
  if(!w->button[i].captured)continue;
  snprintf(line,sizeof(line),"%s=%d,%02X\n",keys[i],
           w->button[i].offset,w->button[i].mask);
  if(!mz_wiz_append(buf,cap,&used,line))return 0;
 }
 if(mode==1){
  /* Diagonals derived from the standard hat pattern only. */
  unsigned up=w->button[MZ_WIZ_UP-MZ_WIZ_A].press_val;
  unsigned unit=(up&0xf0)?16u:1u;
  int offset=w->button[MZ_WIZ_UP-MZ_WIZ_A].offset;
  static const char*diag[4]={"RightUp","DownRight","DownLeft","UpLeft"};
  for(int i=0;i<4;i++){
   unsigned value=((up/unit+(unsigned)(2*i+1))&7u)*unit;
   snprintf(line,sizeof(line),"%s=%d,%02X\n",diag[i],offset,value);
   if(!mz_wiz_append(buf,cap,&used,line))return 0;
  }
 }
 for(int i=0;i<MZ_WIZ_AXES;i++){
  if(!w->axis_captured[i])continue;
  /* Loader: axis offset hex, deadzone hex after 1st comma only when a
   * 2nd comma exists -- hence the trailing ,00. */
  snprintf(line,sizeof(line),"%s=%X,10,00\n",axis_keys[i],
           (unsigned)w->axis_offset[i]);
  if(!mz_wiz_append(buf,cap,&used,line))return 0;
 }
 return (int)used;
}
/* Re-parse a serialized profile with the loader's semantics before it
 * is written to FAT: VID/PID must match, A/B present, >=4 entries,
 * offsets <64, masks <=0xFF, DPAD=1 needs all 8 directions on one
 * byte. This is a guard against saving a profile the loader rejects. */
static __attribute__((unused)) int mz_wiz_validate_ini(const char*text,uint16_t vid,uint16_t pid){
 if(!text||!vid||!pid)return 0;
 static const char*button_keys[]={
  "A","B","X","Y","L","R","Z","S","Power","Up","Right","Down","Left",
  "RightUp","DownRight","DownLeft","UpLeft"
 };
 static const char*axis_keys[]={"StickX","StickY","CStickX","CStickY"};
 int got_vid=0,got_pid=0,got=0,have_a=0,have_b=0,dpad=-1,dirs=0,dir_offset=-1;
 const char*p=text;
 while(*p){
  char line[128];size_t n=0;
  while(p[n]&&p[n]!='\n'&&n<sizeof(line)-1){line[n]=p[n];n++;}
  if(p[n]&&p[n]!='\n')return 0; /* overlong line */
  line[n]=0;p+=n+(p[n]=='\n');
  char*eq=strchr(line,'=');
  if(!eq||line[0]=='#')continue;
  *eq++=0;
  if(!strcmp(line,"VID")){
   if((unsigned)strtoul(eq,NULL,16)!=vid)return 0;
   got_vid=1;continue;
  }
  if(!strcmp(line,"PID")){
   if((unsigned)strtoul(eq,NULL,16)!=pid)return 0;
   got_pid=1;continue;
  }
  if(!strcmp(line,"DPAD")){dpad=atoi(eq);continue;}
  if(!strcmp(line,"MultiIn"))continue;
  int handled=0;
  for(unsigned i=0;i<sizeof(axis_keys)/sizeof(axis_keys[0]);i++)
   if(!strcmp(line,axis_keys[i])){
    if(strtoul(eq,NULL,16)>=64)return 0;
    handled=1;break;
   }
  if(handled)continue;
  for(unsigned i=0;i<sizeof(button_keys)/sizeof(button_keys[0]);i++){
   if(strcmp(line,button_keys[i]))continue;
   char*comma=strchr(eq,',');
   if(!comma)return 0;
   int offset=atoi(eq);
   unsigned long mask=strtoul(comma+1,NULL,16);
   if(offset<0||offset>=64||mask>255)return 0;
   got++;handled=1;
   if(i==0)have_a=1;
   if(i==1)have_b=1;
   if(i>=9){dirs++;if(dir_offset<0)dir_offset=offset;
            else if(dir_offset!=offset&&dpad==1)return 0;}
   break;
  }
  if(!handled)return 0; /* unknown key: not our dialect */
 }
 if(!got_vid||!got_pid||!have_a||!have_b||got<4)return 0;
 if(dpad==1&&dirs<8)return 0;
 if(dpad<0||dpad>1)return 0;
 return 1;
}
#endif
