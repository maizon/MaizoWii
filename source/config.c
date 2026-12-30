#include "app.h"
#include "game_profile.h"
#include "wii_game_options.h"
#include "i18n.h"
#include "notice.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <dirent.h>
/* Follow the default executable search order (USB first) to avoid reading
 * stale settings from an unused SD card after a USB channel launch. */
static const char*where(void){struct stat s;
 if(!stat("usb:/apps/maizo/boot.dol",&s) ||
    !stat("usb:/apps/MaizoWii/boot.dol",&s))return "usb:/maizo";
 if(!stat("sd:/apps/maizo/boot.dol",&s) ||
    !stat("sd:/apps/MaizoWii/boot.dol",&s))return "sd:/maizo";
 if(!stat("usb:/",&s))return "usb:/maizo";
 return "sd:/maizo";
}
/* Two-stage commit: preserve a working FAT file until the new one exists. */
static int commit_file(const char*tmp,const char*dest){
 if(rename(tmp,dest)==0)return 1;
 char backup[144];
 if(snprintf(backup,sizeof(backup),"%s.bak",dest)>=(int)sizeof(backup)){
  remove(tmp);return 0;
 }
 remove(backup);
 if(rename(dest,backup)!=0){remove(tmp);return 0;}
 if(rename(tmp,dest)==0){remove(backup);return 1;}
 rename(backup,dest);remove(tmp);return 0;
}
int config_has_settings(void){
 /* Split-brain guard: settings on the OTHER device still count as an
  * existing install; never greet a configured user as first-run just
  * because boot.dol was found on the opposite device. */
 static const char*paths[]={
  "usb:/maizo/settings.ini","usb:/maizo/settings.ini.bak",
  "sd:/maizo/settings.ini","sd:/maizo/settings.ini.bak"};
 struct stat st;
 for(unsigned i=0;i<sizeof(paths)/sizeof(paths[0]);i++)
  if(stat(paths[i],&st)==0)return 1;
 return 0;
}
void config_defaults(Config*c){memset(c,0,sizeof(*c));c->theme=5;c->layout=2;c->ui_sounds=1;c->video_backend=1;c->media_player=1;/* fresh install: stable sem-HID path; HID is opt-in experimental (MD-04). Existing settings.ini keeps its saved choice. */c->wii_ios=249;c->wii_usb_port=0;c->gc_memcard=1;c->gc_skip_ipl=1;c->ps1_audio=1;c->media_volume=75;c->gc_offset=20;c->media_autoboot=1;c->video_x=50;c->video_y=50;c->video_w=100;c->video_h=100;c->game_x240=c->game_x480=50;c->game_w240=c->game_w480=100;c->force_vi704=0;c->sort_mode=0;c->hide_empty_systems=0;c->input_repeat_delay=22;c->input_repeat_rate=6;c->input_deadzone=45;c->ui_sound_volume=75;for(unsigned i=0;i<MAIZO_WIIMC_OPTION_COUNT;i++)c->wiimc_opts[i]=maizo_wiimc_options[i].default_value;mz_remap_identity(&c->remap_global);mz_remap_identity(&c->remap_game);for(unsigned i=0;i<SYSTEM_COUNT;i++)mz_remap_identity(&c->remap_system[i]);}
static int recovered_from_backup=0;
int config_recovered_from_backup(void){return recovered_from_backup;}
/* Video recovery (VD-15): a recovery.txt flag in maizo/ on either
 * device forces safe video at boot, no PC editing of settings.ini. */
