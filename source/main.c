#include "app.h"
#include "nav.h"
#include "cover_download.h"
#include "video_sw.h"
#include "i18n.h"
#include "notice.h"
#include "gc_saves.h"
#include <gccore.h>
#include <fat.h>
#include <ogc/disc_io.h>
#include <ogc/usbstorage.h>
#include <sdcard/wiisd_io.h>
#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static Library library_state;
static Config config;
static State state;
/* AC-08/AC-11: one entry point for notices. Every notice lands in
 * the persisted history, raises the visual feedback pill and plays
 * its sound (when enabled): at least two channels, always. */
static void notify(int kind,const char*text){
 mz_notice_push(&state.notices,kind,text,(unsigned)state.frame);
 state.feedback_kind=kind;
 state.feedback_active=1;
 state.feedback_frame=(unsigned)state.frame;
 mz_text_truncate(text,state.feedback_text,sizeof(state.feedback_text),24);
 notices_save(&state.notices);
 MzFeedback plan=mz_feedback_plan(kind,
  config.ui_sounds&&config.ui_sound_volume,config.reduce_motion>0);
 ui_sfx_event(&config,(UiSfxEvent)plan.sfx);
}
static void show_notice(int kind,const char*text,Page back){
 snprintf(state.info,sizeof(state.info),"%s",text);
 state.info_return=back;state.page=PAGE_INFO;
 notify(kind,text);
}
/* AC-09: display the plain-language version; raw detail stays in
 * the diagnostic log for support. */
static void show_plain_error(const char*raw,Page back){
 char plain[256];
 mz_error_text((int)config.language,mz_error_classify(raw),NULL,
               plain,sizeof(plain));
 show_notice(MZ_NOTICE_ERROR,plain,back);
}
static void force_safe_vi(void){
 config.video_backend=0;
 maizo_video_backend_select(0);
 if(!config_save(&config))
  show_notice(MZ_NOTICE_WARNING,
   "VI seguro ativado, mas não foi possível salvar. Confira o USB ou SD.",
   PAGE_HOME);
 else
  show_notice(MZ_NOTICE_WARNING,
   "Modo seguro ativado: vídeo VI. Você pode continuar usando normalmente.",
   PAGE_HOME);
}
void frontend_release_resources(void){
 maizo_cover_download_cancel();
 library_end(&library_state);
 cover_reset();
 ui_shutdown();
}
/* Mount both devices like a standalone homebrew, not by relying on the
 * previous channel's libfat state. In particular, fatInitDefault() may report
 * overall success after SD mount while USB is absent. The previously used
 * stat("usb:/") test can also reject a valid FAT root on some devoptabs. */
static int media_ready=0,storage_usb=0,storage_sd=0;
static int storage_root(const char *path){
 DIR *d=opendir(path);
 if(!d)return 0;
 closedir(d);
 return 1;
}
/* Priiloader autoboot reaches the DOL before Priiloader's interactive
 * InitMounts(). Do not depend on the menu having warmed up USB, and do not
 * make fatInitDefault() race the explicit mass-storage interface.
 * USB and SD are independent: a working SD must never conceal failed USB.
 */
static int mount_storage(int initial){
 int usb=storage_root("usb:/"),sd=storage_root("sd:/");
 if(!sd){
  if(initial)ui_boot_message("SD: INICIALIZANDO...");
  for(int n=0;n<(initial?3:1)&&!sd;n++){
   int started=__io_wiisd.startup();
   int present=started&&__io_wiisd.isInserted();
   if(present&&fatMountSimple("sd",&__io_wiisd)){
    sd=storage_root("sd:/");
    if(!sd)fatUnmount("sd");
   }
   if(!sd&&initial)usleep(120000);
  }
 }
 if(!usb){
  const int tries=initial?12:2;
  for(int n=0;n<tries&&!usb;n++){
   /* A visible stage identifies whether IOS USB enumeration itself hangs.
    * This does not pretend that a synchronous libogc call is cancellable. */
   if(initial)ui_boot_message(n==0?"USB: INICIALIZANDO...":"USB: NOVA TENTATIVA...");
   const int started=__io_usbstorage.startup();
   const int present=started&&__io_usbstorage.isInserted();
   if(present&&fatMountSimple("usb",&__io_usbstorage)){
    usb=storage_root("usb:/");
    if(!usb)fatUnmount("usb");
   }
   if(!usb){
    if(started)__io_usbstorage.shutdown();
    if(initial)usleep(350000);
   }
  }
 }
 storage_usb=usb;storage_sd=sd;media_ready=usb||sd;
 return media_ready;
}
/* Forwarder -> DOL handoff: recover FAT mounts after cold boot. */
/* Hotplug is bidirectional. An already-mounted devoptab may keep
 * returning an open root DIR after physical removal; query the backing
 * DISC_INTERFACE before deciding that a filesystem is still present.
 * On detach unmount the stale FAT volume, shut down USB IOS state, and
 * remount on later polls. This also works after Priiloader cold autoboot
 * because no HBC/Priiloader mount state is required. */
static void retry_missing_storage(void){
 if(state.frame==0 || (state.frame%120)!=0)return;
 int old_usb=storage_usb,old_sd=storage_sd;
 const int lost_usb=storage_usb&&!__io_usbstorage.isInserted();
 const int lost_sd=storage_sd&&!__io_wiisd.isInserted();
 if(lost_usb||lost_sd){
  /* Close scanner handles before invalidating their underlying FAT mounts. */
  library_end(&library_state);
  maizo_cover_download_cancel();
  if(lost_usb){
   fatUnmount("usb");
   __io_usbstorage.shutdown();
   storage_usb=0;
  }
  if(lost_sd){
   fatUnmount("sd");
   __io_wiisd.shutdown();
   storage_sd=0;
  }
 }
 /* Reinitialize both independently. A fresh USB device needs a new
  * startup + isInserted + fatMountSimple, not the stale root cache. */
 mount_storage(0);
 state.storage_usb=storage_usb;state.storage_sd=storage_sd;
 notices_load(&state.notices); /* AC-11 history across boots */
 if(old_usb!=storage_usb||old_sd!=storage_sd||lost_usb||lost_sd){
  input_storage_ready(media_ready);
  module_refresh_available();
  cover_reset();
  if(media_ready)library_begin(&library_state);
  else library_end(&library_state);
  state.selected=state.scroll=0;
 }
}
/* Global search (PS5/Xbox): SYSTEM_COUNT wildcard across systems. */
static System scope_system(void){return state.search_global?SYSTEM_COUNT:state.system;}
static int total(void){return library_total(&library_state,scope_system(),state.search,state.favorites);}
static int visible_idx(int pos){return library_visible(&library_state,scope_system(),state.search,state.favorites,pos);}
static void inspect_cover_library(void){
 state.covers_lock_state=
  state.covers_single>=0&&state.covers_single<library_state.count?
  cover_locked(&library_state.games[state.covers_single]):-1;
 memset(state.covers_total,0,sizeof(state.covers_total));
 memset(state.covers_ready,0,sizeof(state.covers_ready));
 for(int n=0;n<library_state.count;n++){
  const Game *g=&library_state.games[n];
  if(g->system>=SYSTEM_WII&&g->system<SYSTEM_COUNT){
   int sys=(int)g->system;state.covers_total[sys]++;
   if(cover_on_disk(g))state.covers_ready[sys]++;
  }
 }
}
/* One cover file per cycle, never from ui_draw(). This is deliberate:
 * synchronous FAT access in the raster hot path caused frame stalls when
 * navigating between covers on real storage. */
