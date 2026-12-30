/* ES-09 launch watchdog / recovery. See include/launch_watchdog.h. */
#include "launch_watchdog.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static void copy_clean(char *dst,size_t cap,const char *src){
 size_t n=0;
 if(!dst||!cap)return;
 if(src)for(const char *p=src;*p&&n+1<cap;p++){
  unsigned char c=(unsigned char)*p;
  dst[n++]=(c<32||c==127)?' ':(char)c;
 }
 dst[n]=0;
 while(n&&dst[n-1]==' ')dst[--n]=0;
}
void mz_wd_arm(MzWatchdog *w,uint32_t now_ms,uint32_t timeout_ms,
               int system,const char *game,const char *module){
 if(!w)return;
 memset(w,0,sizeof(*w));
 w->stage=MZ_WD_ARMED;w->system=system;
 w->started_ms=now_ms;w->last_checkpoint_ms=now_ms;
 w->timeout_ms=timeout_ms?timeout_ms:30000u;
 w->deadline_ms=now_ms+w->timeout_ms;
 copy_clean(w->game,sizeof(w->game),game);
 copy_clean(w->module,sizeof(w->module),module);
}
static int expired(const MzWatchdog *w,uint32_t now_ms){
 /* Signed delta: correct across u32 wrap for timeouts < 2^31 ms. */
 return (int32_t)(now_ms-w->deadline_ms)>0;
}
int mz_wd_checkpoint(MzWatchdog *w,int stage,uint32_t now_ms){
 if(!w)return 0;
 if(w->stage==MZ_WD_FAILED||w->stage==MZ_WD_TIMEOUT)return 0;
 if(expired(w,now_ms)){
  w->stage=MZ_WD_TIMEOUT;
  snprintf(w->error,sizeof(w->error),
           "TEMPO ESGOTADO NA ETAPA %s",mz_wd_stage_text(stage));
  return 0;
 }
 w->stage=stage;w->last_checkpoint_ms=now_ms;
 return 1;
}
void mz_wd_fail(MzWatchdog *w,const char *error){
 if(!w)return;
 w->stage=MZ_WD_FAILED;
 copy_clean(w->error,sizeof(w->error),error?error:"FALHA DESCONHECIDA");
}
int mz_wd_tick(MzWatchdog *w,uint32_t now_ms){
 if(!w)return MZ_WD_ACT_NONE;
 if(w->stage==MZ_WD_FAILED)return MZ_WD_ACT_RETURN_INFO;
 if(w->stage==MZ_WD_TIMEOUT)return MZ_WD_ACT_SHOW_RECOVERY;
 if(w->stage==MZ_WD_IDLE||w->stage==MZ_WD_DONE)return MZ_WD_ACT_NONE;
 if(expired(w,now_ms)){
  w->stage=MZ_WD_TIMEOUT;
  if(!w->error[0])
   snprintf(w->error,sizeof(w->error),
            "TEMPO ESGOTADO NA ETAPA %s",mz_wd_stage_text(w->stage));
  return MZ_WD_ACT_SHOW_RECOVERY;
 }
 return MZ_WD_ACT_NONE;
}
const char *mz_wd_stage_text(int stage){
 switch(stage){
 case MZ_WD_ARMED:return "PREPARANDO";
 case MZ_WD_READ_DOL:return "LENDO O MODULO";
 case MZ_WD_VALIDATE:return "VALIDANDO O MODULO";
 case MZ_WD_WRITE_RECORD:return "GRAVANDO REGISTRO";
 case MZ_WD_HANDOFF:return "ENTREGANDO AO MODULO";
 case MZ_WD_DONE:return "CONCLUIDO";
 case MZ_WD_FAILED:return "FALHOU";
 case MZ_WD_TIMEOUT:return "TEMPO ESGOTADO";
 default:return "INATIVO";
 }
}
void mz_wd_recovery_text(const MzWatchdog *w,char *buf,size_t cap){
 if(!buf||!cap)return;
 if(!w){snprintf(buf,cap,"FALHA NA INICIALIZACAO. APERTE A OU B PARA VOLTAR.");return;}
 /* Info page wraps 3 lines of ~68 chars: keep the whole message
  * inside that, module + cause + way back, in that order. */
 snprintf(buf,cap,
  "%s NAO ABRIU (%s). VOCE VOLTOU AO MAIZO: APERTE A OU B, "
  "TENTE OUTRO JOGO/MODULO OU REINDEXE. SE TRAVAR DE NOVO, "
  "USE HOME/RESET, NAO DESLIGUE NA TOMADA.",
  w->module[0]?w->module:"MODULO",
  w->error[0]?w->error:mz_wd_stage_text(w->stage));
}
int mz_wd_breadcrumb_format(const MzWatchdog *w,char *buf,size_t cap){
 if(!w||!buf||cap<64)return 0;
 char game[112],module[64];
 copy_clean(game,sizeof(game),w->game);
 copy_clean(module,sizeof(module),w->module);
 int n=snprintf(buf,cap,
  "MAIZO-LAUNCH-PENDING/1\nsystem=%d\nstage=%d\nmodule=%s\ngame=%s\n",
  w->system,w->stage,module,game);
 return n>0&&(size_t)n<cap;
}
int mz_wd_breadcrumb_parse(const char *text,size_t len,MzWatchdog *out){
 if(!text||!out||len<24||len>4096)return 0;
 static const char magic[]="MAIZO-LAUNCH-PENDING/1\n";
 if(len<sizeof(magic)-1||memcmp(text,magic,sizeof(magic)-1))return 0;
 memset(out,0,sizeof(*out));
 out->stage=MZ_WD_HANDOFF;out->system=-1;
 size_t pos=sizeof(magic)-1;
 while(pos<len){
  size_t end=pos;
  while(end<len&&text[end]!='\n')end++;
  size_t n=end-pos;
  if(n&&text[pos+n-1]=='\r')n--;
  if(n>200)return 0;
  char line[201];memcpy(line,text+pos,n);line[n]=0;
  pos=end+1;
  if(!strncmp(line,"system=",7))out->system=atoi(line+7);
  else if(!strncmp(line,"stage=",6))out->stage=atoi(line+6);
  else if(!strncmp(line,"module=",7))
   copy_clean(out->module,sizeof(out->module),line+7);
  else if(!strncmp(line,"game=",5))
   copy_clean(out->game,sizeof(out->game),line+5);
 }
 if(out->system<0||out->system>8)return 0;
 if(out->stage<MZ_WD_ARMED||out->stage>MZ_WD_HANDOFF)return 0;
 return 1;
}
int mz_wd_boot_decision(int breadcrumb_present,int breadcrumb_parsed){
 return breadcrumb_present&&breadcrumb_parsed?
  MZ_WD_BOOT_SHOW_NOTICE:MZ_WD_BOOT_CLEAR_SILENT;
}
