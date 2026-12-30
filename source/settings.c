#include "app.h"
#include "i18n.h"
#include <stdio.h>
#include <string.h>
const MaizoWiiMCOption maizo_wiimc_options[MAIZO_WIIMC_OPTION_COUNT]={
 {"videoZoomHor","ZOOM HORIZONTAL",80,120,2,100,MAIZO_WIIMC_PERCENT},
 {"videoZoomVert","ZOOM VERTICAL",80,120,2,100,MAIZO_WIIMC_PERCENT},
 {"videoXshift","POSIÇÃO HORIZONTAL",0,80,1,40,MAIZO_WIIMC_SIGNED},
 {"videoYshift","POSIÇÃO VERTICAL",0,80,1,40,MAIZO_WIIMC_SIGNED},
 {"frameDropping","QUEDA DE QUADROS",0,2,1,1,MAIZO_WIIMC_NUMBER},
 {"cacheFill","CACHE DE VÍDEO",5,90,5,30,MAIZO_WIIMC_PERCENT},
 {"audioDelay","ATRASO DO ÁUDIO",0,80,1,40,MAIZO_WIIMC_TENTHS},
 {"autoResume","RETOMAR VIDEO",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"autoPlayNextVideo","REPRODUÇÃO SEGUINTE",0,4,1,0,MAIZO_WIIMC_NUMBER},
 {"skipBackward","VOLTAR SEGUNDOS",5,60,5,10,MAIZO_WIIMC_NUMBER},
 {"skipForward","AVANÇAR SEGUNDOS",5,120,5,30,MAIZO_WIIMC_NUMBER},
 {"videoFull","VÍDEO TELA CHEIA",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"audioNorm","NORMALIZAR ÁUDIO",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"videoDf","DEFLICKER VÍDEO",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"viWidth","VI LARGURA MÁXIMA",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"skipLoop","PULAR DEBLOCK",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"interlaceHandle","ENTRELAÇAMENTO",0,2,1,1,MAIZO_WIIMC_NUMBER},
 {"dvdMenu","MENU DVD",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"dvdDisabled","DESABILITAR DVD",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"subtitleVisibility","MOSTRAR LEGENDAS",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"subtitleDelay","ATRASO LEGENDAS",0,80,1,40,MAIZO_WIIMC_TENTHS},
 {"subtitleSize","TAMANHO LEGENDAS",10,50,1,25,MAIZO_WIIMC_TENTHS_POS},
 {"bold","LEGENDAS EM NEGRITO",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"monofont","FONTE MONOESPAÇADA",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"doubleStrike","MODO DOUBLE STRIKE",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"tiledRender","RENDERIZAÇÃO TILED",0,2,1,0,MAIZO_WIIMC_NUMBER},
 {"saveExit","SALVAR AO SAIR",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"hideExtensions","OCULTAR EXTENSÕES",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"libass","USAR RENDER ASS",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"force576p","FORÇAR 576P",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"playOrder","ORDEM DAS MÚSICAS",0,4,1,0,MAIZO_WIIMC_NUMBER},
 {"nativeLoops","LOOPS NATIVOS",0,8,1,1,MAIZO_WIIMC_NUMBER},
 {"onlineCacheFill","CACHE ONLINE",5,90,5,20,MAIZO_WIIMC_PERCENT},
 {"screensaverArt","CAPAS NA PROTEÇÃO",0,4,1,0,MAIZO_WIIMC_NUMBER},
 {"rumble","VIBRAÇÃO WIIMOTE",0,1,1,1,MAIZO_WIIMC_BOOL},
};


/* Values here correspond to NIN_CFG or WiiSX 4.2.2 OPTIONS argv.
 * The separate calibration screen modifies only the MAIZO frontend UI.
 * Do not imply that arbitrary DOLs consume frontend-only geometry. */
/* 0 AUTO, 1 NTSC, 2 PAL50, 3 PAL60, 4 PAL-M.
 * Individual modules: 0 HERDAR, 1 AUTO, 2 NTSC, 3 PAL50, 4 PAL60, 5 PAL-M. */