int config_recovery_requested(void){
 static const char*paths[]={"usb:/maizo/recovery.txt","sd:/maizo/recovery.txt"};
 struct stat st;int found=0;
 for(unsigned i=0;i<2;i++)if(stat(paths[i],&st)==0){found=1;remove(paths[i]);}
 return found;
}
void config_load(Config*c){config_defaults(c);recovered_from_backup=0;char p[80];snprintf(p,sizeof(p),"%s/settings.ini",where());FILE*f=fopen(p,"rb");if(!f){
  char backup[100];snprintf(backup,sizeof(backup),"%s.bak",p);
  f=fopen(backup,"rb");if(f)recovered_from_backup=1;
 }
 if(!f){
  /* Split-brain fallback: primary device has none, read the other
   * device's settings instead of silently resetting to defaults. */
  const char*other=strncmp(where(),"usb:",4)?"usb:/maizo/settings.ini":"sd:/maizo/settings.ini";
  f=fopen(other,"rb");
  if(!f){char backup[100];snprintf(backup,sizeof(backup),"%s.bak",other);f=fopen(backup,"rb");if(f)recovered_from_backup=1;}
 }
 if(!f)return;
 char key[64],line[160];unsigned val;int backend_v2=0;
 while(fgets(line,sizeof(line),f)) {
  if(!strchr(line,'\n')&&!feof(f)){
   int ch;while((ch=fgetc(f))!=EOF&&ch!='\n'){} /* skip overlong line */
   continue;
  }
  {char vstr[80];
   if(sscanf(line," %63[^=]=%79s",key,vstr)==2&&
      !strcmp(key,"language")){
    /* AC-05: accept language=2 and language=es / pt-BR alike. */
    int parsed=mz_lang_parse(vstr);
    if(parsed>=0)c->language=(unsigned)parsed;
    else{
     unsigned numeric;
     if(sscanf(vstr,"%u",&numeric)==1)
      c->language=(unsigned)mz_lang_sanitize(numeric);
    }
    continue;
   }
   if(sscanf(line," %63[^=]=%79s",key,vstr)==2&&
      !strncmp(key,"remap_",6)){
    MzRemap parsed;
    if(!strcmp(key,"remap_global")){
     if(mz_remap_parse(vstr,&parsed))c->remap_global=parsed;
    }else if(!strncmp(key,"remap_sys_",10)){
     unsigned sys=99;
     if(sscanf(key+10,"%u",&sys)==1&&sys<SYSTEM_COUNT&&
        mz_remap_parse(vstr,&parsed)){
      c->remap_system[sys]=parsed;c->remap_system_mask|=1u<<sys;
     }
    }
    continue;
   }
  }
  if(sscanf(line," %63[^=]=%u",key,&val)!=2)continue;
  if(!strcmp(key,"theme"))c->theme=val%6;
  else if(!strcmp(key,"cover_source"))c->cover_source=val%3;
  else if(!strcmp(key,"cover_transport"))c->cover_transport=val<=2?val:0;
  else if(!strcmp(key,"offline_mode"))c->offline_mode=!!val;
  else if(!strcmp(key,"cover_art"))c->cover_art=val%3;
  else if(!strcmp(key,"cover_region"))c->cover_region=val%5;
  else if(!strcmp(key,"wii_ios"))c->wii_ios=(val==58|| (val>=200&&val<=255))?val:249;
  else if(!strcmp(key,"wii_usb_port"))c->wii_usb_port=val>2?0:val;
  /* WI-04 encoded 0=inherit else loader value+1; clamp to enum */
  else if(!strcmp(key,"wii_video"))c->wii_video=val<=8?val:0;
  else if(!strcmp(key,"wii_language"))c->wii_language=val<=11?val:0;
  else if(!strcmp(key,"wii_ocarina"))c->wii_ocarina=val<=2?val:0;
  else if(!strcmp(key,"wii_return"))c->wii_return=val<=2?val:0;
  else if(!strcmp(key,"wii_aspect"))c->wii_aspect=val<=3?val:0;
  else if(!strcmp(key,"wii_deflicker"))c->wii_deflicker=val<=6?val:0;
  else if(!strcmp(key,"gc_mc_multi"))c->gc_mc_multi=!!val;
  else if(!strcmp(key,"gc_native_si"))c->gc_native_si=!!val;
  else if(!strcmp(key,"gc_rem_limit"))c->gc_rem_limit=!!val;
  else if(!strcmp(key,"layout"))c->layout=val%4;
  else if(!strcmp(key,"ui_sounds"))c->ui_sounds=!!val;
  else if(!strcmp(key,"ui_sound_volume"))c->ui_sound_volume=val>100?100:val;
  else if(!strcmp(key,"video_backend"))c->video_backend=val<=1?val:1;
  else if(!strcmp(key,"video_backend_v2"))backend_v2=!!val;
  else if(!strcmp(key,"gc_memcard"))c->gc_memcard=!!val;
  else if(!strcmp(key,"gc_wide"))c->gc_wide=!!val;
  else if(!strcmp(key,"gc_cheats"))c->gc_cheats=!!val;
  else if(!strcmp(key,"gc_skip_ipl"))c->gc_skip_ipl=!!val;
  else if(!strcmp(key,"gc_video"))c->gc_video=val%4;
  else if(!strcmp(key,"ps1_interpreter"))c->ps1_interpreter=!!val;
  else if(!strcmp(key,"ps1_frameskip"))c->ps1_frameskip=!!val;
  else if(!strcmp(key,"ps1_audio"))c->ps1_audio=!!val;
  else if(!strcmp(key,"media_volume"))c->media_volume=val>100?100:val;
  else if(!strcmp(key,"media_player"))c->media_player=val%2;
  else if(!strcmp(key,"media_autoboot"))c->media_autoboot=val%2;
   else if(!strcmp(key,"wiimc_apply"))c->wiimc_apply=val%2;
  else if(!strcmp(key,"ps1_engine"))c->ps1_engine=val%2;
  else if(!strcmp(key,"ps1_native"))c->ps1_native=val%2;
  else if(!strcmp(key,"ps1_video"))c->ps1_video=val%4;
  else if(!strcmp(key,"ps1_aspect"))c->ps1_aspect=val%3;
  else if(!strcmp(key,"ps1_deflicker"))c->ps1_deflicker=val%2;
  else if(!strcmp(key,"ps1_dither"))c->ps1_dither=val%3;
  else if(!strcmp(key,"ps1_fps"))c->ps1_fps=val%2;
  else if(!strcmp(key,"ps1_limit"))c->ps1_limit=val%2;
  else if(!strcmp(key,"gc_scale"))c->gc_scale=(val>=40&&val<=120&&!(val%2))?val:0;
  else if(!strcmp(key,"gc_offset"))c->gc_offset=val<=40?val:20;
  else if(!strcmp(key,"video_x"))c->video_x=val<=100?val:50;
  else if(!strcmp(key,"frontend_video_mode"))c->frontend_video_mode=val<=2?val:0;
  else if(!strcmp(key,"force_vi704"))c->force_vi704=!!val;
  else if(!strcmp(key,"sort_mode"))c->sort_mode=val%5;
  else if(!strcmp(key,"hide_empty_systems"))c->hide_empty_systems=!!val;
  else if(!strcmp(key,"reduce_motion"))c->reduce_motion=val%3;
  else if(!strcmp(key,"language"))c->language=(unsigned)mz_lang_sanitize(val);
  else if(!strcmp(key,"input_repeat_delay"))c->input_repeat_delay=val>=8&&val<=45?val:22;
  else if(!strcmp(key,"input_repeat_rate"))c->input_repeat_rate=val>=2&&val<=14?val:6;
  else if(!strcmp(key,"input_deadzone"))c->input_deadzone=val>=15&&val<=80?val:45;
  else if(!strcmp(key,"tv_global"))c->tv_global=val<=4?val:0;
  else if(!strncmp(key,"tv_module_",10)){
   unsigned sys=99;
   if(sscanf(key+10,"%u",&sys)==1&&sys<SYSTEM_COUNT&&val<=5)c->tv_module[sys]=val;
  }
  else if(!strcmp(key,"game_x240"))c->game_x240=val<=100?val:50;
  else if(!strcmp(key,"game_x480"))c->game_x480=val<=100?val:50;
  else if(!strcmp(key,"game_w240"))c->game_w240=val>=70&&val<=130?val:100;
  else if(!strcmp(key,"game_w480"))c->game_w480=val>=70&&val<=130?val:100;
  else if(!strcmp(key,"video_y"))c->video_y=val<=100?val:50;
  else if(!strcmp(key,"video_w"))c->video_w=(val>=70&&val<=130)?val:100;
  else if(!strcmp(key,"video_h"))c->video_h=(val>=70&&val<=130)?val:100;
   else if(!strncmp(key,"wiimc_",6)){
    for(unsigned i=0;i<MAIZO_WIIMC_OPTION_COUNT;i++){
     const MaizoWiiMCOption*o=&maizo_wiimc_options[i];
     if(!strcmp(key+6,o->key)&&val>=o->min&&val<=o->max){c->wiimc_opts[i]=val;break;}
    }
   }
 }fclose(f);
 /* Legacy installs saved video_backend=0 because boot used to force VI.
  * Migrate them once to the GX default; an explicit VI choice made after
  * this marker exists is preserved. */
 if(!backend_v2)c->video_backend=1;
 mz_i18n_set_lang((int)c->language); /* AC-05 persistent language */
}
int config_save(const Config*c){const char*root=where();
 mkdir(root,0777); /* first save must create /maizo, not require it */
 DIR*d=opendir(root);if(!d)return 0;closedir(d);
 char p[80],tmp[80];snprintf(p,sizeof(p),"%s/settings.ini",root);snprintf(tmp,sizeof(tmp),"%s/settings.tmp",root);FILE*f=fopen(tmp,"wb");if(!f)return 0;
 fprintf(f,"theme=%u\nlayout=%u\nui_sounds=%u\nwii_ios=%u\nwii_usb_port=%u\ngc_mc_multi=%u\ngc_native_si=%u\ngc_rem_limit=%u\ngc_memcard=%u\ngc_wide=%u\ngc_cheats=%u\ngc_skip_ipl=%u\ngc_video=%u\nps1_interpreter=%u\nps1_frameskip=%u\nps1_audio=%u\nmedia_volume=%u\nps1_engine=%u\nps1_native=%u\nps1_video=%u\nps1_aspect=%u\nps1_deflicker=%u\nps1_dither=%u\nps1_fps=%u\nps1_limit=%u\ngc_scale=%u\ngc_offset=%u\nvideo_x=%u\nvideo_y=%u\nvideo_w=%u\nvideo_h=%u\nfrontend_video_mode=%u\ngame_x240=%u\ngame_x480=%u\ngame_w240=%u\ngame_w480=%u\nmedia_player=%u\nmedia_autoboot=%u\nforce_vi704=%u\n",
 c->theme,c->layout,c->ui_sounds,c->wii_ios,c->wii_usb_port,c->gc_mc_multi,c->gc_native_si,c->gc_rem_limit,c->gc_memcard,c->gc_wide,c->gc_cheats,c->gc_skip_ipl,c->gc_video,c->ps1_interpreter,c->ps1_frameskip,c->ps1_audio,c->media_volume,c->ps1_engine,c->ps1_native,c->ps1_video,c->ps1_aspect,c->ps1_deflicker,c->ps1_dither,c->ps1_fps,c->ps1_limit,c->gc_scale,c->gc_offset,c->video_x,c->video_y,c->video_w,c->video_h,c->frontend_video_mode,c->game_x240,c->game_x480,c->game_w240,c->game_w480,c->media_player,c->media_autoboot,c->force_vi704);
 if(fprintf(f,"video_backend=%u\nvideo_backend_v2=1\n",c->video_backend)<0){fclose(f);remove(tmp);return 0;}
 if(fprintf(f,"wii_video=%u\nwii_language=%u\nwii_ocarina=%u\nwii_return=%u\nwii_aspect=%u\nwii_deflicker=%u\n",
   c->wii_video,c->wii_language,c->wii_ocarina,c->wii_return,
   c->wii_aspect,c->wii_deflicker)<0){fclose(f);remove(tmp);return 0;}
 if(fprintf(f,"tv_global=%u\n",c->tv_global)>0){
  for(unsigned sys=0;sys<SYSTEM_COUNT;sys++)
   if(fprintf(f,"tv_module_%u=%u\n",sys,c->tv_module[sys])<0){fclose(f);remove(tmp);return 0;}
 }else{fclose(f);remove(tmp);return 0;}
 if(fprintf(f,"cover_source=%u\ncover_art=%u\ncover_region=%u\ncover_transport=%u\noffline_mode=%u\nwiimc_apply=%u\n",c->cover_source,c->cover_art,c->cover_region,c->cover_transport,c->offline_mode,c->wiimc_apply)<0){fclose(f);remove(tmp);return 0;}
 if(fprintf(f,"sort_mode=%u\nhide_empty_systems=%u\nreduce_motion=%u\nlanguage=%u\ninput_repeat_delay=%u\ninput_repeat_rate=%u\ninput_deadzone=%u\nui_sound_volume=%u\n",c->sort_mode,c->hide_empty_systems,c->reduce_motion,c->language,c->input_repeat_delay,c->input_repeat_rate,c->input_deadzone,c->ui_sound_volume)<0){fclose(f);remove(tmp);return 0;}
 {char remap_text[64];
  if(!mz_remap_serialize(&c->remap_global,remap_text,sizeof(remap_text))||
     fprintf(f,"remap_global=%s\n",remap_text)<0){fclose(f);remove(tmp);return 0;}
  for(unsigned sys=0;sys<SYSTEM_COUNT;sys++){
   if(!(c->remap_system_mask&(1u<<sys)))continue;
   if(!mz_remap_serialize(&c->remap_system[sys],remap_text,sizeof(remap_text))||
      fprintf(f,"remap_sys_%u=%s\n",sys,remap_text)<0){fclose(f);remove(tmp);return 0;}
  }
 }
 for(unsigned i=0;i<MAIZO_WIIMC_OPTION_COUNT;i++)
  if(fprintf(f,"wiimc_%s=%u\n",maizo_wiimc_options[i].key,c->wiimc_opts[i])<0){fclose(f);remove(tmp);return 0;}
 if(fclose(f)){remove(tmp);return 0;}
 return commit_file(tmp,p);
}
void favorites_load(Library*l){char p[80];snprintf(p,sizeof(p),"%s/favorites.txt",where());FILE*f=fopen(p,"rb");if(!f){
 char backup[100];snprintf(backup,sizeof(backup),"%s.bak",p);
 f=fopen(backup,"rb");
}if(!f)return;char line[MAIZO_PATH+4];while(fgets(line,sizeof(line),f)){line[strcspn(line,"\r\n")]=0;for(int i=0;i<l->count;i++)if(!strcmp(line,l->games[i].path)){l->games[i].favorite=1;break;}}fclose(f);}
int favorites_save(const Library*l){
 const char*r=where();mkdir(r,0777);
 DIR*d=opendir(r);if(!d)return 0;closedir(d);
 char p[80],tmp[80];snprintf(p,sizeof(p),"%s/favorites.txt",r);
 snprintf(tmp,sizeof(tmp),"%s/favorites.tmp",r);
 FILE*f=fopen(tmp,"wb");if(!f)return 0;
 int ok=1;
 for(int i=0;i<l->count;i++)
  if(l->games[i].favorite && fprintf(f,"%s\n",l->games[i].path)<0)ok=0;
 if(fclose(f))ok=0;
 if(!ok){remove(tmp);return 0;}
 return commit_file(tmp,p);
}