static unsigned cover_cycle=0;
static const char *icon_codes[SYSTEM_COUNT]={
 "IWII","IGC2","IPS1","ISNES","INES","IGBA","IGB","IMEDIA","IHB"
};
static void prefetch_covers(void){
 if(!media_ready)return;
 unsigned round=cover_cycle++;
 if(state.page==PAGE_HOME){
  /* Xbox row shows the focused game plus the next four tiles. */
  static const int offsets[5]={0,1,2,3,4};
  unsigned system=(round/6u)%SYSTEM_COUNT;
  if(round%6u==0){
   Game icon={0};icon.system=(System)system;
   snprintf(icon.id,sizeof(icon.id),"%s",icon_codes[system]);
   cover_prefetch(&icon);
  }else{
   int count=library_total(&library_state,(System)system,"",0);
   if(count<=0)return;
   int selected=system==(unsigned)state.system?state.selected:
                state.home_selected[system];
   int pos=(selected+offsets[round%6u-1]+count)%count;
   int idx=library_visible(&library_state,(System)system,"",0,pos);
   if(idx>=0)cover_prefetch(&library_state.games[idx]);
  }
 }else if(state.page==PAGE_LIBRARY||state.page==PAGE_SEARCH){
  /* After reindex/hotplug a cover_reset clears icons too. Refill pinned
   * console artwork in small slices without blocking frame rendering. */
  if(round%9==0){
   /* Both home portraits and transparent topbar sprites survive hotplug. */
   unsigned icon_round=round/9;
   unsigned system=icon_round%SYSTEM_COUNT;
   Game icon={0};icon.system=(System)system;
   snprintf(icon.id,sizeof(icon.id),"%s",icon_codes[system]);
   if((icon_round/SYSTEM_COUNT)&1)icon.id[0]='T';
   cover_prefetch(&icon);
   return;
  }
  int n=total();if(n<=0)return;
  static const int offsets[]={0,-1,1,-2,2,-3,3};
  static const int xbox_offsets[5]={0,1,2,3,4};
  int pos=state.selected;
  if(config.layout==0)pos=state.scroll+(int)(round%8);
  else if(config.layout==2)pos+=xbox_offsets[round%5];
  else if(config.layout==3)pos+=offsets[round%5];
  else pos+=offsets[round%7];
  if(pos<0||pos>=n)return;
  int idx=library_visible(&library_state,scope_system(),state.search,state.favorites,pos);
  if(idx>=0)cover_prefetch(&library_state.games[idx]);
 }else if(state.page==PAGE_DETAIL &&
          state.detail>=0&&state.detail<library_state.count){
  cover_prefetch(&library_state.games[state.detail]);
 }
}
static void clamp_selection(void){
 if(state.page==PAGE_DETAIL &&
    (state.detail<0||state.detail>=library_state.count))
  state.page=PAGE_LIBRARY; /* reindex/hotplug encolheu a biblioteca */
 int count=total();if(state.selected>=count)state.selected=count?count-1:0;
 if(state.selected<0)state.selected=0;
 if(state.page==PAGE_HOME||
    (state.page==PAGE_LIBRARY&&state.in_system))
  state.home_selected[state.system]=state.selected;
 state.scroll=maizo_nav_scroll(state.selected,state.scroll,count,
                                 config.layout==0?4:1,8);
}
static void change_system(int diff){
 if(state.page==PAGE_HOME)state.home_selected[state.system]=state.selected;
 int step=diff<0?-1:1;
 System next=state.system;
 for(int tries=0;tries<SYSTEM_COUNT;tries++){
  next=(System)((next+SYSTEM_COUNT+step*(tries?1:abs(diff)))%SYSTEM_COUNT);
  if(!config.hide_empty_systems||library_state.scanning)break;
  if(library_total(&library_state,next,"",0)>0)break;
  /* all empty: full cycle lands back on a valid system */
 }
 state.system=next;
 state.selected=state.page==PAGE_HOME?state.home_selected[state.system]:0;
 state.scroll=0;state.favorites=0;state.search[0]=0;state.search_global=0;
 if(state.page==PAGE_DETAIL)state.page=PAGE_LIBRARY;
 state.settings_row=0;
}
static void close_settings(void){
 state.reset_armed=0;
 if(state.settings_for_game){
  int idx=state.detail;
  int ok=idx>=0 && idx<library_state.count &&
         config_game_save(&state.game_config,&library_state.games[idx]);
  state.settings_for_game=0;
  if(ok&&idx>=0&&idx<library_state.count &&
     library_state.games[idx].system==SYSTEM_GC){
   if(!module_sync_maizogamecube(&state.game_config,&library_state.games[idx])){
    show_notice(MZ_NOTICE_WARNING,
     "Perfil salvo, mas o MaizoGameCube não gravou o /nincfg.bin. Confira o SD ou USB e inicie o jogo pelo Maizo.",
     state.settings_return);return;
   }
  }
  if(ok)state.page=state.settings_return;
  else {
   show_plain_error("FALHA AO SALVAR OPCOES DESTE JOGO",
    state.settings_return==PAGE_DETAIL?PAGE_DETAIL:PAGE_LIBRARY);
  }
 }else{
  int saved=config_save(&config);
  if(saved){
   /* MaizoGameCube uses one active nincfg.bin. Sync whenever GC context is active. */
   if((state.settings_global||state.system==SYSTEM_GC) && module_available(SYSTEM_GC)){
    if(!module_sync_maizogamecube(&config,NULL)){
     show_notice(MZ_NOTICE_WARNING,
      "Maizo salvo, mas o MaizoGameCube não gravou o /nincfg.bin. Confira o SD ou USB e inicie o jogo pelo Maizo.",
      state.settings_return);return;
    }
   }
   state.page=state.settings_return;
  }else{
   show_plain_error("NAO FOI POSSIVEL GRAVAR AJUSTES NO USB/SD",PAGE_SETTINGS);
  }
 }
}
static void apply_input_tuning(void);
static void reindex_library(void);
static void open_covers(int global);
static void show_info(const char*text,Page back);
static void show_about(Page back);
static void option_change(int dir){
 System scope=state.settings_global?SYSTEM_COUNT:state.system;
 int action=settings_action(scope,state.settings_row);
 if(action){
  if(action==7){close_settings();return;}
  if(dir<0)return; /* LEFT never triggers an action row */
  switch(action){
  case 1: /* covers (media/homebrew: honest rescan instead) */
   if(!state.settings_global&&
      (state.system==SYSTEM_MEDIA||state.system==SYSTEM_HB)){
    reindex_library();state.page=PAGE_LIBRARY;return;
   }
   open_covers(state.settings_global);return;
  case 2:state.calibration_row=0;state.page=PAGE_CALIBRATION;return;
  case 3:state.hid_row=0;state.page=PAGE_HID;return;
  case 4:reindex_library();state.page=PAGE_HOME;state.in_system=0;return;
  case 5:show_about(PAGE_SETTINGS);return;
  case 6: /* reset defaults, two-step confirm */
   if(!state.reset_armed){
    state.reset_armed=1;
    show_notice(MZ_NOTICE_WARNING,"Restaurar os padrões? Aperte A de novo nesta linha para confirmar. B cancela.",
              PAGE_SETTINGS);
    return;
   }
   state.reset_armed=0;
   config_defaults(&config);
   mz_i18n_set_lang((int)config.language);
   library_set_sort(config.sort_mode);library_resort(&library_state);
   apply_input_tuning();
   maizo_video_force_vi704(config.force_vi704);
   maizo_video_frontend_tv_select(config.tv_global);
   maizo_video_frontend_select(config.frontend_video_mode);
   maizo_video_set_calibration(0,0,100,100);
   if(!maizo_video_backend_select(config.video_backend))
    config.video_backend=0;
   if(config_save(&config))
    show_notice(MZ_NOTICE_SUCCESS,"Padrões restaurados.",PAGE_SETTINGS);
   else
    show_notice(MZ_NOTICE_WARNING,"Padrões aplicados, mas não salvos no USB ou SD.",PAGE_SETTINGS);
   return;
  }
  return;
 }
 state.reset_armed=0;
 if(state.settings_for_game && state.settings_row<2)return;
 Config*active=state.settings_for_game?&state.game_config:&config;
 if(scope==SYSTEM_COUNT&&settings_is_tv_standard(scope,state.settings_row)&&!state.settings_for_game){
  /* Delay persist until explicit A confirms the new color standard.
   * If TV loses sync, the previous encoder mode returns automatically. */
  unsigned previous=config.tv_global;
  if(!settings_change(&config,scope,state.settings_row,dir))return;
  if(!state.tv_preview_pending)state.video_previous_tv=previous;
  state.tv_preview_pending=1;
  state.video_preview_frames=600; /* ~10 seconds at 60 Hz */
  maizo_video_frontend_tv_select(config.tv_global);
  return;
 }
 if(settings_change(active,scope,state.settings_row,dir) &&
    !state.settings_for_game){
   if(scope==SYSTEM_COUNT&&state.settings_row==3){
    unsigned requested=config.video_backend;
    if(!maizo_video_backend_select(requested)){
     config.video_backend=0;
     maizo_video_backend_select(0);
     config_save(&config);
     show_plain_error("GX NAO INICIOU. VI SEGURO FOI ATIVADO.",PAGE_SETTINGS);
     return;
    }
    if(!config_save(&config)){
     config.video_backend=requested?0:1;
     maizo_video_backend_select(config.video_backend);
     show_notice(MZ_NOTICE_ERROR,
      "Não foi possível salvar o renderizador, então o valor anterior foi restaurado. Confira o USB ou SD e tente de novo.",
      PAGE_SETTINGS);
    }
    return;
   }
   if(scope==SYSTEM_COUNT && state.settings_row==2)
    maizo_video_force_vi704(config.force_vi704);
   if(scope==SYSTEM_COUNT){
    if(state.settings_row==6){
     library_set_sort(config.sort_mode);library_resort(&library_state);
     state.selected=state.scroll=0;
    }
    if(state.settings_row>=11&&state.settings_row<=13)apply_input_tuning();
   }
   if(!state.tv_preview_pending && config_save(&config) &&
      scope==SYSTEM_GC)module_sync_maizogamecube(&config,NULL);
  }
}
static void adjust_calibration(int dir){
 unsigned *p=NULL,low=0,high=100,step=1;
 switch(state.calibration_row){
 case 0:p=&config.video_x;break;
 case 1:p=&config.video_y;break;
 case 2:p=&config.video_w;low=70;high=130;break;
 case 3:p=&config.video_h;low=70;high=130;break;
 case 4:{
  unsigned next=(config.frontend_video_mode+3+(dir<0?-1:1))%3;
  if(!state.video_preview_frames)state.video_previous_mode=config.frontend_video_mode;
  if(maizo_video_frontend_select(next)){
   config.frontend_video_mode=next;state.video_preview_frames=600;
  }
  return;
 }
 case 5:config.video_x=config.video_y=50;config.video_w=config.video_h=100;break;
 default:return;
 }
 if(p){
  if(dir<0)*p=*p<=low+step?low:*p-step;
  else *p=*p>=high-step?high:*p+step;
 }
 maizo_video_set_calibration((int)config.video_x-50,(int)config.video_y-50,
                             config.video_w,config.video_h);
 config_save(&config);
}
/* Direct play from the library and details use the exact same safe path. */
static void play_game(int index,Page back){
 if(index<0||index>=library_state.count)return;
 const Game*g=&library_state.games[index];
 state.detail=index;
 /* ES-07: a blocking hostile/corrupt item never reaches launch. */
 if(g->hostile_error){
  snprintf(state.info,sizeof(state.info),
   "ARQUIVO COM ERRO (%s): NAO VOU ABRIR PARA NAO TRAVAR. "
   "APERTE A OU B PARA VOLTAR, TROQUE O ARQUIVO E REINDEXE.",
   g->description[0]?g->description:"CORROMPIDO");
  state.info_return=back;state.page=PAGE_INFO;return;
 }
 struct stat st;
 if(stat(g->path,&st)!=0 || !S_ISREG(st.st_mode)){
  show_plain_error("JOGO INDISPONIVEL. CONFIRA USB/SD E REINDEXE",back);
  return;
 }
 Config effective;config_game_load(&effective,&config,g);
 /* Loading a large DOL can take a moment on a cold USB device. Show an
  * actual stage rather than leaving the last cover frozen. */
 char stage[128];
 snprintf(stage,sizeof(stage),"ABRINDO %s... SE TRAVAR, HOME/RESET VOLTA AO MAIZO",module_name(g->system));
 ui_boot_message(stage);
 char error[160]="";
 /* A successful launch never returns (bootstub handoff), so the
  * "continue playing" history is written now and rolled back only
  * when the launch actually comes back with an error. */
 maizo_log("launch",g->path);
 recents_record(&library_state,g);
 if(!module_launch(g,&effective,error,sizeof(error))){
  maizo_log("launch-error",error);
  recents_forget(&library_state,g);
  show_plain_error(error[0]?error:"FALHA NA INICIALIZACAO DO JOGO",back);
 }
}

