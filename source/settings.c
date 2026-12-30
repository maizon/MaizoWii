#include "app.h"
#include <stdio.h>
#include <string.h>
const MaizoWiiMCOption maizo_wiimc_options[MAIZO_WIIMC_OPTION_COUNT]={
 {"videoZoomHor","ZOOM HORIZONTAL",80,120,2,100,MAIZO_WIIMC_PERCENT},
 {"videoZoomVert","ZOOM VERTICAL",80,120,2,100,MAIZO_WIIMC_PERCENT},
 {"videoXshift","POSICAO HORIZONTAL",0,80,1,40,MAIZO_WIIMC_SIGNED},
 {"videoYshift","POSICAO VERTICAL",0,80,1,40,MAIZO_WIIMC_SIGNED},
 {"frameDropping","QUEDA DE QUADROS",0,2,1,1,MAIZO_WIIMC_NUMBER},
 {"cacheFill","CACHE DE VIDEO",5,90,5,30,MAIZO_WIIMC_PERCENT},
 {"audioDelay","ATRASO DO AUDIO",0,80,1,40,MAIZO_WIIMC_TENTHS},
 {"autoResume","RETOMAR VIDEO",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"autoPlayNextVideo","REPRODUCAO SEGUINTE",0,4,1,0,MAIZO_WIIMC_NUMBER},
 {"skipBackward","VOLTAR SEGUNDOS",5,60,5,10,MAIZO_WIIMC_NUMBER},
 {"skipForward","AVANCAR SEGUNDOS",5,120,5,30,MAIZO_WIIMC_NUMBER},
 {"videoFull","VIDEO TELA CHEIA",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"audioNorm","NORMALIZAR AUDIO",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"videoDf","DEFLICKER VIDEO",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"viWidth","VI LARGURA MAXIMA",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"skipLoop","PULAR DEBLOCK",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"interlaceHandle","ENTRELACAMENTO",0,2,1,1,MAIZO_WIIMC_NUMBER},
 {"dvdMenu","MENU DVD",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"dvdDisabled","DESABILITAR DVD",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"subtitleVisibility","MOSTRAR LEGENDAS",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"subtitleDelay","ATRASO LEGENDAS",0,80,1,40,MAIZO_WIIMC_TENTHS},
 {"subtitleSize","TAMANHO LEGENDAS",10,50,1,25,MAIZO_WIIMC_TENTHS_POS},
 {"bold","LEGENDAS EM NEGRITO",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"monofont","FONTE MONOESPACADA",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"doubleStrike","MODO DOUBLE STRIKE",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"tiledRender","RENDERIZACAO TILED",0,2,1,0,MAIZO_WIIMC_NUMBER},
 {"saveExit","SALVAR AO SAIR",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"hideExtensions","OCULTAR EXTENSOES",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"libass","USAR RENDER ASS",0,1,1,1,MAIZO_WIIMC_BOOL},
 {"force576p","FORCAR 576P",0,1,1,0,MAIZO_WIIMC_BOOL},
 {"playOrder","ORDEM DAS MUSICAS",0,4,1,0,MAIZO_WIIMC_NUMBER},
 {"nativeLoops","LOOPS NATIVOS",0,8,1,1,MAIZO_WIIMC_NUMBER},
 {"onlineCacheFill","CACHE ONLINE",5,90,5,20,MAIZO_WIIMC_PERCENT},
 {"screensaverArt","CAPAS NA PROTECAO",0,4,1,0,MAIZO_WIIMC_NUMBER},
 {"rumble","VIBRACAO WIIMOTE",0,1,1,1,MAIZO_WIIMC_BOOL},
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
  case 15:return 3; /* controller diagnostic */
  case 16:return 1; /* covers */
  case 17:return 2; /* calibration */
  case 18:return 4; /* reindex */
  case 19:return 5; /* info/credits */
  case 20:return 6; /* reset defaults */
  case 21:return 7; /* back */
  default:return 0;
  }
 }
 if(row==settings_count(s)-3)return 1;
 if(row==settings_count(s)-2)return 2;
 if(row==settings_count(s)-1)return 7;
 return 0;
}
int settings_count(System s){
 switch(s){case SYSTEM_COUNT:return 22;case SYSTEM_WII:return 8;case SYSTEM_GC:return 16;
 case SYSTEM_PS1:return 21;case SYSTEM_SNES:return 10;
 case SYSTEM_MEDIA:return 9+MAIZO_WIIMC_OPTION_COUNT;
 case SYSTEM_HB:return 5;default:return 6;}
}
const char*settings_label(System s,int row){
 if(row==0)return "TEMA";
 if(row==maizo_standard_row(s))return "PADRAO DE VIDEO / TV";
 if(s==SYSTEM_COUNT&&row==3)return "RENDERIZADOR GRAFICO";
 if(s==SYSTEM_COUNT&&row==4)return "SOM DA INTERFACE (VOLUME)";
 if(s==SYSTEM_COUNT)switch(row){
 case 6:return "ORDENACAO DA BIBLIOTECA";
 case 7:return "OCULTAR SISTEMAS VAZIOS";
 case 8:return "CAPAS: FONTE PREFERIDA";
 case 9:return "CAPAS: TIPO DE IMAGEM";
 case 10:return "CAPAS: REGIAO PRIORITARIA";
 case 11:return "CONTROLE: ATRASO DA REPETICAO";
 case 12:return "CONTROLE: VELOCIDADE REPETICAO";
 case 13:return "CONTROLE: ZONA MORTA ANALOGICO";
 case 14:return "ACESSIBILIDADE MOVIMENTO/TEXTO";
 case 15:return "DIAGNOSTICO DE CONTROLES";
 case 16:return "GERENCIAR CAPAS";
 case 17:return "CALIBRAR TELA MAIZO";
 case 18:return "REINDEXAR BIBLIOTECA";
 case 19:return "INFORMACOES E CREDITOS";
 case 20:return "RESTAURAR PADROES";
 case 21:return "VOLTAR";
 }
 if(s==SYSTEM_MEDIA&&row>=5&&row<5+MAIZO_WIIMC_OPTION_COUNT)
  return maizo_wiimc_options[row-5].label;
 if(row==1)return "LAYOUT";
 if(s==SYSTEM_COUNT&&row==2)return "FORCAR VI 704 - MODULOS COMPATIVEIS";
 if(row==settings_count(s)-1)return "VOLTAR";
 if(row==settings_count(s)-2)return "CALIBRAR TELA MAIZO";
 if(row==settings_count(s)-3)return s==SYSTEM_MEDIA||s==SYSTEM_HB?"REINDEXAR BIBLIOTECA":"GERENCIAR CAPAS";
 if((s==SYSTEM_SNES||s==SYSTEM_PS1)&&row>=settings_count(s)-7&&row<settings_count(s)-3){
  static const char*labels[]={"JOGO 240P: HORIZONTAL","JOGO 480I: HORIZONTAL","JOGO 240P: LARGURA","JOGO 480I: LARGURA"};
  return labels[row-(settings_count(s)-7)];
 }
 static const char*wii[]={"IOS INICIAL DO LOADER","PORTA USB"};
 static const char*gc[]={"MEMORY CARD EMULADA","WIDESCREEN","CHEATS","SKIP IPL","VIDEO GAMECUBE","MEMCARD MULTI","CONTROLE GC NATIVO","REMOVE LIMIT","LARGURA GC (MAIZOGAMECUBE)","POSICAO HORIZONTAL GC"};
 static const char*ps[]={"NUCLEO PS1","CPU (INTERP/DYNAREC)","FRAME SKIP","AUDIO","SAIDA NATIVA 240P","MODO DE VIDEO","PROPORCAO","DEFLICKER","DITHERING","MOSTRAR FPS","LIMITAR FPS"};
 int n=row-(s==SYSTEM_PS1?3:2);
 if(s==SYSTEM_WII&&n>=0&&n<2)return wii[n];
 if(s==SYSTEM_GC&&n>=0&&n<10)return gc[n];
 if(s==SYSTEM_PS1&&n>=0&&n<11)return ps[n];
 if(s==SYSTEM_MEDIA&&row==2)return "VOLUME (MODULO PATCHED)";
 if(s==SYSTEM_MEDIA&&row==3)return "WIIMC: VERSAO";
 if(s==SYSTEM_MEDIA&&row==4)return "WIIMC: ABRIR VIDEO";
 return "OPCOES DO MODULO ORIGINAL";
}
static unsigned get(const Config*c,System s,int row){
 if(row==0)return c->theme;if(row==1)return c->layout;
 if(s==SYSTEM_COUNT&&row==2)return c->force_vi704;
 if(s==SYSTEM_COUNT&&row==3)return c->video_backend;
 if(s==SYSTEM_COUNT&&row==4)return c->ui_sounds;
 if(s==SYSTEM_COUNT)switch(row){
 case 6:return c->sort_mode;case 7:return c->hide_empty_systems;
 case 8:return c->cover_source;case 9:return c->cover_art;
 case 10:return c->cover_region;case 11:return c->input_repeat_delay;
 case 12:return c->input_repeat_rate;case 13:return c->input_deadzone;case 14:return c->reduce_motion;
 default:break;
 }
 if(row==maizo_standard_row(s))
  return s==SYSTEM_COUNT?c->tv_global:c->tv_module[s];
 if(s==SYSTEM_WII)return row==2?c->wii_ios:c->wii_usb_port;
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
  static const char *const module_names[]={"HERDAR GLOBAL","AUTO","NTSC","PAL50","PAL60","PAL-M"};
  unsigned v=s==SYSTEM_COUNT?c->tv_global:c->tv_module[s];
  snprintf(dest,cap,"%s",s==SYSTEM_COUNT?global_names[v%5]:module_names[v%6]);
  return;
 }
 if(settings_action(s,row)==7){snprintf(dest,cap,"A / B");return;}
 if(settings_action(s,row)){snprintf(dest,cap,"ABRIR");return;}
 if(s==SYSTEM_COUNT&&row>=6&&row<=14){
  unsigned v=get(c,s,row);
  if(row==6){const char*n[]={"NOME A-Z","FAVORITOS PRIMEIRO","ANO + NOME","RECENTES PRIMEIRO","REGIAO + NOME"};
   snprintf(dest,cap,"%s",n[v%5]);return;}
  if(row==14){const char*n[]={"NORMAL","CALMO","CALMO + TEXTO GRANDE"};snprintf(dest,cap,"%s",n[v%3]);return;}
  if(row==7){snprintf(dest,cap,"%s",v?"SIM":"NAO");return;}
  if(row==8){const char*n[]={"AUTO","GAMETDB","LIBRETRO"};
   snprintf(dest,cap,"%s",n[v%3]);return;}
  if(row==9){const char*n[]={"FRONTAL","COMPLETA / SNAP","3D / TITULO"};
   snprintf(dest,cap,"%s",n[v%3]);return;}
  if(row==10){const char*n[]={"AUTO","BR/PT","USA","EUROPA","JAPAO"};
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
  if(!v||!c->ui_sound_volume)snprintf(dest,cap,"DESLIGADO");
  else snprintf(dest,cap,"%u%%",c->ui_sound_volume);
  return;
 }
 if(s==SYSTEM_COUNT&&row==3){
  snprintf(dest,cap,"%s",v?"GX (PADRAO)":"VI SEGURO");
  return;
 }
 if(s==SYSTEM_PS1&&row>2)row--;
 if(s==SYSTEM_MEDIA&&row>=5&&row<5+MAIZO_WIIMC_OPTION_COUNT){
  const MaizoWiiMCOption *o=&maizo_wiimc_options[row-5];
  unsigned value=c->wiimc_opts[row-5];
  if(o->type==MAIZO_WIIMC_BOOL)snprintf(dest,cap,"%s",value?"SIM":"NAO");
  else if(o->type==MAIZO_WIIMC_PERCENT)snprintf(dest,cap,"%u%%",value);
  else if(o->type==MAIZO_WIIMC_SIGNED)snprintf(dest,cap,"%+d",(int)value-40);
  else if(o->type==MAIZO_WIIMC_TENTHS)snprintf(dest,cap,"%+.1f",((int)value-40)/10.0);
  else if(o->type==MAIZO_WIIMC_TENTHS_POS)snprintf(dest,cap,"%.1f",value/10.0);
  else snprintf(dest,cap,"%u",value);
  return;
 }
 if(row==0){const char*themes[]={"VIOLETA","TURQUESA","CORAL","GRAFITE","OLED","CLASSICO"};snprintf(dest,cap,"%s",themes[v%6]);return;}
 if(row==1){const char *layouts[]={"GRADE","LISTA","MODERNO","ORIGINAL"};snprintf(dest,cap,"%s",layouts[v%4]);return;}
 if(s==SYSTEM_COUNT&&row==2){snprintf(dest,cap,"%s",v?"LIGADO":"DESLIGADO");return;}
 if(s==SYSTEM_WII){if(row==2)snprintf(dest,cap,"IOS %u",v);
  else if(v==2)snprintf(dest,cap,"AMBAS / AUTO");
  else snprintf(dest,cap,"USB %u",v);return;}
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
  if(row==10){const char*names[]={"NENHUM","AUTOMATICO","SEMPRE"};snprintf(dest,cap,"%s",names[v%3]);return;}
 }
 if(s==SYSTEM_MEDIA&&row==2){snprintf(dest,cap,"%u%%",v);return;}
 if(s==SYSTEM_MEDIA&&row==3){snprintf(dest,cap,"%s",v?"SEM HID / COMPAT (ESTAVEL)":"COM HID (EXPERIMENTAL)");return;}
 if(s==SYSTEM_MEDIA&&row==4){snprintf(dest,cap,"%s",v?"DIRETO":"NAVEGADOR");return;}
 if(s!=SYSTEM_GC&&s!=SYSTEM_PS1){snprintf(dest,cap,"EXTERNO");return;}
 snprintf(dest,cap,"%s",v?"LIGADO":"DESLIGADO");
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
 if(row==maizo_standard_row(s))return "SINAL CRT / NUCLEO";
 if(s==SYSTEM_COUNT&&row==2)return "VIDEO CRT GLOBAL";
 if(s==SYSTEM_COUNT&&row==3)return "RENDERIZACAO";
 if(s==SYSTEM_COUNT&&row==4)return "AUDIO DA INTERFACE";
 if(row==0||row==1)return "APARENCIA";
 if(s==SYSTEM_COUNT&&row>=6&&row<=7)return "BIBLIOTECA";
 if(s==SYSTEM_COUNT&&row>=8&&row<=10)return "CAPAS";
 if(s==SYSTEM_COUNT&&row>=11&&row<=13)return "CONTROLES";
 if(s==SYSTEM_COUNT&&row==14)return "ACESSIBILIDADE";
 if(settings_action(s,row))return "FERRAMENTAS";
 if((s==SYSTEM_SNES||s==SYSTEM_PS1)&&row>=settings_count(s)-7&&row<settings_count(s)-3)return "VIDEO JOGO";
 if(s==SYSTEM_PS1&&row>2)row--;
 if(s==SYSTEM_WII)return row==2?"EMULACAO / IOS":"ARMAZENAMENTO";
 if(s==SYSTEM_GC){
  if(row==6||row>=10)return "VIDEO";
  if(row==8)return "CONTROLES";
  if(row==2||row==7)return "SAVES";
  if(row==4)return "CHEATS";
  return "EMULACAO";
 }
 if(s==SYSTEM_PS1){
  if(row==5)return "AUDIO";
  if(row>=6)return "VIDEO / QUALIDADE";
  return "EMULACAO";
 }
 if(s==SYSTEM_MEDIA){
  if(row==2)return "AUDIO";
  if(row>=5&&row<5+MAIZO_WIIMC_OPTION_COUNT){
   int i=row-5;
   if(i<=6)return "VIDEO E AUDIO";
   if(i<=16)return "REPRODUCAO";
   if(i<=18)return "DVD";
   if(i<=23)return "LEGENDAS";
   return "AVANCADO WIIMC";
  }
  return "REPRODUCAO";
 }
 return "EMULACAO";
}

const char*menu_label(int row,int favorites_only){
 switch(row){
 case 0:return "OPCOES GERAIS DO FRONTEND";
 case 1:return "OPCOES DESTE SISTEMA";
 case 2:return "OPCOES DESTE JOGO";
 case 3:return "CENTRAL DE CAPAS";
 case 4:return "CALIBRAR TELA / CRT";
 case 5:return "DIAGNOSTICO DE CONTROLES";
 case 6:return "REINDEXAR BIBLIOTECA";
 case 7:return favorites_only?"MOSTRAR TODOS OS JOGOS":"MOSTRAR SO FAVORITOS";
 case 8:return "INFORMACOES E CREDITOS";
 case 9:return "LIMPAR CACHE ORFAO"; /* CP-15, two-step confirm */
 default:return "VOLTAR";
 }
}