/* ---- Launch history ("continue playing", UI-10) ----
 * recents.txt holds one game path per line, most recent first,
 * capped at MAIZO_RECENTS_MAX. Same atomic tmp+rename commit and
 * .bak recovery as favorites/settings: a FAT write interrupted by
 * power loss must never lose the whole history. */
#define MAIZO_RECENTS_MAX 32
static int recents_read(char paths[][MAIZO_PATH],int cap){
 char p[80];snprintf(p,sizeof(p),"%s/recents.txt",where());
 FILE*f=fopen(p,"rb");
 if(!f){
  char backup[100];snprintf(backup,sizeof(backup),"%s.bak",p);
  f=fopen(backup,"rb");
 }
 if(!f)return 0;
 int n=0;char line[MAIZO_PATH+4];
 while(n<cap&&fgets(line,sizeof(line),f)){
  line[strcspn(line,"\r\n")]=0;
  if(!line[0])continue;
  int dup=0;
  for(int i=0;i<n;i++)if(!strcmp(paths[i],line))dup=1;
  if(!dup)snprintf(paths[n++],MAIZO_PATH,"%s",line);
 }
 fclose(f);
 return n;
}
static int recents_write(char paths[][MAIZO_PATH],int n){
 const char*r=where();mkdir(r,0777);
 DIR*d=opendir(r);if(!d)return 0;closedir(d);
 char p[80],tmp[80];snprintf(p,sizeof(p),"%s/recents.txt",r);
 snprintf(tmp,sizeof(tmp),"%s/recents.tmp",r);
 FILE*f=fopen(tmp,"wb");if(!f)return 0;
 int ok=1;
 for(int i=0;i<n;i++)
  if(fprintf(f,"%s\n",paths[i])<0)ok=0;
 if(fclose(f))ok=0;
 if(!ok){remove(tmp);return 0;}
 return commit_file(tmp,p);
}
static void recents_apply(Library*l,char paths[][MAIZO_PATH],int n){
 for(int i=0;i<l->count;i++)l->games[i].recent_rank=0;
 for(int i=0;i<n;i++)
  for(int j=0;j<l->count;j++)
   if(!strcmp(paths[i],l->games[j].path)){
    l->games[j].recent_rank=(unsigned)(i+1);break;
   }
}
void recents_load(Library*l){
 static char paths[MAIZO_RECENTS_MAX][MAIZO_PATH];
 int n=recents_read(paths,MAIZO_RECENTS_MAX);
 recents_apply(l,paths,n);
}
int recents_record(Library*l,const Game*g){
 if(!l||!g||!g->path[0])return 0;
 static char old[MAIZO_RECENTS_MAX][MAIZO_PATH];
 static char next[MAIZO_RECENTS_MAX][MAIZO_PATH];
 int old_n=recents_read(old,MAIZO_RECENTS_MAX),n=0;
 snprintf(next[n++],MAIZO_PATH,"%s",g->path);
 for(int i=0;i<old_n&&n<MAIZO_RECENTS_MAX;i++)
  if(strcmp(old[i],g->path))
   snprintf(next[n++],MAIZO_PATH,"%s",old[i]);
 int ok=recents_write(next,n);
 if(ok)recents_apply(l,next,n);
 return ok;
}
int recents_forget(Library*l,const Game*g){
 if(!l||!g||!g->path[0])return 0;
 static char old[MAIZO_RECENTS_MAX][MAIZO_PATH];
 static char next[MAIZO_RECENTS_MAX][MAIZO_PATH];
 int old_n=recents_read(old,MAIZO_RECENTS_MAX),n=0;
 for(int i=0;i<old_n;i++)
  if(strcmp(old[i],g->path))
   snprintf(next[n++],MAIZO_PATH,"%s",old[i]);
 int ok=recents_write(next,n);
 if(ok)recents_apply(l,next,n);
 return ok;
}