static void apply_input_tuning(void){
 input_set_tuning(config.input_repeat_delay,config.input_repeat_rate,
                  config.input_deadzone);
}
static void reindex_library(void){
 mount_storage(0);
 state.storage_usb=storage_usb;state.storage_sd=storage_sd;
 input_storage_ready(media_ready);
 module_refresh_available();
 cover_reset();
 if(media_ready)library_begin(&library_state);
 else library_end(&library_state);
 state.selected=state.scroll=0;
 state.search[0]=0;state.favorites=0;state.search_global=0;state.settings_for_game=0;
}
static void open_covers(int global){
 state.settings_global=global;
 if(global)state.settings_row=16;
 state.covers_row=0;
 state.covers_mask=global?0x1ffu:(1u<<state.system);
 state.covers_mode=0;
 state.covers_single=global?-1:
  visible_idx(state.selected);
 inspect_cover_library();state.page=PAGE_COVER_PICK;
}
static void show_info(const char*text,Page back){
 show_notice(MZ_NOTICE_INFO,text,back);
}
static void show_about(Page back){
 show_info("MaizoWii - frontend homebrew para Wii. "
  "Controles: Wiimote, Nunchuk, Classic, GameCube, USB HID e teclado USB. "
  "Start abre o menu de opções; Home volta para a tela inicial.",back);
}
static int current_game_index(void){
 if(state.page==PAGE_DETAIL)return state.detail;
 return visible_idx(state.selected);
}
/* GC-05: backup/restore of the emulated memory card from the GC
 * detail screen (UP = backup, DOWN twice = restore latest).
 * Paths mirror the engine: <game device>:/saves/<name>.raw;
 * backups live in <device>:/maizo/gc-saves-backup with a SHA-256
 * manifest. The core (gc_saves.c) refuses corrupt cards and never
 * overwrites a backup or the live card without a safety copy. */