static int maizo_standard_row(System s){
 if(s==SYSTEM_COUNT)return 5; /* pinned: global list grew below it */
 if(s==SYSTEM_HB)return -1;
 if(s==SYSTEM_PS1||s==SYSTEM_SNES||s==SYSTEM_NES||s==SYSTEM_GBA||s==SYSTEM_GB)return 2;
 return settings_count(s)-4;
}
/* True for a TV standard row, including systems where its index
 * is not count-4 (PS1, SNES, NES, GB and GBA). */
int settings_is_tv_standard(System s,int row){
 return row==maizo_standard_row(s);
}
/* Action rows open another screen instead of cycling a value. */
int settings_action(System s,int row){
 if(s==SYSTEM_COUNT){
  switch(row){
  case 16:return 3; /* controller diagnostic */
  case 17:return 1; /* covers */
  case 18:return 2; /* calibration */
  case 19:return 4; /* reindex */
  case 20:return 5; /* info/credits */
  case 21:return 6; /* reset defaults */
  case 22:return 7; /* back */
  default:return 0;
  }
 }
 if(row==settings_count(s)-3)return 1;
 if(row==settings_count(s)-2)return 2;
 if(row==settings_count(s)-1)return 7;
 return 0;
}
int settings_count(System s){
 switch(s){case SYSTEM_COUNT:return 23;case SYSTEM_WII:return 14;case SYSTEM_GC:return 16;
 case SYSTEM_PS1:return 21;case SYSTEM_SNES:return 10;
 case SYSTEM_MEDIA:return 9+MAIZO_WIIMC_OPTION_COUNT;
 case SYSTEM_HB:return 5;default:return 6;}
}
const char*settings_label(System s,int row){
 if(row==0)return mz_str(MZ_STR_THEME);
 if(row==maizo_standard_row(s))return mz_str(MZ_STR_TV_STANDARD);
 if(s==SYSTEM_COUNT&&row==3)return mz_str(MZ_STR_GRAPHICS_RENDERER);
 if(s==SYSTEM_COUNT&&row==4)return mz_str(MZ_STR_UI_SOUND);
 if(s==SYSTEM_COUNT)switch(row){
 case 6:return mz_str(MZ_STR_SORT_LIBRARY);
 case 7:return mz_str(MZ_STR_HIDE_EMPTY);
 case 8:return mz_str(MZ_STR_COVER_SOURCE);
 case 9:return mz_str(MZ_STR_COVER_ART);
 case 10:return mz_str(MZ_STR_COVER_REGION);
 case 11:return mz_str(MZ_STR_REPEAT_DELAY);
 case 12:return mz_str(MZ_STR_REPEAT_RATE);
 case 13:return mz_str(MZ_STR_DEADZONE);
 case 14:return mz_str(MZ_STR_ACCESSIBILITY);
 case 15:return mz_str(MZ_STR_LANGUAGE);
 case 16:return mz_str(MZ_STR_DIAGNOSTICS);
 case 17:return mz_str(MZ_STR_MANAGE_COVERS);
 case 18:return mz_str(MZ_STR_CALIBRATE);
 case 19:return mz_str(MZ_STR_REINDEX);
 case 20:return mz_str(MZ_STR_ABOUT);
 case 21:return mz_str(MZ_STR_RESET_DEFAULTS);
 case 22:return mz_str(MZ_STR_BACK);
 }
 if(s==SYSTEM_MEDIA&&row>=5&&row<5+MAIZO_WIIMC_OPTION_COUNT)
  return maizo_wiimc_options[row-5].label;
 if(row==1)return "LAYOUT";
 if(s==SYSTEM_COUNT&&row==2)return mz_str(MZ_STR_FORCE_VI704);
 if(row==settings_count(s)-1)return mz_str(MZ_STR_BACK);
 if(row==settings_count(s)-2)return mz_str(MZ_STR_CALIBRATE);
 if(row==settings_count(s)-3)return mz_str(s==SYSTEM_MEDIA||s==SYSTEM_HB?MZ_STR_REINDEX:MZ_STR_MANAGE_COVERS);
 if((s==SYSTEM_SNES||s==SYSTEM_PS1)&&row>=settings_count(s)-7&&row<settings_count(s)-3){
  static const char*labels[]={"JOGO 240P: HORIZONTAL","JOGO 480I: HORIZONTAL","JOGO 240P: LARGURA","JOGO 480I: LARGURA"};
  return labels[row-(settings_count(s)-7)];
 }
 /* WI-04: rows 4..9 merge into GXGameSettings.cfg at launch;
  * the loader argv accepts none of them (wii_game_options.h). */
 static const char*wii[]={"IOS INICIAL DO LOADER","PORTA USB",
  "VÍDEO WII (GX)","IDIOMA WII (GX)","OCARINA / CHEATS (GX)",
  "RETORNO (GX)","PROPORÇÃO WII (GX)","DEFLICKER WII (GX)"};
 static const char*gc[]={"MEMORY CARD EMULADA","WIDESCREEN","CHEATS","SKIP IPL","VÍDEO GAMECUBE","MEMCARD MULTI","CONTROLE GC NATIVO","REMOVE LIMIT","LARGURA GC (MAIZOGAMECUBE)","POSIÇÃO HORIZONTAL GC"};
 static const char*ps[]={"NÚCLEO PS1","CPU (INTERP/DYNAREC)","FRAME SKIP","ÁUDIO","SAÍDA NATIVA 240P","MODO DE VÍDEO","PROPORÇÃO","DEFLICKER","DITHERING","MOSTRAR FPS","LIMITAR FPS"};
 int n=row-(s==SYSTEM_PS1?3:2);
 if(s==SYSTEM_WII&&n>=0&&n<8)return wii[n];
 if(s==SYSTEM_GC&&n>=0&&n<10)return gc[n];
 if(s==SYSTEM_PS1&&n>=0&&n<11)return ps[n];
 if(s==SYSTEM_MEDIA&&row==2)return "VOLUME (MODULO PATCHED)";
 if(s==SYSTEM_MEDIA&&row==3)return "WIIMC: VERSAO";
 if(s==SYSTEM_MEDIA&&row==4)return "WIIMC: ABRIR VIDEO";
 return "Opções do módulo original";
}
static unsigned get(const Config*c,System s,int row){
 if(row==0)return c->theme;
 if(row==1)return c->layout;
 if(s==SYSTEM_COUNT&&row==2)return c->force_vi704;
 if(s==SYSTEM_COUNT&&row==3)return c->video_backend;
 if(s==SYSTEM_COUNT&&row==4)return c->ui_sounds;
 if(s==SYSTEM_COUNT)switch(row){
 case 6:return c->sort_mode;case 7:return c->hide_empty_systems;
 case 8:return c->cover_source;case 9:return c->cover_art;
 case 10:return c->cover_region;case 11:return c->input_repeat_delay;
 case 12:return c->input_repeat_rate;case 13:return c->input_deadzone;case 14:return c->reduce_motion;case 15:return c->language;
 default:break;
 }
 if(row==maizo_standard_row(s))
  return s==SYSTEM_COUNT?c->tv_global:c->tv_module[s];
 if(s==SYSTEM_WII)switch(row){
 case 2:return c->wii_ios;case 3:return c->wii_usb_port;
 case 4:return c->wii_video;case 5:return c->wii_language;
 case 6:return c->wii_ocarina;case 7:return c->wii_return;
 case 8:return c->wii_aspect;case 9:return c->wii_deflicker;
 default:return 0;
 }
 if(s==SYSTEM_GC)switch(row){
 case 2:return c->gc_memcard;case 3:return c->gc_wide;
 case 4:return c->gc_cheats;case 5:return c->gc_skip_ipl;
 case 6:return c->gc_video;case 7:return c->gc_mc_multi;
 case 8:return c->gc_native_si;case 9:return c->gc_rem_limit;
 case 10:return c->gc_scale;case 11:return c->gc_offset;default:return 0;
 }
 if(s==SYSTEM_PS1){if(row>2)row--;switch(row){
 case 2:return c->ps1_engine;case 3:return c->ps1_interpreter;
 case 4:return c->ps1_frameskip;case 5:return c->ps1_audio;
 case 6:return c->ps1_native;case 7:return c->ps1_video;
 case 8:return c->ps1_aspect;case 9:return c->ps1_deflicker;
 case 10:return c->ps1_dither;case 11:return c->ps1_fps;
 case 12:return c->ps1_limit;default:return 0;
 }}
 if(s==SYSTEM_MEDIA&&row==2)return c->media_volume;
 if(s==SYSTEM_MEDIA&&row==3)return c->media_player;
 if(s==SYSTEM_MEDIA&&row==4)return c->media_autoboot;
 if(s==SYSTEM_MEDIA&&row>=5&&row<5+MAIZO_WIIMC_OPTION_COUNT)return c->wiimc_opts[row-5];
 return 0;
}
void settings_value(const Config*c,System s,int row,char*dest,size_t cap){
 if(row==maizo_standard_row(s)){
  static const char *const global_names[]={"AUTO","NTSC","PAL50","PAL60","PAL-M"};
  static const char *const module_names[]={NULL,"AUTO","NTSC","PAL50","PAL60","PAL-M"};
  unsigned v=s==SYSTEM_COUNT?c->tv_global:c->tv_module[s];
  snprintf(dest,cap,"%s",s==SYSTEM_COUNT?global_names[v%5]:(v%6?module_names[v%6]:mz_str(MZ_STR_INHERIT)));
  return;
 }
 if(s==SYSTEM_COUNT&&row==15){snprintf(dest,cap,"%s",mz_lang_name((int)c->language));return;}
 if(settings_action(s,row)==7){snprintf(dest,cap,"A / B");return;}
 if(settings_action(s,row)){snprintf(dest,cap,"%s",mz_str(MZ_STR_OPEN));return;}
 if(s==SYSTEM_COUNT&&row>=6&&row<=14){
  unsigned v=get(c,s,row);
  if(row==6){const int n[]={MZ_STR_NAME_AZ,MZ_STR_FAV_FIRST,MZ_STR_YEAR_NAME,MZ_STR_RECENT_FIRST,MZ_STR_REGION_NAME};
   snprintf(dest,cap,"%s",mz_str(n[v%5]));return;}
  if(row==14){const int n[]={MZ_STR_NORMAL,MZ_STR_CALM,MZ_STR_CALM_BIG};snprintf(dest,cap,"%s",mz_str(n[v%3]));return;}
  if(row==7){snprintf(dest,cap,"%s",mz_str(v?MZ_STR_YES:MZ_STR_NO));return;}
  if(row==8){const char*n[]={"AUTO","GAMETDB","LIBRETRO"};
   snprintf(dest,cap,"%s",n[v%3]);return;}
  if(row==9){const char*n[]={"FRONTAL","COMPLETA / SNAP","3D / TÍTULO"};
   snprintf(dest,cap,"%s",n[v%3]);return;}
  if(row==10){const char*n[]={"AUTO","BR/PT","USA","EUROPA","JAPÃO"};
   snprintf(dest,cap,"%s",n[v%5]);return;}
  snprintf(dest,cap,"%u",v);return;
 }
 if((s==SYSTEM_SNES||s==SYSTEM_PS1)&&row>=settings_count(s)-7&&row<settings_count(s)-3){
  unsigned v=row==settings_count(s)-7?c->game_x240:row==settings_count(s)-6?c->game_x480:
             row==settings_count(s)-5?c->game_w240:c->game_w480;
  if(row==settings_count(s)-7||row==settings_count(s)-6)snprintf(dest,cap,"%+d",(int)v-50);
  else snprintf(dest,cap,"%u%%",v);
  return;
 }
 unsigned v=get(c,s,row);
 if(s==SYSTEM_COUNT&&row==4){
  if(!v||!c->ui_sound_volume)snprintf(dest,cap,"%s",mz_str(MZ_STR_OFF));
  else snprintf(dest,cap,"%u%%",c->ui_sound_volume);
  return;
 }
 if(s==SYSTEM_COUNT&&row==3){
  snprintf(dest,cap,"%s",v?"GX (PADRÃO)":"VI SEGURO");
  return;
 }
 if(s==SYSTEM_PS1&&row>2)row--;
 if(s==SYSTEM_MEDIA&&row>=5&&row<5+MAIZO_WIIMC_OPTION_COUNT){
  const MaizoWiiMCOption *o=&maizo_wiimc_options[row-5];
  unsigned value=c->wiimc_opts[row-5];
  if(o->type==MAIZO_WIIMC_BOOL)snprintf(dest,cap,"%s",value?mz_str(MZ_STR_YES):mz_str(MZ_STR_NO));
  else if(o->type==MAIZO_WIIMC_PERCENT)snprintf(dest,cap,"%u%%",value);
  else if(o->type==MAIZO_WIIMC_SIGNED)snprintf(dest,cap,"%+d",(int)value-40);
  else if(o->type==MAIZO_WIIMC_TENTHS)snprintf(dest,cap,"%+.1f",((int)value-40)/10.0);
  else if(o->type==MAIZO_WIIMC_TENTHS_POS)snprintf(dest,cap,"%.1f",value/10.0);
  else snprintf(dest,cap,"%u",value);
  return;
 }
 if(row==0){const char*themes[]={"VIOLETA","TURQUESA","CORAL","GRAFITE","OLED","CLÁSSICO"};snprintf(dest,cap,"%s",themes[v%6]);return;}
 if(row==1){const char *layouts[]={"GRADE","LISTA","MODERNO","ORIGINAL"};snprintf(dest,cap,"%s",layouts[v%4]);return;}
 if(s==SYSTEM_COUNT&&row==2){snprintf(dest,cap,"%s",mz_str(v?MZ_STR_ON:MZ_STR_OFF));return;}
 if(s==SYSTEM_WII){
  if(row==2){snprintf(dest,cap,"IOS %u",v);return;}
  if(row==3){
   if(v==2)snprintf(dest,cap,"AMBAS / AUTO");
   else snprintf(dest,cap,"USB %u",v);
   return;
  }
  /* WI-04 encoded 0=HERDAR (valor do GX/global), else enum+1 */
  if(!v){snprintf(dest,cap,"HERDAR (GX)");return;}
  unsigned e=v-1;
  if(row==4){static const char*n[]={"PADRAO SISTEMA","PADRAO DISCO",
   "PAL50","PAL60","NTSC","PATCH","PAL 480P","NTSC 480P"};
   snprintf(dest,cap,"%s",n[e%8]);return;}
  if(row==5){static const char*n[]={"JAPONES","INGLES","ALEMAO",
   "FRANCES","ESPANHOL","ITALIANO","HOLANDES","CHINES S.",
   "CHINES T.","COREANO","PADRAO CONSOLE"};
   snprintf(dest,cap,"%s",n[e%11]);return;}
  if(row==6||row==7){snprintf(dest,cap,"%s",
   e?mz_str(MZ_STR_ON):mz_str(MZ_STR_OFF));return;}
  if(row==8){static const char*n[]={"FORCAR 4:3","FORCAR 16:9",
   "PADRAO SISTEMA"};
   snprintf(dest,cap,"%s",n[e%3]);return;}
  if(row==9){static const char*n[]={"AUTO","DESLIGADO",
   "DESLIGADO EXT","BAIXO","MEDIO","ALTO"};
   snprintf(dest,cap,"%s",n[e%6]);return;}
  return;}
 if(s==SYSTEM_GC){
  if(row==6){snprintf(dest,cap,"%s",v==0?"AUTO":v==1?"PAL-M":v==2?"NTSC":"PAL50");return;}
  if(row==10){if(!v)snprintf(dest,cap,"AUTO");else snprintf(dest,cap,"%u",v);return;}
  if(row==11){snprintf(dest,cap,"%+d",(int)v-20);return;}
 }
 if(s==SYSTEM_PS1){
  if(row==2){snprintf(dest,cap,"%s",v?"WIISX 4.2.2":"WIISXRX");return;}
  if(row==3){snprintf(dest,cap,"%s",v?"INTERPRETADOR":"DYNAREC");return;}
  if(row==7){const char*names[]={"AUTO","NTSC","PAL","480P"};snprintf(dest,cap,"%s",names[v%4]);return;}
  if(row==8){const char*names[]={"4:3","16:9","16:9 BORDAS"};snprintf(dest,cap,"%s",names[v%3]);return;}
  if(row==10){const char*names[]={"NENHUM","AUTOMÁTICO","SEMPRE"};snprintf(dest,cap,"%s",names[v%3]);return;}
 }
 if(s==SYSTEM_MEDIA&&row==2){snprintf(dest,cap,"%u%%",v);return;}
 if(s==SYSTEM_MEDIA&&row==3){snprintf(dest,cap,"%s",v?"SEM HID / COMPAT (ESTÁVEL)":"COM HID (EXPERIMENTAL)");return;}
 if(s==SYSTEM_MEDIA&&row==4){snprintf(dest,cap,"%s",v?"DIRETO":"NAVEGADOR");return;}
 if(s!=SYSTEM_GC&&s!=SYSTEM_PS1){snprintf(dest,cap,"EXTERNO");return;}
 snprintf(dest,cap,"%s",mz_str(v?MZ_STR_ON:MZ_STR_OFF));
}
int settings_change(Config*c,System s,int row,int dir){
 if(row<0||row>=settings_count(s)||settings_action(s,row))return 0;
 if(row==maizo_standard_row(s)){
  unsigned *v=s==SYSTEM_COUNT?&c->tv_global:&c->tv_module[s];
  unsigned count=s==SYSTEM_COUNT?5:6;
  *v=(*v+count+(dir<0?-1:1))%count;return 1;
 }
 if(s==SYSTEM_COUNT&&row==2){c->force_vi704=!c->force_vi704;return 1;}
 if(s==SYSTEM_COUNT&&row==3){c->video_backend=(c->video_backend+2+(dir<0?-1:1))%2;return 1;}
 if(s==SYSTEM_COUNT&&row==4){
  /* One row, five honest levels: off, 25, 50, 75, 100 percent. */
  static const unsigned levels[]={0,25,50,75,100};
  unsigned cur=c->ui_sounds?c->ui_sound_volume:0;int idx=0;
  for(int i=0;i<5;i++)if(levels[i]<=cur)idx=i;
  idx=(idx+5+(dir<0?-1:1))%5;
  c->ui_sound_volume=levels[idx];
  c->ui_sounds=levels[idx]>0;
  return 1;
 }
 if(s==SYSTEM_COUNT&&row==15){
  c->language=(unsigned)mz_lang_cycle((int)c->language,dir);
  mz_i18n_set_lang((int)c->language);
  return 1;
 }
 if(s==SYSTEM_COUNT&&row>=6&&row<=14){
  unsigned *v=NULL,lim=2,lo=0,hi=0;
  switch(row){
  case 6:v=&c->sort_mode;lim=5;break;
  case 7:v=&c->hide_empty_systems;break;
  case 8:v=&c->cover_source;lim=3;break;
  case 9:v=&c->cover_art;lim=3;break;
  case 10:v=&c->cover_region;lim=5;break;
  case 11:v=&c->input_repeat_delay;lo=8;hi=45;break;
  case 12:v=&c->input_repeat_rate;lo=2;hi=14;break;
  case 13:v=&c->input_deadzone;lo=15;hi=80;break;
  case 14:v=&c->reduce_motion;lim=3;break;
  }
  if(!v)return 0;
  if(hi){ /* bounded numeric: clamp, never wrap past the ends */
   unsigned step=row==13?5:1;
   if(dir<0)*v=*v<=lo+step?lo:*v-step;
   else *v=*v>=hi-step?hi:*v+step;
  }else *v=(*v+lim+(dir<0?-1:1))%lim;
  return 1;
 }
 if((s==SYSTEM_SNES||s==SYSTEM_PS1)&&row>=settings_count(s)-7&&row<settings_count(s)-3){
  unsigned *p=row==settings_count(s)-7?&c->game_x240:row==settings_count(s)-6?&c->game_x480:
             row==settings_count(s)-5?&c->game_w240:&c->game_w480;
  unsigned lo=(row>=settings_count(s)-5)?70:0,hi=(row>=settings_count(s)-5)?130:100;
  if(dir<0)*p=*p<=lo?lo:*p-1;
  else *p=*p>=hi?hi:*p+1;
  return 1;
 }
 if(s==SYSTEM_MEDIA&&row>=5&&row<5+MAIZO_WIIMC_OPTION_COUNT){
  const MaizoWiiMCOption *o=&maizo_wiimc_options[row-5];
  unsigned *v=&c->wiimc_opts[row-5];
  c->wiimc_apply=1;
  if(dir<0)*v=*v<=o->min+o->step-1?o->min:*v-o->step;
  else *v=*v>=o->max-o->step+1?o->max:*v+o->step;
  return 1;
 }
 if(s==SYSTEM_PS1&&row>2)row--;
 unsigned*v=NULL,lim=2;
 if(row==0){v=&c->theme;lim=6;}
 else if(row==1){v=&c->layout;lim=4;}
 else if(s==SYSTEM_WII&&row==2){
  const unsigned ios[]={58,249,250,251,252};int n=1;
  for(int i=0;i<5;i++)if(ios[i]==c->wii_ios){n=i;break;}
  c->wii_ios=ios[(n+5+(dir<0?-1:1))%5];return 1;
 }
 else if(s==SYSTEM_WII&&row==3){v=&c->wii_usb_port;lim=3;}
 else if(s==SYSTEM_WII&&row>=4&&row<=9){
  /* WI-04: cycle inherit + loader enum; mark the profile mask so
   * an explicit HERDAR is also written for inherit-capable fields */
  static const unsigned lims[6]={9,12,3,3,4,7};
  unsigned *fields[6]={&c->wii_video,&c->wii_language,
   &c->wii_ocarina,&c->wii_return,&c->wii_aspect,&c->wii_deflicker};
  v=fields[row-4];lim=lims[row-4];
  c->wii_opts_set|=1u<<(row-4);
 }
 else if(s==SYSTEM_GC)switch(row){
 case 2:v=&c->gc_memcard;break;case 3:v=&c->gc_wide;break;
 case 4:v=&c->gc_cheats;break;case 5:v=&c->gc_skip_ipl;break;
 case 6:v=&c->gc_video;lim=4;break;case 7:v=&c->gc_mc_multi;break;
 case 8:v=&c->gc_native_si;break;case 9:v=&c->gc_rem_limit;break;
 case 10:
  if(dir<0)c->gc_scale=c->gc_scale==0?120:(c->gc_scale<=40?0:c->gc_scale-2);
  else c->gc_scale=c->gc_scale==0?40:(c->gc_scale>=120?0:c->gc_scale+2);
  return 1;
 case 11:c->gc_offset=(c->gc_offset+(dir<0?40:1))%41;return 1;
 }
 else if(s==SYSTEM_PS1)switch(row){
 case 2:v=&c->ps1_engine;break;case 3:v=&c->ps1_interpreter;break;
 case 4:v=&c->ps1_frameskip;break;case 5:v=&c->ps1_audio;break;
 case 6:v=&c->ps1_native;break;case 7:v=&c->ps1_video;lim=4;break;
 case 8:v=&c->ps1_aspect;lim=3;break;case 9:v=&c->ps1_deflicker;break;
 case 10:v=&c->ps1_dither;lim=3;break;case 11:v=&c->ps1_fps;break;
 case 12:v=&c->ps1_limit;break;
 }
 else if(s==SYSTEM_MEDIA&&row==2){
  c->media_volume=dir<0?(c->media_volume>=5?c->media_volume-5:0):(c->media_volume<=95?c->media_volume+5:100);c->wiimc_apply=1;return 1;
 }
 else if(s==SYSTEM_MEDIA&&row==3)v=&c->media_player;
 else if(s==SYSTEM_MEDIA&&row==4)v=&c->media_autoboot;
 if(!v)return 0;
 *v=(*v+lim+(dir<0?-1:1))%lim;return 1;
}