/* Overlay only the settings the selected engine actually consumes.
 * Themes/layout and unrelated systems stay global. Missing profile is
 * an intentional inheritance, not a broken default. */
void config_game_load(Config*out,const Config*defaults,const Game*g){
 if(!out||!defaults)return;
 *out=*defaults;
 /* The per-game remap layer belongs to this game only; never inherit
  * a stale one from the global config copy. */
 mz_remap_identity(&out->remap_game);out->remap_game_set=0;
 out->wii_opts_set=0; /* WI-04 profile mask belongs to this game */
 if(!g)return;
 char dest[112];
 if(!maizo_game_profile_path((unsigned)g->system,g->path,dest,sizeof(dest)))return;
 FILE*f=fopen(dest,"rb");
 if(!f){
  /* Recover the last known-good profile after interrupted FAT rename. */
  char backup[128];snprintf(backup,sizeof(backup),"%s.bak",dest);
  f=fopen(backup,"rb");
 }
 if(!f)return;
 char line[128],key[48];
 unsigned value;
 while(fgets(line,sizeof(line),f)){
  {char vstr[80];
   if(sscanf(line," %47[^=]=%79s",key,vstr)==2&&
      !strcmp(key,"remap_game")){
    MzRemap parsed;
    if(mz_remap_parse(vstr,&parsed)){
     out->remap_game=parsed;out->remap_game_set=1;
    }
    continue;
   }
  }
  if(sscanf(line," %47[^=]=%u",key,&value)!=2)continue;
  if(!strcmp(key,"tv_module")&&value<=5&&g->system<SYSTEM_COUNT)
   out->tv_module[g->system]=value;
  else if(!strcmp(key,"game_x240")&&value<=100)out->game_x240=value;
  else if(!strcmp(key,"game_x480")&&value<=100)out->game_x480=value;
  else if(!strcmp(key,"game_w240")&&value>=70&&value<=130)out->game_w240=value;
  else if(!strcmp(key,"game_w480")&&value>=70&&value<=130)out->game_w480=value;
  else if(g->system==SYSTEM_WII){
   if(!strcmp(key,"wii_ios")&&(value==58||(value>=200&&value<=255)))
    out->wii_ios=value;
   else if(!strcmp(key,"wii_usb_port")&&value<=2)
    out->wii_usb_port=value;
   else if(!strcmp(key,"wii_video")&&value<=8){
    out->wii_video=value;out->wii_opts_set|=MZ_WII_OPT_VIDEO;}
   else if(!strcmp(key,"wii_language")&&value<=11){
    out->wii_language=value;out->wii_opts_set|=MZ_WII_OPT_LANGUAGE;}
   else if(!strcmp(key,"wii_ocarina")&&value<=2){
    out->wii_ocarina=value;out->wii_opts_set|=MZ_WII_OPT_OCARINA;}
   else if(!strcmp(key,"wii_return")&&value<=2){
    out->wii_return=value;out->wii_opts_set|=MZ_WII_OPT_RETURN;}
   else if(!strcmp(key,"wii_aspect")&&value<=3){
    out->wii_aspect=value;out->wii_opts_set|=MZ_WII_OPT_ASPECT;}
   else if(!strcmp(key,"wii_deflicker")&&value<=6){
    out->wii_deflicker=value;out->wii_opts_set|=MZ_WII_OPT_DEFLICKER;}
  } else if(g->system==SYSTEM_GC){
   if(!strcmp(key,"gc_memcard"))out->gc_memcard=!!value;
   else if(!strcmp(key,"gc_wide"))out->gc_wide=!!value;
   else if(!strcmp(key,"gc_cheats"))out->gc_cheats=!!value;
   else if(!strcmp(key,"gc_skip_ipl"))out->gc_skip_ipl=!!value;
   else if(!strcmp(key,"gc_video")&&value<4)out->gc_video=value;
   else if(!strcmp(key,"gc_mc_multi"))out->gc_mc_multi=!!value;
   else if(!strcmp(key,"gc_native_si"))out->gc_native_si=!!value;
   else if(!strcmp(key,"gc_rem_limit"))out->gc_rem_limit=!!value;
   else if(!strcmp(key,"gc_scale"))out->gc_scale=(value>=40&&value<=120&&!(value%2))?value:0;
   else if(!strcmp(key,"gc_offset"))out->gc_offset=value<=40?value:20;
  } else if(g->system==SYSTEM_PS1){
   if(!strcmp(key,"ps1_interpreter"))out->ps1_interpreter=!!value;
   else if(!strcmp(key,"ps1_frameskip"))out->ps1_frameskip=!!value;
   else if(!strcmp(key,"ps1_audio"))out->ps1_audio=!!value;
   else if(!strcmp(key,"ps1_engine"))out->ps1_engine=value%2;
   else if(!strcmp(key,"ps1_native"))out->ps1_native=value%2;
   else if(!strcmp(key,"ps1_video"))out->ps1_video=value%4;
   else if(!strcmp(key,"ps1_aspect"))out->ps1_aspect=value%3;
   else if(!strcmp(key,"ps1_deflicker"))out->ps1_deflicker=value%2;
   else if(!strcmp(key,"ps1_dither"))out->ps1_dither=value%3;
   else if(!strcmp(key,"ps1_fps"))out->ps1_fps=value%2;
   else if(!strcmp(key,"ps1_limit"))out->ps1_limit=value%2;
  } else if(g->system==SYSTEM_MEDIA){
   if(!strcmp(key,"media_volume")&&value<=100)out->media_volume=value;
   else if(!strcmp(key,"media_player"))out->media_player=value%2;
   else if(!strcmp(key,"media_autoboot"))out->media_autoboot=value%2;
    else if(!strcmp(key,"wiimc_apply"))out->wiimc_apply=value%2;
    else if(!strncmp(key,"wiimc_",6)){
     for(unsigned i=0;i<MAIZO_WIIMC_OPTION_COUNT;i++){
      const MaizoWiiMCOption*o=&maizo_wiimc_options[i];
      if(!strcmp(key+6,o->key)&&value>=o->min&&value<=o->max){out->wiimc_opts[i]=value;break;}
     }
    }
  }
 }
 fclose(f);
}
int config_game_save(const Config*c,const Game*g){
 if(!c||!g)return 0;
 /* Generic game geometry profiles are supported for SNES/NES/GBA/GB too. */
 char dest[112],tmp[118];
 if(!maizo_game_profile_path((unsigned)g->system,g->path,dest,sizeof(dest)))return 0;
 const char*dev=!strncmp(g->path,"sd:/",4)?"sd:":"usb:";
 char root[40],folder[64];
 snprintf(root,sizeof(root),"%s/maizo",dev);
 snprintf(folder,sizeof(folder),"%s/maizo/game-profiles",dev);
 DIR*mounted=opendir(dev);if(!mounted)return 0;closedir(mounted);
 mkdir(root,0777);mkdir(folder,0777);
 snprintf(tmp,sizeof(tmp),"%s.tmp",dest);
 FILE*f=fopen(tmp,"wb");if(!f)return 0;
 int ok=fprintf(f,"format=2\ngame_x240=%u\ngame_x480=%u\ngame_w240=%u\ngame_w480=%u\n",
   c->game_x240,c->game_x480,c->game_w240,c->game_w480)>0;
 if(g->system<SYSTEM_COUNT)
  ok &= fprintf(f,"tv_module=%u\n",c->tv_module[g->system])>0;
 if(c->remap_game_set){
  char remap_text[64];
  ok &= mz_remap_serialize(&c->remap_game,remap_text,sizeof(remap_text))>0 &&
        fprintf(f,"remap_game=%s\n",remap_text)>0;
 }
 switch(g->system){
  case SYSTEM_WII: {
   ok &= fprintf(f,"wii_ios=%u\nwii_usb_port=%u\n",
    c->wii_ios,c->wii_usb_port)>0;
   /* Only fields the user actually set for this game (or carrying
    * a non-inherit value) enter the profile: opening/saving the
    * options screen must not claim GX-menu values as inherit. */
   static const char *const keys[6]={
    "wii_video","wii_language","wii_ocarina",
    "wii_return","wii_aspect","wii_deflicker"};
   const unsigned vals[6]={c->wii_video,c->wii_language,
    c->wii_ocarina,c->wii_return,c->wii_aspect,c->wii_deflicker};
   for(int i=0;i<6;i++)
    if((c->wii_opts_set&(1u<<i))||vals[i])
     ok &= fprintf(f,"%s=%u\n",keys[i],vals[i])>0;
   break; }
  case SYSTEM_GC:
   ok &= fprintf(f,"gc_memcard=%u\ngc_wide=%u\ngc_cheats=%u\n"
    "gc_skip_ipl=%u\ngc_video=%u\ngc_mc_multi=%u\n"
    "gc_native_si=%u\ngc_rem_limit=%u\ngc_scale=%u\ngc_offset=%u\n",
    c->gc_memcard,c->gc_wide,c->gc_cheats,c->gc_skip_ipl,
    c->gc_video,c->gc_mc_multi,c->gc_native_si,c->gc_rem_limit,c->gc_scale,c->gc_offset)>0;
   break;
  case SYSTEM_PS1:
   ok &= fprintf(f,"ps1_interpreter=%u\nps1_frameskip=%u\nps1_audio=%u\nps1_engine=%u\nps1_native=%u\nps1_video=%u\nps1_aspect=%u\nps1_deflicker=%u\nps1_dither=%u\nps1_fps=%u\nps1_limit=%u\n",
    c->ps1_interpreter,c->ps1_frameskip,c->ps1_audio,c->ps1_engine,c->ps1_native,c->ps1_video,c->ps1_aspect,c->ps1_deflicker,c->ps1_dither,c->ps1_fps,c->ps1_limit)>0;
   break;
  case SYSTEM_MEDIA:
   ok &= fprintf(f,"media_volume=%u\nmedia_player=%u\nmedia_autoboot=%u\nwiimc_apply=%u\n",c->media_volume,c->media_player,c->media_autoboot,c->wiimc_apply)>0;
   break;
  default:break;
 }
 if(g->system==SYSTEM_MEDIA)
  for(unsigned i=0;i<MAIZO_WIIMC_OPTION_COUNT;i++)
   if(fprintf(f,"wiimc_%s=%u\n",maizo_wiimc_options[i].key,c->wiimc_opts[i])<0)ok=0;
 if(fclose(f)!=0)ok=0;
 if(!ok){remove(tmp);return 0;}
 /* Same-volume rename, never overwrite or create files outside /maizo. */
 if(rename(tmp,dest)==0)return 1;
 /* FAT renames may refuse to overwrite. Keep a rollback copy rather
  * than deleting the previous working profile before committing. */
 char backup[128];snprintf(backup,sizeof(backup),"%s.bak",dest);
 if(rename(dest,backup)!=0){remove(tmp);return 0;}
 if(rename(tmp,dest)==0){remove(backup);return 1;}
 rename(backup,dest);remove(tmp);return 0;
}