static int gc_save_paths(const Game*g,char*src,size_t src_cap,
                         char*dir,size_t dir_cap,char*name,
                         size_t name_cap){
 if(!g||g->system!=SYSTEM_GC)return 0;
 if(!mz_gc_save_name(g->id,(int)state.game_config.gc_mc_multi,
                     name,name_cap))return 0;
 const char*dev=!strncmp(g->path,"sd:",3)?"sd:":"usb:";
 if(snprintf(src,src_cap,"%s/saves/%s",dev,name)>=(int)src_cap)
  return 0;
 if(snprintf(dir,dir_cap,"%s/maizo/gc-saves-backup",dev)>=
    (int)dir_cap)return 0;
 return 1;
}
static unsigned gc_backup_latest(const char*dir,const char*name,
                                 char*hash_out){
 char manifest[160];
 snprintf(manifest,sizeof(manifest),"%s/manifest.tsv",dir);
 FILE*f=fopen(manifest,"rb");
 if(!f)return 0;
 char line[512],entry[64],hash[65];
 unsigned best=0,seq=0;unsigned long long size=0;
 while(fgets(line,sizeof(line),f)){
  if(mz_gc_manifest_parse(line,entry,sizeof(entry),&seq,&size,hash)&&
     !strcmp(entry,name)&&seq>best){
   best=seq;
   if(hash_out)snprintf(hash_out,65,"%s",hash);
  }
 }
 fclose(f);
 return best;
}
static void gc_save_backup_action(void){
 const Game*g=&library_state.games[state.detail];
 char src[160],dir[128],name[32];
 if(!gc_save_paths(g,src,sizeof(src),dir,sizeof(dir),
                   name,sizeof(name))){
  show_notice(MZ_NOTICE_WARNING,
   "Save GC: sem ID do jogo, nao sei qual arquivo e o save.",
   PAGE_DETAIL);return;
 }
 const char*dev=!strncmp(g->path,"sd:",3)?"sd:":"usb:";
 char root[64];snprintf(root,sizeof(root),"%s/maizo",dev);
 mkdir(root,0777);mkdir(dir,0777);
 unsigned seq=gc_backup_latest(dir,name,NULL)+1;
 char dst[224],hash[65];unsigned long long size=0;
 /* core refuses to overwrite: skip taken sequence numbers */
 for(int tries=0;tries<64;tries++,seq++){
  char backup_name[96],candidate[224];
  if(!mz_gc_backup_name(name,seq,backup_name,sizeof(backup_name)))
   break;
  snprintf(candidate,sizeof(candidate),"%s/%s",dir,backup_name);
  struct stat st;
  if(stat(candidate,&st)!=0)break;
 }
 if(mz_gc_save_backup(src,dir,seq,dst,sizeof(dst),hash,&size)){
  char msg[224];
  snprintf(msg,sizeof(msg),
   "Backup do save GC feito: %s (%llu KB, hash conferido). "
   "BAIXO duas vezes restaura o mais recente.",
   name,size/1024);
  show_notice(MZ_NOTICE_SUCCESS,msg,PAGE_DETAIL);
 }else
  show_notice(MZ_NOTICE_ERROR,
   "Backup nao feito: save ausente ou memory card invalida/"
   "corrompida. Nada foi alterado.",PAGE_DETAIL);
}
static void gc_save_restore_action(void){
 const Game*g=&library_state.games[state.detail];
 char src[160],dir[128],name[32],hash[65]="";
 if(!gc_save_paths(g,src,sizeof(src),dir,sizeof(dir),
                   name,sizeof(name))){
  show_notice(MZ_NOTICE_WARNING,
   "Save GC: sem ID do jogo, nao sei qual arquivo e o save.",
   PAGE_DETAIL);return;
 }
 unsigned seq=gc_backup_latest(dir,name,hash);
 if(!seq){
  show_notice(MZ_NOTICE_WARNING,
   "Nenhum backup deste save ainda. CIMA faz o primeiro backup.",
   PAGE_DETAIL);return;
 }
 if(!state.gc_restore_armed){
  state.gc_restore_armed=1;
  char msg[224];
  snprintf(msg,sizeof(msg),
   "Restaurar o backup %u de %s? O save atual vira "
   ".pre-restore. Volte e aperte BAIXO de novo para confirmar.",
   seq,name);
  show_notice(MZ_NOTICE_WARNING,msg,PAGE_DETAIL);
  return;
 }
 state.gc_restore_armed=0;
 char backup_name[96],backup[224],safety[224];
 mz_gc_backup_name(name,seq,backup_name,sizeof(backup_name));
 snprintf(backup,sizeof(backup),"%s/%s",dir,backup_name);
 if(mz_gc_save_restore(backup,src,hash,safety,sizeof(safety))){
  char msg[224];
  snprintf(msg,sizeof(msg),
   "Save GC restaurado do backup %u (hash conferido). "
   "O save anterior ficou em .pre-restore.",seq);
  show_notice(MZ_NOTICE_SUCCESS,msg,PAGE_DETAIL);
 }else
  show_notice(MZ_NOTICE_ERROR,
   "Restauracao recusada: backup invalido ou hash nao confere. "
   "O save atual nao foi tocado.",PAGE_DETAIL);
}
static void toggle_favorite(int idx){
 if(idx<0||idx>=library_state.count)return;
 library_state.games[idx].favorite=!library_state.games[idx].favorite;
 if(!favorites_save(&library_state))
  show_notice(MZ_NOTICE_WARNING,"Favorito alterado, mas não salvo no USB ou SD. Confira o dispositivo e tente de novo.",state.page);
 else if(config.sort_mode==1)library_resort(&library_state);
}
static void open_menu(void){
 state.menu_return_page=state.page;
 state.menu_row=0;state.reset_armed=0;state.cache_clean_armed=0;
 state.page=PAGE_MENU;
}
/* ---- IN-08 remap capture + IN-14 HID wizard (Frente A) ---- */
static const int remap_row_action[14]={
 MZ_RA_UP,MZ_RA_DOWN,MZ_RA_LEFT,MZ_RA_RIGHT,MZ_RA_ACCEPT,MZ_RA_BACK,
 MZ_RA_SEARCH,MZ_RA_DETAIL,MZ_RA_TAB_PREV,MZ_RA_TAB_NEXT,MZ_RA_SETTINGS,
 MZ_RA_REFRESH,MZ_RA_PAGE_UP,MZ_RA_PAGE_DOWN
}; /* HOME is pinned: recovery out of any remap */
static MzRemapCapture remap_capture;
static int remap_game_valid(void){
 return state.detail>=0&&state.detail<library_state.count;
}
static void remap_load_edit(void){
 if(state.remap_scope==MZ_REMAP_SCOPE_SYSTEM){
  /* A new system layer starts from the inherited global map, so
   * capturing one button does not silently drop the global remap. */
  state.remap_edit=(config.remap_system_mask&(1u<<state.system))?
   config.remap_system[state.system]:config.remap_global;
 }else if(state.remap_scope==MZ_REMAP_SCOPE_GAME){
  if(remap_game_valid()){
   config_game_load(&state.game_config,&config,
                    &library_state.games[state.detail]);
   if(state.game_config.remap_game_set)
    state.remap_edit=state.game_config.remap_game;
   else config_remap_effective(&config,state.system,0,
                               &state.remap_edit,NULL);
  }else mz_remap_identity(&state.remap_edit);
 }else state.remap_edit=config.remap_global;
}
static int remap_persist_edit(int reset){
 if(state.remap_scope==MZ_REMAP_SCOPE_SYSTEM){
  config.remap_system[state.system]=state.remap_edit;
  if(reset)config.remap_system_mask&=~(1u<<state.system);
  else config.remap_system_mask|=1u<<state.system;
  return config_save(&config);
 }
 if(state.remap_scope==MZ_REMAP_SCOPE_GAME){
  if(!remap_game_valid())return 0;
  state.game_config.remap_game=state.remap_edit;
  state.game_config.remap_game_set=!reset;
  return config_game_save(&state.game_config,
                          &library_state.games[state.detail]);
 }
 config.remap_global=state.remap_edit;
 return config_save(&config);
}
static void open_remap(void){
 state.remap_scope=MZ_REMAP_SCOPE_GLOBAL;
 state.remap_row=0;state.remap_capturing=0;
 remap_load_edit();
 snprintf(state.remap_msg,sizeof(state.remap_msg),
  "A CAPTURA O BOTAO NOVO. HOME NUNCA MUDA (RECUPERACAO).");
 state.page=PAGE_REMAP;
}
static void open_wizard(void){
 mz_wiz_init(&state.wiz,0,0);
 state.wiz_seq=0;
 input_hid_raw_capture_arm(1);
 snprintf(state.wiz_msg,sizeof(state.wiz_msg),
  "CONECTE O CONTROLE USB. NAVEGUE COM WIIMOTE/GC/TECLADO.");
 state.page=PAGE_HID_WIZARD;
}
static void handle_remap(const Input*i){
 if(state.remap_capturing){
  int got=mz_remap_capture_step(&remap_capture,i->raw_held,
                                i->raw_pressed,600);
  if(got>=0){
   state.remap_capturing=0;
   if(mz_remap_assign_capture(&state.remap_edit,state.remap_target,got))
    snprintf(state.remap_msg,sizeof(state.remap_msg),"%s",
     remap_persist_edit(0)?"SALVO. VALE NO FRONTEND E, ONDE DECLARADO, NO MODULO.":
                           "MUDOU, MAS NAO SALVOU NO USB/SD.");
   else snprintf(state.remap_msg,sizeof(state.remap_msg),
                 "CAPTURA RECUSADA (HOME E FIXO).");
  }else if(got==-2){
   state.remap_capturing=0;
   snprintf(state.remap_msg,sizeof(state.remap_msg),"CAPTURA CANCELADA.");
  }else if(got==-3)
   snprintf(state.remap_msg,sizeof(state.remap_msg),
            "DOIS BOTOES JUNTOS: SOLTE E APERTE SO UM.");
  return;
 }
 if(i->back||i->settings){state.page=PAGE_HID;return;}
 if(i->up)state.remap_row=(state.remap_row+16)%17;
 if(i->down)state.remap_row=(state.remap_row+1)%17;
 if(state.remap_row==0&&(i->left||i->right)){
  int dir=i->left?-1:1;
  int scope=state.remap_scope+dir;
  if(scope<MZ_REMAP_SCOPE_GLOBAL)scope=MZ_REMAP_SCOPE_GAME;
  if(scope>MZ_REMAP_SCOPE_GAME)scope=MZ_REMAP_SCOPE_GLOBAL;
  state.remap_scope=scope;
  remap_load_edit();
  snprintf(state.remap_msg,sizeof(state.remap_msg),"%s",
   scope==MZ_REMAP_SCOPE_GAME&&!remap_game_valid()?
   "SEM JOGO SELECIONADO: ABRA DETALHES DE UM JOGO ANTES.":
   "ESCOPO TROCADO. A CAPTURA, B VOLTA.");
  return;
 }
 if(!i->accept)return;
 if(state.remap_row==0)return;
 if(state.remap_row==16){state.page=PAGE_HID;return;}
 if(state.remap_row==15){
  mz_remap_identity(&state.remap_edit);
  snprintf(state.remap_msg,sizeof(state.remap_msg),"%s",
   remap_persist_edit(1)?"ESCOPO RESTAURADO AO PADRAO E SALVO.":
                         "PADRAO APLICADO, MAS NAO SALVO NO USB/SD.");
  return;
 }
 state.remap_target=remap_row_action[state.remap_row-1];
 mz_remap_capture_begin(&remap_capture,state.remap_target);
 state.remap_capturing=1;
 snprintf(state.remap_msg,sizeof(state.remap_msg),
  "APERTE O BOTAO PARA %s (HOME/TEMPO CANCELA).",
  mz_remap_action_label(state.remap_target));
}
static void handle_wizard(const Input*i){
 unsigned char report[64];int len=0;unsigned vid=0,pid=0,seq=0;
 int have=input_hid_raw_snapshot(report,sizeof(report),&len,&vid,&pid,&seq);
 /* Feed the latest raw report each frame (change-only pads send
  * one report per press; confirmation counts stable frames). UI
  * commands come from another
  * controller so pressing the pad being profiled never confirms. */
 if(have){
  state.wiz_seq=seq;
  if(state.wiz.step>MZ_WIZ_BASELINE&&state.wiz.step<MZ_WIZ_DONE){
   if(vid!=state.wiz.vid||pid!=state.wiz.pid)
    snprintf(state.wiz_msg,sizeof(state.wiz_msg),
     "CONTROLE TROCOU NO MEIO: B CANCELA E RECOMECE.");
   else{
    int got=mz_wiz_feed(&state.wiz,report,len);
    if(got==1)snprintf(state.wiz_msg,sizeof(state.wiz_msg),
                       "CAPTURADO. SOLTE E SIGA O PROXIMO PASSO.");
    else if(got==-1)snprintf(state.wiz_msg,sizeof(state.wiz_msg),
                             "%s",mz_wiz_error_text(state.wiz.last_error));
   }
  }
 }
 if(i->device==3)return; /* USB HID being profiled does not drive UI */
 if(i->back){
  input_hid_raw_capture_arm(0);
  state.page=PAGE_HID;return;
 }
 if(i->left&&mz_wiz_back(&state.wiz)){
  snprintf(state.wiz_msg,sizeof(state.wiz_msg),"PASSO ANTERIOR LIMPO.");
  return;
 }
 if(i->right&&state.wiz.step>MZ_WIZ_BASELINE&&
    state.wiz.step<MZ_WIZ_DONE&&mz_wiz_skip(&state.wiz)){
  snprintf(state.wiz_msg,sizeof(state.wiz_msg),"PASSO PULADO.");
  return;
 }
 if(!i->accept)return;
 if(state.wiz.step==MZ_WIZ_BASELINE){
  if(!have||len<4){
   snprintf(state.wiz_msg,sizeof(state.wiz_msg),
    "SEM RELATORIO USB AINDA: CONECTE O CONTROLE E ESPERE.");
   return;
  }
  mz_wiz_init(&state.wiz,(uint16_t)vid,(uint16_t)pid);
  if(mz_wiz_set_baseline(&state.wiz,report,len))
   snprintf(state.wiz_msg,sizeof(state.wiz_msg),
    "NEUTRO GRAVADO %04X:%04X. APERTE A NO CONTROLE USB.",vid,pid);
  else snprintf(state.wiz_msg,sizeof(state.wiz_msg),
                "RELATORIO INVALIDO PARA BASELINE.");
  return;
 }
 if(state.wiz.step>=MZ_WIZ_DONE){
  char ini[1024],path[96]="";
  int n=mz_wiz_serialize(&state.wiz,ini,sizeof(ini));
  if(!n||!mz_wiz_validate_ini(ini,state.wiz.vid,state.wiz.pid)){
   snprintf(state.wiz_msg,sizeof(state.wiz_msg),"%s",
    mz_wiz_error_text(MZ_WIZ_ERR_TOO_FEW));
   return;
  }
  int saved=hid_profile_save(state.wiz.vid,state.wiz.pid,ini,
                             path,sizeof(path));
  input_hid_raw_capture_arm(0);
  if(saved){
   input_hid_reattach(); /* reload profile without restarting */
   char saved_msg[160];
   snprintf(saved_msg,sizeof(saved_msg),
    "Perfil salvo em %s. Reconectando o HID para usar já; se não pegar, reinicie o Maizo.",path);
   show_notice(MZ_NOTICE_SUCCESS,saved_msg,PAGE_HID);
  }else show_plain_error("NAO SALVOU O PERFIL: CONFIRA USB/SD",PAGE_HID);
 }
}
static void apply_remap_scope(void){
 if(state.page==PAGE_REMAP){input_set_remap(&state.remap_edit);return;}
 const Config*src=&config;int use_game=0;
 if((state.page==PAGE_DETAIL||state.settings_for_game)&&remap_game_valid()){
  src=&state.game_config;use_game=1;
 }
 MzRemap effective;
 config_remap_effective(src,state.system,use_game,&effective,NULL);
 input_set_remap(&effective);
}
static void handle_menu(const Input*i){
 if(i->back||i->settings){state.cache_clean_armed=0;state.page=(Page)state.menu_return_page;return;}
 if(i->up||i->down||i->page_up||i->page_down)state.cache_clean_armed=0;
 if(i->up)state.menu_row=(state.menu_row+MAIZO_MENU_COUNT-1)%MAIZO_MENU_COUNT;
 if(i->down)state.menu_row=(state.menu_row+1)%MAIZO_MENU_COUNT;
 if(i->page_up)state.menu_row=0;
 if(i->page_down)state.menu_row=MAIZO_MENU_COUNT-1;
 if(!i->accept)return;
 Page from=(Page)state.menu_return_page;
 switch(state.menu_row){
 case 0: /* general frontend options */
  state.settings_for_game=0;state.settings_global=1;
  state.settings_return=from;state.settings_row=0;
  state.page=PAGE_SETTINGS;break;
 case 1: /* per-system options */
  state.settings_for_game=0;state.settings_global=0;
  state.settings_return=from;state.settings_row=2;
  state.page=PAGE_SETTINGS;break;
 case 2:{ /* per-game options */
  int idx=current_game_index();
  if(idx<0){show_info("NENHUM JOGO SELECIONADO.",PAGE_MENU);break;}
  state.detail=idx;
  config_game_load(&state.game_config,&config,&library_state.games[idx]);
  state.settings_for_game=1;state.settings_global=0;
  state.settings_return=from;state.settings_row=2;
  state.page=PAGE_SETTINGS;break;}
 case 3:open_covers(1);break;
 case 4:
  state.settings_global=1;state.settings_return=from;
  state.calibration_row=0;state.page=PAGE_CALIBRATION;break;
 case 5:
  state.settings_global=1;state.settings_return=from;
  state.hid_row=0;state.page=PAGE_HID;break;
 case 6:reindex_library();state.page=PAGE_HOME;state.in_system=0;break;
 case 7:
  state.favorites=!state.favorites;
  state.selected=state.scroll=0;
  state.page=PAGE_LIBRARY;state.in_system=1;break;
 case 8:show_about(PAGE_MENU);break;
 case 9:{ /* CP-15: first press only reports, second confirms.
           * Nothing of the user is deleted without this step. */
  unsigned bytes=0;
  if(!state.cache_clean_armed){
   int n=cover_orphan_report(&library_state,&bytes);
   if(n<0)show_info("LIMPEZA INDISPONIVEL: BIBLIOTECA VAZIA OU AINDA INDEXANDO. AGUARDE E TENTE DE NOVO.",PAGE_MENU);
   else if(!n)show_info("NENHUM CACHE ORFAO: CAPAS E ICONES ESTAO TODOS EM USO.",PAGE_MENU);
   else{
    char msg[160];
    state.cache_clean_armed=1;
    snprintf(msg,sizeof(msg),"%d ARQUIVOS ORFAOS DE CACHE (%u KB): CAPAS DE JOGOS REMOVIDOS E DOWNLOADS .PART. APERTE A DE NOVO NESTA LINHA PARA APAGAR SO ESSES. B CANCELA.",n,bytes/1024);
    show_info(msg,PAGE_MENU);
   }
  }else{
   state.cache_clean_armed=0;
   int n=cover_orphan_clean(&library_state,&bytes);
   char msg[160];
   if(n<0)snprintf(msg,sizeof(msg),"LIMPEZA CANCELADA: BIBLIOTECA MUDOU DURANTE A CONFIRMACAO. NADA FOI APAGADO.");
   else snprintf(msg,sizeof(msg),"CACHE LIMPO: %d ARQUIVOS ORFAOS APAGADOS, %u KB LIBERADOS. JOGOS E CAPAS EM USO NAO FORAM TOCADOS.",n,bytes/1024);
   show_info(msg,PAGE_MENU);
  }
  break;}
 default:state.page=from;break;
 }
}
static void handle(const Input*i){
 if(state.page==PAGE_REMAP&&state.remap_capturing){
  handle_remap(i);return; /* HOME cancels capture, not the page */
 }
 if(state.page==PAGE_HID_WIZARD&&i->home)
  input_hid_raw_capture_arm(0);
 if(state.page==PAGE_WELCOME){
  /* First-run guide (UI-16): theme/layout/renderer rows, then continue.
   * Every controller maps to the same abstract Input, so Wiimote,
   * Classic, GameCube, USB HID and keyboard all drive this page. */
  if(i->up)state.welcome_row=(state.welcome_row+4)%5;
  if(i->down)state.welcome_row=(state.welcome_row+1)%5;
  int dir=i->left?-1:(i->right||(i->accept&&state.welcome_row<4))?1:0;
  if(dir){
   if(state.welcome_row==0){
    config.language=(unsigned)mz_lang_cycle((int)config.language,dir);
    mz_i18n_set_lang((int)config.language);
   }
   else if(state.welcome_row==1)config.theme=(config.theme+6+dir)%6;
   else if(state.welcome_row==2)config.layout=(config.layout+4+dir)%4;
   else if(state.welcome_row==3){
    unsigned want=config.video_backend?0:1;
    if(maizo_video_backend_select(want))config.video_backend=want;
    else{config.video_backend=0;maizo_video_backend_select(0);}
   }
  }
  /* B/Start never save-and-exit from an option row (accidental
   * press); they jump focus to CONTINUAR, A there confirms. */
  if((i->back||i->settings)&&state.welcome_row<4)state.welcome_row=4;
  else if(i->accept&&state.welcome_row==4){
   if(!config_save(&config))
    show_plain_error("FALHA AO SALVAR AJUSTES NO USB/SD",PAGE_HOME);
   else state.page=PAGE_HOME;
  }
  return;
 }
 if(state.page==PAGE_MENU){handle_menu(i);return;}
 if(i->home){
  if(state.page==PAGE_HOME){open_menu();return;}
  if(state.page==PAGE_SETTINGS){
   if(state.tv_preview_pending){
    config.tv_global=state.video_previous_tv;
    maizo_video_frontend_tv_select(config.tv_global);
    state.tv_preview_pending=0;state.video_preview_frames=0;
   }
   close_settings();
   if(state.page==PAGE_INFO)return; /* save error must be seen */
  }
  if(state.page==PAGE_CALIBRATION){
   if(state.video_preview_frames>0){
    maizo_video_frontend_select(state.video_previous_mode);
    config.frontend_video_mode=state.video_previous_mode;
    state.video_preview_frames=0;
   }
   config_save(&config);
  }
  if(state.page==PAGE_COVERS)maizo_cover_download_cancel();
  state.page=PAGE_HOME;state.in_system=0;state.home_row=0;
  state.search[0]=0;state.favorites=0;state.search_global=0;
  state.selected=state.home_selected[state.system];
  return;
 }
 if(state.page==PAGE_CALIBRATION){
  if(i->up&&state.calibration_row>0)state.calibration_row--;
  if(i->down&&state.calibration_row<6)state.calibration_row++;
  if(i->left)adjust_calibration(-1);
  if(i->right||i->accept){
   if(state.calibration_row==4 && state.video_preview_frames>0){
    state.video_preview_frames=0;config_save(&config);
   }else if(state.calibration_row==6){
    state.video_preview_frames=0;config_save(&config);if(state.settings_global)state.settings_row=17;state.page=PAGE_SETTINGS;
   }else adjust_calibration(1);
  }
  if(i->back){
   if(state.video_preview_frames>0){
    maizo_video_frontend_select(state.video_previous_mode);
    config.frontend_video_mode=state.video_previous_mode;
    state.video_preview_frames=0;
   }
   config_save(&config);state.page=PAGE_SETTINGS;
  }
  return;
 }
 if(state.page==PAGE_HID){
  if(i->up||i->left)state.hid_row=(state.hid_row+2)%3;
  if(i->down||i->right)state.hid_row=(state.hid_row+1)%3;
  if(i->back||i->settings){
   if(state.settings_global)state.settings_row=15;
   state.page=PAGE_SETTINGS;
  }else if(i->accept){
   if(state.hid_row==0)open_remap();
   else if(state.hid_row==1)open_wizard();
   else{
    if(state.settings_global)state.settings_row=15;
    state.page=PAGE_SETTINGS;
   }
  }
  return;
 }
 if(state.page==PAGE_REMAP){handle_remap(i);return;}
 if(state.page==PAGE_HID_WIZARD){handle_wizard(i);return;}
 if(state.page==PAGE_COVERS){
  MaizoCoverDownloadStatus d=maizo_cover_download_status();
  if(i->back||i->settings){maizo_cover_download_cancel();inspect_cover_library();state.page=PAGE_COVER_PICK;}
  else if(!d.active&&i->accept){inspect_cover_library();state.page=PAGE_COVER_PICK;}
  return;
 }
 if(state.page==PAGE_COVER_PICK){
  if(i->back||i->settings){state.page=PAGE_SETTINGS;return;}
  if(i->up&&state.covers_row>0)state.covers_row--;
  if(i->down&&state.covers_row<20)state.covers_row++;
  if(i->accept||i->left||i->right){
   int row=state.covers_row,dir=i->left?-1:1;
   if(row<9)state.covers_mask^=(1u<<row);
   else if(row==9)state.covers_mask=0x1ffu;
   else if(row==10)state.covers_mask=0;
   else if(row==11)state.covers_update=!state.covers_update;
   else if(row==12)config.cover_source=(config.cover_source+3+dir)%3;
   else if(row==13)config.cover_art=(config.cover_art+3+dir)%3;
   else if(row==14)config.cover_region=(config.cover_region+5+dir)%5;
   else if(row==15)state.covers_mode=(state.covers_mode+3+dir)%3;
   else if(row==16)config.cover_transport=(config.cover_transport+3+dir)%3;
   else if(row==17){
    cover_reset();
    show_notice(MZ_NOTICE_SUCCESS,
     "Cache de memória limpo. As capas no SD ou USB foram preservadas.",
     PAGE_COVER_PICK);
   }else if(row==18){
    int idx=state.covers_single;
    if(idx<0||idx>=library_state.count){
     show_notice(MZ_NOTICE_WARNING,
      "Abra as capas a partir de um jogo para travar a capa dele.",PAGE_COVER_PICK);
    }else if(cover_locked(&library_state.games[idx])){
     cover_lock_clear(&library_state.games[idx]);
     show_notice(MZ_NOTICE_SUCCESS,"Capa destravada: o lote pode atualizar de novo.",PAGE_COVER_PICK);
    }else{
     cover_lock_set(&library_state.games[idx],"manual");
     show_notice(MZ_NOTICE_SUCCESS,"Capa travada: download em lote não sobrescreve.",PAGE_COVER_PICK);
    }
    state.covers_lock_state=
     idx>=0&&idx<library_state.count?
     cover_locked(&library_state.games[idx]):-1;
   }else if(row==19){ /* RD-12: offline e opt-in, persistido */
    config.offline_mode=!config.offline_mode;
    show_notice(MZ_NOTICE_SUCCESS,config.offline_mode?
     "Modo offline ligado: nada sai do Wii; jogos e capas locais funcionam.":
     "Modo offline desligado: download de capas liberado.",PAGE_COVER_PICK);
   }else if(row==20){
    if(!state.covers_mask){
     show_notice(MZ_NOTICE_WARNING,"Selecione pelo menos um sistema.",PAGE_COVER_PICK);
    }else if(state.covers_mode==1&&state.covers_single>=0&&
             state.covers_single<library_state.count&&
             maizo_cover_import_local(
               &library_state.games[state.covers_single])){
     inspect_cover_library();
     show_notice(MZ_NOTICE_SUCCESS,
      "Arte local importada e travada (icon.png/poster).",PAGE_COVER_PICK);
    }else{
     maizo_cover_download_set_transport(config.cover_transport);
     maizo_cover_download_set_offline(config.offline_mode);
     maizo_cover_download_custom(&library_state,state.covers_mask,state.covers_update,
       (int)config.cover_source,(int)config.cover_art,(int)config.cover_region,
       state.covers_mode,state.covers_single);
     state.page=PAGE_COVERS;
    }
   }
   if((row>=12&&row<=14)||row==16||row==19)config_save(&config);
  }
  return;
 }
 if(state.page==PAGE_INFO){
  if(i->back)state.reset_armed=0; /* B really cancels the reset */
  if(i->back||i->accept){
   mz_notice_mark_seen(&state.notices);
   state.feedback_active=0;
   notices_save(&state.notices);
   state.page=state.info_return;
  }
  return;
 }
 if(!state.settings_for_game && !state.search_global &&
    (state.page==PAGE_LIBRARY||state.page==PAGE_SEARCH)){
  if(i->tab_prev)change_system(-1);
  if(i->tab_next)change_system(1);
 }
 if(i->favorite && state.page==PAGE_LIBRARY){
  int idx=visible_idx(state.selected);
  if(idx>=0){
   state.detail=idx;
   config_game_load(&state.game_config,&config,&library_state.games[idx]);
   state.page=PAGE_DETAIL;
  }
  return;
 }
 if(i->settings && state.page!=PAGE_SETTINGS && state.page!=PAGE_SEARCH){
  open_menu();
  return;
 }
 if(i->search && (state.page==PAGE_LIBRARY||state.page==PAGE_HOME)){state.page=PAGE_SEARCH;state.search_index=1;state.search_global=1;state.favorites=0;return;}
 if(i->refresh && state.page==PAGE_HOME){
  reindex_library();
  return;
 }
 if(state.page==PAGE_HOME){
  if(config.layout!=2){
   if(i->left)change_system(-1);
   if(i->right)change_system(1);
   if(i->up)change_system(config.layout==0?-4:-1);
   if(i->down)change_system(config.layout==0?4:1);
   if(i->accept){
    state.page=PAGE_LIBRARY;state.in_system=1;
    state.selected=state.scroll=0;
   }
   return;
  }
  /* Modern home: Xbox Series + PS5, row 0 = game shelf,
   * row 1 = focusable cards (Continuar/Favoritos/Jogos/Config).
   * DOWN enters the cards, UP returns, UP on row 0 / L/R switch
   * platform. Same abstract Input for every controller. */
  int count=library_total(&library_state,state.system,"",0);
  if(state.home_row==1){
   if(i->left)state.home_card=(state.home_card+3)%4;
   if(i->right)state.home_card=(state.home_card+1)%4;
   if(i->up)state.home_row=0;
   if(i->tab_prev)change_system(-1);
   if(i->tab_next)change_system(1);
   if(i->favorite){state.favorites=1;state.page=PAGE_LIBRARY;
    state.in_system=1;state.selected=state.scroll=0;}
   else if(i->accept){
    if(state.home_card==0){ /* Continuar jogando: newest recent */
     int best=-1;unsigned rank=0;
     for(int k=0;k<library_state.count;k++){
      const Game*g=&library_state.games[k];
      if(g->recent_rank&&(!rank||g->recent_rank<rank)){rank=g->recent_rank;best=k;}
     }
     if(best>=0)play_game(best,PAGE_HOME);
     else show_info("NENHUM JOGO RECENTE AINDA. INICIE UM JOGO DA PRATELEIRA.",PAGE_HOME);
    }else if(state.home_card==1){ /* Favoritos: card conta global,
     * entao abre global (review ECC) */
     state.favorites=1;state.search_global=1;state.search[0]=0;
     state.page=PAGE_LIBRARY;state.in_system=1;
     state.selected=state.scroll=0;
    }else if(state.home_card==2){ /* Meus jogos e apps */
     state.favorites=0;state.page=PAGE_LIBRARY;state.in_system=1;
     state.selected=state.scroll=0;
    }else open_menu(); /* Configuracoes = Guide overlay */
   }
   return;
  }
  if(i->left&&count>0)
   state.selected=(state.selected+count-1)%count;
  if(i->right&&count>0)
   state.selected=(state.selected+1)%count;
  if(i->tab_prev)change_system(-1);
  if(i->tab_next)change_system(1);
  if(i->up)change_system(-1);
  if(i->down){state.home_row=1;state.home_card=0;}
  count=library_total(&library_state,state.system,"",0);
  state.home_selected[state.system]=state.selected;
  if(i->favorite){
   /* Favorites shelf (UI-08): jump straight to the filtered library. */
   state.favorites=1;state.page=PAGE_LIBRARY;state.in_system=1;
   state.selected=state.scroll=0;
  }else if(!count&&(i->accept)){
   state.page=PAGE_LIBRARY;state.in_system=1;
   state.selected=state.home_selected[state.system];state.scroll=0;
  }else if(i->accept){
   int idx=library_visible(&library_state,state.system,"",0,state.selected);
   if(idx>=0)play_game(idx,PAGE_HOME);
   else{
    state.page=PAGE_LIBRARY;state.in_system=1;
    state.selected=state.scroll=0;
   }
  }
  return;
 }
 if(state.page==PAGE_SETTINGS){
  System scope=state.settings_global?SYSTEM_COUNT:state.system;
  if(state.settings_row<0)state.settings_row=0;
  if(state.settings_row>=settings_count(scope))
   state.settings_row=settings_count(scope)-1;
  if(state.tv_preview_pending){
   if(state.settings_global&&settings_is_tv_standard(scope,state.settings_row)&&i->accept){
    state.tv_preview_pending=0;state.video_preview_frames=0;
    if(config_save(&config)&&module_available(SYSTEM_GC))
     module_sync_maizogamecube(&config,NULL);
    return;
   }
   if(i->back||i->up||i->down||i->settings){
    /* Cancel preview without accidentally activating the next option
     * on the same controller event. Never save an unconfirmed TV mode. */
    config.tv_global=state.video_previous_tv;
    maizo_video_frontend_tv_select(config.tv_global);
    state.tv_preview_pending=0;state.video_preview_frames=0;
    return;
   }
  }
  if(i->refresh){state.hid_row=0;state.page=PAGE_HID;return;}
  if(i->settings){close_settings();return;}
  int min_row=state.settings_global?0:2;
  if(i->up&&state.settings_row>min_row){state.settings_row--;state.reset_armed=0;}
  if(i->down&&state.settings_row<settings_count(scope)-1){state.settings_row++;state.reset_armed=0;}
  if(i->page_up)state.settings_row=min_row;
  if(i->page_down)state.settings_row=settings_count(scope)-1;
  /* Per-system list hides the calibration row (it lives in general
   * options); step over it so focus never lands on a hidden row. */
  if(!state.settings_global &&
     state.settings_row==settings_count(scope)-2)
   state.settings_row+=(i->up||i->page_up?-1:1);
  if(i->left)option_change(-1);
  if(i->right)option_change(1);
  if(i->accept && !settings_is_tv_standard(scope,state.settings_row))
   option_change(1);
  /* The old A=RIGHT shortcut advanced NTSC -> PAL50, PAL60 -> PAL-M,
   * etc., exactly when the player pressed A to confirm the displayed
   * standard. A now CONFIRMS the currently displayed selection only;
   * LEFT/RIGHT alone move between TV options. */
  if(i->accept && settings_is_tv_standard(scope,state.settings_row)){
   if(state.settings_for_game){
    int idx=state.detail;
    if(idx>=0&&idx<library_state.count&&
       config_game_save(&state.game_config,&library_state.games[idx])&&
       library_state.games[idx].system==SYSTEM_GC)
     module_sync_maizogamecube(&state.game_config,&library_state.games[idx]);
   }else if(config_save(&config) && (state.settings_global||scope==SYSTEM_GC) &&
            module_available(SYSTEM_GC))
    module_sync_maizogamecube(&config,NULL);
   return;
  }
  if(i->back)close_settings();
  return;
 }
 if(state.page==PAGE_SEARCH){
  if(i->typed){
   size_t len=strlen(state.search);
   if(i->typed=='\b'){if(len)state.search[len-1]=0;}
   else if(len<sizeof(state.search)-2){
    char c=i->typed;
    if(c>='a'&&c<='z')c=(char)(c-'a'+'A');
    state.search[len]=c;state.search[len+1]=0;
   }
   state.selected=state.scroll=0;
   return;
  }
  static const char*alphabet=" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-";
  const int n=(int)strlen(alphabet);
  if(i->left)state.search_index=(state.search_index+n-1)%n;
  if(i->right)state.search_index=(state.search_index+1)%n;
  if(i->up)state.search_index=(state.search_index+n-8)%n;
  if(i->down)state.search_index=(state.search_index+8)%n;
  if(i->accept){size_t len=strlen(state.search);if(len<sizeof(state.search)-2){state.search[len]=alphabet[state.search_index];state.search[len+1]=0;state.selected=state.scroll=0;}}
  if(i->back){size_t len=strlen(state.search);if(len)state.search[len-1]=0;else{state.search_global=0;state.page=state.in_system?PAGE_LIBRARY:PAGE_HOME;}}
  if(i->settings){state.page=PAGE_LIBRARY;state.scroll=state.selected=0;}
  return;
 }
 if(state.page==PAGE_LIBRARY){
  int n=total();
  if(n>0){
   int columns=config.layout==0?4:1;
   /* Carousel moves horizontally one cover at a time, while grid/list
    * use their own navigation geometry. */
   if(config.layout==2||config.layout==3){
    if(i->left)state.selected=(state.selected+n-1)%n;
    if(i->right)state.selected=(state.selected+1)%n;
    if(i->up)state.selected=(state.selected+n-1)%n;
    if(i->down)state.selected=(state.selected+1)%n;
   }else{
    if(i->up)state.selected=maizo_nav_move(state.selected,n,columns,0,-1);
    if(i->down)state.selected=maizo_nav_move(state.selected,n,columns,0,1);
    if(i->left)state.selected=maizo_nav_move(state.selected,n,columns,1,-1);
    if(i->right)state.selected=maizo_nav_move(state.selected,n,columns,1,1);
   }
  }
  if(n>0&&(i->page_up||i->page_down)){
   int jump=config.layout==0?32:8;
   state.selected+=i->page_down?jump:-jump;
   if(state.selected<0)state.selected=0;
   if(state.selected>=n)state.selected=n-1;
  }
  clamp_selection();
  if(i->refresh){
   toggle_favorite(visible_idx(state.selected));
   clamp_selection();
   return;
  }
  if(i->accept){
   int idx=visible_idx(state.selected);
   if(idx>=0)play_game(idx,PAGE_LIBRARY);
  }
  if(i->back){
   state.page=PAGE_HOME;state.in_system=0;state.search[0]=0;state.favorites=0;state.search_global=0;state.home_row=0;
   state.selected=state.home_selected[state.system];
  }
  return;
 }
 if(state.page==PAGE_DETAIL){
  /* GC-05: UP backs up the emulated memory card, DOWN (twice)
   * restores the latest verified backup. Other keys disarm. */
  if(state.detail>=0&&state.detail<library_state.count&&
     library_state.games[state.detail].system==SYSTEM_GC&&
     (i->up||i->down)){
   if(i->up){state.gc_restore_armed=0;gc_save_backup_action();}
   else gc_save_restore_action();
   return;
  }
  if(i->back||i->left||i->right||i->accept)
   state.gc_restore_armed=0;
  if(i->back){state.page=PAGE_LIBRARY;return;}
  if(i->search||i->refresh){toggle_favorite(state.detail);return;}
  if(i->left||i->right){
   int n=total();
   if(n>0){
    int pos=0;
    for(int k=0;k<n;k++)
     if(visible_idx(k)==state.detail){pos=k;break;}
    pos=(pos+n+(i->left?-1:1))%n;
    int idx=visible_idx(pos);
    if(idx>=0){state.detail=idx;state.selected=pos;config_game_load(&state.game_config,&config,&library_state.games[idx]);}
   }
   return;
  }
  if(i->favorite && state.detail>=0 && state.detail<library_state.count){
   config_game_load(&state.game_config,&config,&library_state.games[state.detail]);
   state.settings_for_game=1;state.settings_global=0;state.settings_return=PAGE_DETAIL;
   state.settings_row=2;state.page=PAGE_SETTINGS;return;
  }
  if(i->accept)play_game(state.detail,PAGE_DETAIL);
 }
}
/* Start the software VI framebuffer first. FAT/USB HID may block:
 * a visible boot-stage label gives us a precise failure boundary. */