/* Category headers reflect actual supported parameters, not fake sliders. */
const char*settings_category(System s,int row){
 if(row==maizo_standard_row(s))return "SINAL CRT / NÚCLEO";
 if(s==SYSTEM_COUNT&&row==2)return "VÍDEO CRT GLOBAL";
 if(s==SYSTEM_COUNT&&row==3)return mz_str(MZ_STR_RENDERER);
 if(s==SYSTEM_COUNT&&row==4)return mz_str(MZ_STR_UI_SOUND);
 if(row==0||row==1)return mz_str(MZ_STR_APPEARANCE);
 if(s==SYSTEM_COUNT&&row>=6&&row<=7)return mz_str(MZ_STR_LIBRARY);
 if(s==SYSTEM_COUNT&&row>=8&&row<=10)return mz_str(MZ_STR_COVERS);
 if(s==SYSTEM_COUNT&&row>=11&&row<=13)return mz_str(MZ_STR_CONTROLS);
 if(s==SYSTEM_COUNT&&row==14)return mz_str(MZ_STR_ACCESSIBILITY);
 if(s==SYSTEM_COUNT&&row==15)return mz_str(MZ_STR_LANGUAGE);
 if(settings_action(s,row))return mz_str(MZ_STR_TOOLS);
 if((s==SYSTEM_SNES||s==SYSTEM_PS1)&&row>=settings_count(s)-7&&row<settings_count(s)-3)return "VÍDEO JOGO";
 if(s==SYSTEM_PS1&&row>2)row--;
 if(s==SYSTEM_WII)return row==2?"EMULAÇÃO / IOS":
  row==3?"ARMAZENAMENTO":"JOGO WII (USB LOADER GX)";
 if(s==SYSTEM_GC){
  if(row==6||row>=10)return "VÍDEO";
  if(row==8)return mz_str(MZ_STR_CONTROLS);
  if(row==2||row==7)return "SAVES";
  if(row==4)return "CHEATS";
  return "EMULAÇÃO";
 }
 if(s==SYSTEM_PS1){
  if(row==5)return "ÁUDIO";
  if(row>=6)return "VÍDEO / QUALIDADE";
  return "EMULAÇÃO";
 }
 if(s==SYSTEM_MEDIA){
  if(row==2)return "ÁUDIO";
  if(row>=5&&row<5+MAIZO_WIIMC_OPTION_COUNT){
   int i=row-5;
   if(i<=6)return "VÍDEO E ÁUDIO";
   if(i<=16)return "REPRODUÇÃO";
   if(i<=18)return "DVD";
   if(i<=23)return "LEGENDAS";
   return "AVANÇADO WIIMC";
  }
  return "REPRODUÇÃO";
 }
 return "EMULAÇÃO";
}

const char*menu_label(int row,int favorites_only){
 switch(row){
 case 0:return mz_str(MZ_STR_GENERAL_OPTIONS);
 case 1:return mz_str(MZ_STR_SYSTEM_OPTIONS);
 case 2:return mz_str(MZ_STR_GAME_OPTIONS);
 case 3:return mz_str(MZ_STR_COVER_CENTER);
 case 4:return mz_str(MZ_STR_CALIBRATE_CRT);
 case 5:return mz_str(MZ_STR_DIAGNOSTICS);
 case 6:return mz_str(MZ_STR_REINDEX);
 case 7:return mz_str(favorites_only?MZ_STR_SHOW_ALL:MZ_STR_SHOW_FAV_ONLY);
 case 8:return mz_str(MZ_STR_ABOUT);
 case 9:return mz_str(MZ_STR_CLEAN_ORPHAN); /* CP-15, two-step confirm */
 default:return mz_str(MZ_STR_BACK);
 }
}