/* ES-10 diagnostic log: append-only, capped by rotation, no personal
 * data beyond stage/detail the caller passes. User can send the file. */
void maizo_log(const char*stage,const char*detail){
 const char*root=where();mkdir(root,0777);
 char p[96];snprintf(p,sizeof(p),"%s/diagnostico.log",root);
 struct stat st;if(stat(p,&st)==0&&st.st_size>65536){
  char old[104];snprintf(old,sizeof(old),"%s.old",p);remove(old);rename(p,old);
 }
 FILE*f=fopen(p,"ab");if(!f)return;
 fprintf(f,"[%s] %s\n",stage?stage:"?",detail?detail:"");
 fclose(f);
}
/* IN-08: effective remap for a launch/navigation context. */
void config_remap_effective(const Config*c,System s,int use_game,
                            MzRemap*out,int*scope){
 if(!out)return;
 if(!c){mz_remap_identity(out);if(scope)*scope=MZ_REMAP_SCOPE_IDENTITY;return;}
 const MzRemap*sys=(s>=0&&s<SYSTEM_COUNT)?&c->remap_system[s]:NULL;
 int has_sys=sys&&((c->remap_system_mask>>s)&1u);
 mz_remap_resolve(&c->remap_global,sys,has_sys,&c->remap_game,
                  use_game&&c->remap_game_set,out,scope);
}
/* IN-14: save an assisted controller.ini where the loader actually
 * looks first: <dev>:/controllers/VID_PID.ini (USB first, then SD;
 * written to both mounted devices so a later boot from either finds
 * it). A previous profile is kept as .bak, never silently destroyed.
 * Returns a device mask (1=USB, 2=SD); path receives the first file
 * written. The text is re-validated with the loader's semantics. */