int main(int argc,char**argv){
 (void)argc;(void)argv;
 if(!ui_init())return 1;
 ui_boot_message("VIDEO PREPARADO");
 VIDEO_WaitVSync();
 ui_boot_message("MONTANDO DISPOSITIVOS...");
 int storage_ready=mount_storage(1);
 ui_boot_message(storage_ready?
  (storage_usb?"USB MONTADO - CARREGANDO DADOS":"SD MONTADO - CARREGANDO DADOS"):
  "ERRO USB E SD - REINSIRA, START/SELECT REVER");
 maizo_log("boot",storage_ready?(storage_usb?"usb":"sd"):"sem-storage");
 int first_run=storage_ready&&!config_has_settings();
 config_load(&config);
 int recovery=storage_ready&&config_recovery_requested();
 if(recovery){
  /* Safe video regardless of saved settings (VD-15). */
  config.video_backend=0;config.tv_global=0;config.frontend_video_mode=0;
  config.force_vi704=0;config.video_x=50;config.video_y=50;
  config.video_w=100;config.video_h=100;first_run=0;
 }
 char pending_notice[160]="";
 int has_pending=storage_ready&&
  launch_pending_notice(pending_notice,sizeof(pending_notice));
 cover_cache_migrate();
 library_set_sort(config.sort_mode);
 apply_input_tuning();
 /* GX is the default renderer. Boot stages above already ran on the safe
  * VI framebuffer, so a GX init failure here falls back to VI cleanly and
  * persists that choice instead of retrying a broken GX every boot. */
 maizo_video_force_vi704(config.force_vi704);
 maizo_video_frontend_tv_select(config.tv_global);
 maizo_video_frontend_select(config.frontend_video_mode);
 maizo_video_set_calibration((int)config.video_x-50,(int)config.video_y-50,config.video_w,config.video_h);
 int gx_fallback=config.video_backend&&!maizo_video_backend_select(1);
 if(gx_fallback){
  config.video_backend=0;
  config_save(&config);
 }
 ui_boot_message("CARREGANDO MODULOS...");
 module_refresh_available();
 int nincfg_sync_failed=media_ready&&module_available(SYSTEM_GC)&&
                        !module_sync_maizogamecube(&config,NULL);
 memset(&state,0,sizeof(state));
 state.system=SYSTEM_WII;
 state.covers_mask=0x1ffu;
 state.info_return=PAGE_HOME;
 state.settings_return=PAGE_HOME;
 state.settings_global=1;
 state.in_system=0;
 state.storage_usb=storage_usb;state.storage_sd=storage_sd;
 /* First run only (no settings.ini): guided welcome (UI-16).
  * Existing installs go straight to the Wii shelf, never interrupted. */
  state.page=first_run?PAGE_WELCOME:PAGE_HOME;
 if(nincfg_sync_failed){
  snprintf(state.info,sizeof(state.info),gx_fallback?
           "GX falhou e o VI foi ativado. O MaizoGameCube não gravou a configuração; confira o SD ou USB.":
           "Não foi possível aplicar as configurações ao MaizoGameCube. Verifique o SD ou USB.");
  state.info_return=state.page;state.page=PAGE_INFO;
 }else if(recovery){
  snprintf(state.info,sizeof(state.info),
           "Modo de recuperação: vídeo seguro VI, automático e calibração padrão. Ajuste e salve nas configurações.");
  state.info_return=state.page;state.page=PAGE_INFO;
 }else if(has_pending){
  snprintf(state.info,sizeof(state.info),"%s",pending_notice);
  state.info_return=state.page;state.page=PAGE_INFO;
 }else if(config_recovered_from_backup()){
  snprintf(state.info,sizeof(state.info),
           "Configuração recuperada do backup, pois o settings.ini estava ilegível. Confira os ajustes.");
  state.info_return=state.page;state.page=PAGE_INFO;
 }else if(gx_fallback){
  snprintf(state.info,sizeof(state.info),
           "O modo gráfico rápido não iniciou, então o modo seguro foi ativado. Você pode continuar usando normalmente.");
  state.info_return=state.page;state.page=PAGE_INFO;
  notify(MZ_NOTICE_WARNING,state.info);
 }
 ui_boot_message("VERIFICANDO LISTA DE JOGOS...");
 if(media_ready)library_begin(&library_state);
 else memset(&library_state,0,sizeof(library_state));
 ui_boot_message("CARREGANDO CAPAS...");
 /* Boot splash makes initialization explicit; dashboard shelves never wait
  * for storage during a redraw. Platform tiles are loaded once here. */
 if(media_ready){
  for(int system=0;system<SYSTEM_COUNT;system++){
   Game icon={0};icon.system=(System)system;
   snprintf(icon.id,sizeof(icon.id),"%s",icon_codes[system]);
   cover_prefetch(&icon);
   icon.id[0]='T';cover_prefetch(&icon);
  }
 }
 ui_boot_message("DETECTANDO CONTROLES...");
 input_init();
 input_storage_ready(media_ready);
 /* Show a complete home frame before the first USB HID probe. */
 ui_draw(&state,&library_state,&config,0);
 int safe_boot_checked=0;
 for(;;){
  Input in;
  apply_remap_scope();
  input_poll(&in);
  if(config.video_backend&&in.back&&in.settings){
   force_safe_vi();
   in.back=0;in.settings=0;safe_boot_checked=1;
  }
  if(!safe_boot_checked){
   safe_boot_checked=1;
   if(config.video_backend&&in.back){
    force_safe_vi();
    in.back=0;
   }
  }
  Page previous_page=state.page;
  int previous_system=(int)state.system,previous_selected=state.selected;
  int previous_settings_row=state.settings_row,previous_search_index=state.search_index;
  int previous_covers_row=state.covers_row,previous_calibration_row=state.calibration_row;
  if(in.accept||in.favorite||in.settings||in.search){
   ui_sfx_event(&config,UI_SFX_CONFIRM);
   /* AC-08 visual channel even with sound off. */
   state.feedback_kind=MZ_NOTICE_SUCCESS;state.feedback_active=1;
   state.feedback_frame=(unsigned)state.frame;
   snprintf(state.feedback_text,sizeof(state.feedback_text),"%s",
            mz_str(MZ_STR_CONFIRM));
  }else if(in.back&&state.page!=PAGE_HOME){
   ui_sfx_event(&config,UI_SFX_BACK);
   state.feedback_kind=MZ_NOTICE_BACK;state.feedback_active=1;
   state.feedback_frame=(unsigned)state.frame;
   snprintf(state.feedback_text,sizeof(state.feedback_text),"%s",
            mz_str(MZ_STR_BACK));
  }
  if(library_state.scanning&&in.back&&
     (state.page==PAGE_HOME||state.page==PAGE_LIBRARY)){
   library_cancel(&library_state);in.back=0; /* CP-07 cancelavel */
  }
  handle(&in);
  if(!in.accept&&!in.favorite&&!in.settings&&!in.search&&!in.back&&
     (in.up||in.down||in.left||in.right||in.tab_prev||in.tab_next)&&
     (previous_page==PAGE_SETTINGS||previous_page!=state.page||
      previous_system!=(int)state.system||previous_selected!=state.selected||
      previous_settings_row!=state.settings_row||
      previous_search_index!=state.search_index||
      previous_covers_row!=state.covers_row||
      previous_calibration_row!=state.calibration_row))
   ui_sfx_event(&config,UI_SFX_NAVIGATE);
  retry_missing_storage();
  if(media_ready)library_step(&library_state,10);
  clamp_selection();
  ui_draw(&state,&library_state,&config,in.hid_present);
  if(state.video_preview_frames>0 && --state.video_preview_frames==0){
   if(state.tv_preview_pending){
    config.tv_global=state.video_previous_tv;
    state.tv_preview_pending=0;
    maizo_video_frontend_tv_select(config.tv_global);
   }else{
    config.frontend_video_mode=state.video_previous_mode;
    maizo_video_frontend_select(state.video_previous_mode);
   }
  }
  if(state.page==PAGE_COVERS)maizo_cover_download_step(&library_state);
  else prefetch_covers();
  { /* AC-08: download completion is announced on every channel,
     * not only by the progress page going quiet. */
   static int download_was_active=0;
   MaizoCoverDownloadStatus dl=maizo_cover_download_status();
   if(download_was_active&&!dl.active&&dl.total>0){
    char done[160];
    if(dl.failed>0&&!dl.downloaded&&!dl.existing){
     mz_error_text((int)config.language,mz_error_classify(dl.message),
                   NULL,done,sizeof(done));
     maizo_log("download-error",dl.message);
     notify(MZ_NOTICE_ERROR,done);
    }else{
     snprintf(done,sizeof(done),"%s: %d novas, %d já existiam, %d falhas.",
              mz_str(MZ_STR_DOWNLOAD_DONE),dl.downloaded,dl.existing,
              dl.failed);
     notify(MZ_NOTICE_DOWNLOAD_DONE,done);
    }
   }
   download_was_active=dl.active;
  }
  state.frame++;
 }
}