int hid_profile_save(unsigned vid,unsigned pid,const char*text,
                     char*path,size_t cap){
 if(!vid||!pid||vid>0xffffu||pid>0xffffu||!text)return 0;
 if(!mz_wiz_validate_ini(text,(uint16_t)vid,(uint16_t)pid))return 0;
 static const char*devs[2]={"usb:","sd:"};
 int saved=0;
 if(path&&cap)path[0]=0;
 for(int i=0;i<2;i++){
  DIR*mounted=opendir(devs[i]);
  if(!mounted)continue;
  closedir(mounted);
  char folder[64],dest[96],tmp[100],backup[104];
  snprintf(folder,sizeof(folder),"%s/controllers",devs[i]);
  mkdir(folder,0777);
  snprintf(dest,sizeof(dest),"%s/controllers/%04X_%04X.ini",devs[i],vid,pid);
  snprintf(tmp,sizeof(tmp),"%s.tmp",dest);
  snprintf(backup,sizeof(backup),"%s.bak",dest);
  FILE*f=fopen(tmp,"wb");
  if(!f)continue;
  int ok=fputs(text,f)>=0;
  if(fclose(f)!=0)ok=0;
  if(!ok){remove(tmp);continue;}
  struct stat st;
  int had_old=stat(dest,&st)==0;
  if(had_old){
   remove(backup);
   if(rename(dest,backup)!=0){remove(tmp);continue;}
  }
  if(rename(tmp,dest)!=0){
   if(had_old)rename(backup,dest);
   remove(tmp);continue;
  }
  saved|=i?2:1;
  if(path&&cap&&!path[0])snprintf(path,cap,"%s",dest);
 }
 return saved;
}

/* AC-11: recent notices survive a reboot (maizo/avisos.txt), same
 * atomic tmp+rename commit as settings/favorites/recents. */
void notices_load(MzNoticeHistory*h){
 mz_notice_init(h);
 char p[80];snprintf(p,sizeof(p),"%s/avisos.txt",where());
 FILE*f=fopen(p,"rb");
 if(!f){
  char backup[100];snprintf(backup,sizeof(backup),"%s.bak",p);
  f=fopen(backup,"rb");
 }
 if(!f)return;
 static char buf[4096];
 size_t n=fread(buf,1,sizeof(buf)-1,f);
 fclose(f);
 mz_notice_parse(h,buf,n);
}
int notices_save(const MzNoticeHistory*h){
 if(!h)return 0;
 const char*r=where();mkdir(r,0777);
 DIR*d=opendir(r);if(!d)return 0;closedir(d);
 char p[80],tmp[80];snprintf(p,sizeof(p),"%s/avisos.txt",r);
 snprintf(tmp,sizeof(tmp),"%s/avisos.tmp",r);
 static char buf[4096];
 int n=mz_notice_serialize(h,buf,sizeof(buf));
 FILE*f=fopen(tmp,"wb");if(!f)return 0;
 int ok=n==0||fwrite(buf,1,(size_t)n,f)==(size_t)n;
 if(fclose(f))ok=0;
 if(!ok){remove(tmp);return 0;}
 return commit_file(tmp,p);
}
