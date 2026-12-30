#include "app.h"
#include "launch_args.h"
#include "ps1_cue.h"
#include "hostile_guard.h"
#include "launch_watchdog.h"
#include "media_gate.h"
#include "wii_game_options.h"
#include <gccore.h>
#include <ogcsys.h>
#include <ogc/machine/processor.h>
#include <sys/stat.h>
#include <fat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <malloc.h>
#include <stdint.h>
#include <dirent.h>
/* Nintendont config layout/constants: fix94/nintendont common/include/CommonConfig.h,
 * GPL-2.0. WiiSXRX argv autoboot: niuus/WiiSXRX Gamecube/GamecubeMain.cpp. */
#define NIN_CFG_MAGIC 0x01070CF6u
#define NIN_CFG_VERSION 0x0000000Bu
#define NIN_CFG_AUTO_BOOT (1u<<7)
#define NIN_CFG_MEMCARDEMU (1u<<3)
#define NIN_CFG_FORCE_WIDE (1u<<5)
#define NIN_CFG_CHEATS (1u<<0)
#define NIN_CFG_SKIP_IPL (1u<<18)
#define NIN_CFG_USB (1u<<10)
#define NIN_CFG_MC_MULTI (1u<<13)
#define NIN_CFG_NATIVE_SI (1u<<14)
#define NIN_CFG_REMLIMIT (1u<<8)
typedef struct {
 u32 Magicbytes,Version,Config,VideoMode,Language;
 char GamePath[255],CheatPath[255];
 u32 MaxPads,GameID;
 u8 MemCardBlocks; s8 VideoScale,VideoOffset;u8 NetworkProfile;
 u32 WiiUGamepadSlot;
} NIN_CFG;
/* Compile-time layout check against fix94/Nintendont CommonConfig.h v0x0B. */
typedef char MaizoNinCfgSizeCheck[(sizeof(NIN_CFG)==548)?1:-1];
static int file_exists(const char*p){FILE*f=fopen(p,"rb");if(!f)return 0;fclose(f);return 1;}
/* Every system has its own executable; emulators are not merged into the frontend. */
static const char*paths[SYSTEM_COUNT][10]={
 {"usb:/apps/usbloader_gx/boot.dol","sd:/apps/usbloader_gx/boot.dol","usb:/maizo/modules/usbloader_gx/boot.dol","sd:/maizo/modules/usbloader_gx/boot.dol"},
 /* MaizoGameCube (repo maizon/MaizoNintendont) is the PERMANENT default
  * GameCube engine. Stock Nintendont paths stay LAST as a documented
  * legacy fallback only when no MaizoGameCube DOL exists. */
 {"usb:/apps/MaizoGameCube/boot.dol","sd:/apps/MaizoGameCube/boot.dol",
  "usb:/maizo/modules/maizogamecube/boot.dol","sd:/maizo/modules/maizogamecube/boot.dol",
  "usb:/apps/MaizoNintendont/boot.dol","sd:/apps/MaizoNintendont/boot.dol",
  "usb:/apps/Maizo/boot.dol","sd:/apps/Maizo/boot.dol",
  "usb:/apps/Nintendont/boot.dol","sd:/apps/Nintendont/boot.dol"},
 {"usb:/apps/WiiSXRX/boot.dol","sd:/apps/WiiSXRX/boot.dol","usb:/maizo/modules/wiisxrx/boot.dol","sd:/maizo/modules/wiisxrx/boot.dol"},
 {"usb:/apps/snes9xgx/boot.dol","sd:/apps/snes9xgx/boot.dol","usb:/maizo/modules/snes9xgx/boot.dol","sd:/maizo/modules/snes9xgx/boot.dol"},
 {"usb:/apps/fceugx/boot.dol","sd:/apps/fceugx/boot.dol","usb:/maizo/modules/fceugx/boot.dol","sd:/maizo/modules/fceugx/boot.dol"},
 {"usb:/apps/vbagx/boot.dol","sd:/apps/vbagx/boot.dol","usb:/maizo/modules/vbagx/boot.dol","sd:/maizo/modules/vbagx/boot.dol"},
 {"usb:/apps/vbagx/boot.dol","sd:/apps/vbagx/boot.dol","usb:/maizo/modules/vbagx/boot.dol","sd:/maizo/modules/vbagx/boot.dol"},
 {"usb:/apps/WiiMC/boot.dol","sd:/apps/WiiMC/boot.dol","usb:/maizo/modules/wiimc/boot.dol","sd:/maizo/modules/wiimc/boot.dol"},
  {NULL,NULL,NULL,NULL} /* HB path = executable. */
};
static const char*ps1_wiisx_paths[]={
 "usb:/apps/WiiSX/boot.dol","sd:/apps/WiiSX/boot.dol",
 "usb:/apps/wiiSX/boot.dol","sd:/apps/wiiSX/boot.dol",
 "usb:/maizo/modules/wiisx/boot.dol","sd:/maizo/modules/wiisx/boot.dol"
};
static const char*resolve_media_official(void){
 static const char*paths[]={"usb:/apps/WiiMC-official/boot.dol","sd:/apps/WiiMC-official/boot.dol"};
 for(unsigned i=0;i<sizeof(paths)/sizeof(paths[0]);i++)
  if(file_exists(paths[i]))return paths[i];
 return NULL;
}
/* Candidate paths are ordered in tiers, each tier a (usb,sd) pair:
 * apps/<modulo> before maizo/modules/<modulo>, and for GameCube
 * MaizoGameCube tiers before the legacy Nintendont tiers. Within a tier
 * prefer the device that owns the game, so a stale official DOL left on
 * the other device never shadows the bundled/adapted DOL installed next
 * to the games. Tier order itself never changes: preferring the game
 * device must not let stock Nintendont on SD beat MaizoGameCube on USB. */
static const char*resolve_tiered(const char*const*list,int count,int prefer_sd){
 for(int tier=0;tier*2<count;tier++){
  int first=tier*2+(prefer_sd?1:0),second=tier*2+(prefer_sd?0:1);
  if(first<count&&list[first]&&file_exists(list[first]))return list[first];
  if(second<count&&list[second]&&file_exists(list[second]))return list[second];
 }
 return NULL;
}
static const char*resolve_ps1_wiisx(void){
 return resolve_tiered(ps1_wiisx_paths,
  (int)(sizeof(ps1_wiisx_paths)/sizeof(ps1_wiisx_paths[0])),0);
}
static const char*resolve_ps1_wiisx_for(const Game*g){
 return resolve_tiered(ps1_wiisx_paths,
  (int)(sizeof(ps1_wiisx_paths)/sizeof(ps1_wiisx_paths[0])),
  g&&!strncmp(g->path,"sd:",3));
}
static const char*resolve(System sys){if(sys<0||sys>=SYSTEM_COUNT||sys==SYSTEM_HB)return NULL;
 return resolve_tiered(paths[sys],10,0);}
static const char*resolve_for(const Game*g){
 if(!g||g->system<0||g->system>=SYSTEM_COUNT||g->system==SYSTEM_HB)return NULL;
 return resolve_tiered(paths[g->system],10,!strncmp(g->path,"sd:",3));
}
/* Folder the bundle installs each module into, for an actionable
 * "module missing" error instead of a dead end. */
static const char*module_folder(System sys,const Config*c){
 switch(sys){
 case SYSTEM_WII:return "usbloader_gx";case SYSTEM_GC:return "MaizoGameCube";
 case SYSTEM_PS1:return c&&c->ps1_engine?"WiiSX":"WiiSXRX";
 case SYSTEM_SNES:return "snes9xgx";case SYSTEM_NES:return "fceugx";
 case SYSTEM_GBA:case SYSTEM_GB:return "vbagx";case SYSTEM_MEDIA:return "WiiMC";
 default:return "maizo";
 }
}
/* Availability is an explicit snapshot, NOT repeated fopen() operations
 * from every home card on every video frame (FAT/USB can block for ms). */
static unsigned char modules_present[SYSTEM_COUNT];
static int modules_scanned=0;
static int alternate_ps1=0,alternate_media=0,ps1_bios=0;
static unsigned maizo_effective_tv_standard(const Config*,System);
void module_refresh_available(void){
 for(int i=0;i<SYSTEM_COUNT;i++)
  modules_present[i]=i==SYSTEM_HB?1:resolve((System)i)!=NULL;
 alternate_ps1=resolve_ps1_wiisx()!=NULL;
 /* PS1 BIOS presence snapshot (PS-04): user-supplied only, never
  * bundled/distributed. Common WiiSX/WiiSXRX locations/names. */
 {static const char*bios_paths[]={
   "usb:/wiisxrx/bios/scph1001.bin","sd:/wiisxrx/bios/scph1001.bin",
   "usb:/wiisx/bios/scph1001.bin","sd:/wiisx/bios/scph1001.bin",
   "usb:/ps1/bios/scph1001.bin","sd:/ps1/bios/scph1001.bin",
   "usb:/wiisxrx/scph1001.bin","sd:/wiisxrx/scph1001.bin"};
  ps1_bios=0;
  for(unsigned i=0;i<sizeof(bios_paths)/sizeof(bios_paths[0]);i++){
   FILE*bf=fopen(bios_paths[i],"rb");
   if(bf){fclose(bf);ps1_bios=1;break;}
  }
 }
 alternate_media=resolve_media_official()!=NULL;
 modules_scanned=1;
}
/* Cache the actual selected engine, not just the default. The UI is drawn
 * every video frame: never fopen() modules from a detail panel or home tile. */
int module_variant_available(System sys,const Config*c){
 if(sys<0||sys>=SYSTEM_COUNT)return 0;
 if(!modules_scanned)module_refresh_available();
 if(sys==SYSTEM_PS1&&c&&c->ps1_engine)return alternate_ps1;
 if(sys==SYSTEM_MEDIA&&c){
  /* MD-03 gate: stable default never reports the adapted player as
   * available (its DSI is unmapped, docs/REGISTRO_CRASHES.md); the
   * adapted DOL only counts under the experimental opt-in. A forced
   * TV standard the official DOL ignores is declared, not "fixed"
   * by silently switching to the crashing player. */
  MzMediaDecision d=mz_media_gate(c->media_player,c->media_autoboot,
   maizo_effective_tv_standard(c,SYSTEM_MEDIA)!=0,
   alternate_media,modules_present[sys]);
  return d.engine!=MZ_MEDIA_NONE;
 }
 return modules_present[sys];
}
int ps1_bios_present(void){if(!modules_scanned)module_refresh_available();return ps1_bios;}
int module_available(System sys){
 if(sys<0||sys>=SYSTEM_COUNT)return 0;
 if(!modules_scanned)module_refresh_available();
 if(sys==SYSTEM_PS1)return modules_present[sys]||alternate_ps1;
 if(sys==SYSTEM_MEDIA)return modules_present[sys]||alternate_media;
 return modules_present[sys];
}
const char*system_title(System sys){
 switch(sys){
 case SYSTEM_WII:return "NINTENDO WII";case SYSTEM_GC:return "GAMECUBE";
 case SYSTEM_PS1:return "PLAYSTATION 1";case SYSTEM_SNES:return "SUPER NINTENDO";
 case SYSTEM_NES:return "NINTENDO NES";case SYSTEM_GBA:return "GAME BOY ADVANCE";
 case SYSTEM_GB:return "GAME BOY / COLOR";case SYSTEM_MEDIA:return "FILMES E MUSICAS";case SYSTEM_HB:return "HOMEBREWS";
 default:return "DESCONHECIDO";
 }
}
const char*module_name(System sys){
 switch(sys){
 case SYSTEM_WII:return "USB LOADER GX";case SYSTEM_GC:return "MAIZOGAMECUBE";
 case SYSTEM_PS1:return "WIISXRX / WIISX 4.2.2";case SYSTEM_SNES:return "SNES9X GX";
 case SYSTEM_NES:return "FCE ULTRA GX";case SYSTEM_GBA:case SYSTEM_GB:return "VBA GX";
 case SYSTEM_MEDIA:return "WIIMC-SSLC";case SYSTEM_HB:return "HOMEBREW CHANNEL";default:return "SEM MÓDULO";
 }
}
/* Nintendont's LoadNinCFG() reads /nincfg.bin from its PRIMARY device,
 * which may be SD even when the game is on USB.  As a fallback for loaders
 * that fail to transport the binary argv, write the same game config to
 * both mounted roots.  argv[1] is still the primary launch contract.
 * Each write is best effort and never prevents a valid argv boot. */
static int maizo_write_nincfg_path(const NIN_CFG *n,const char *dest){
 char tmp[128],backup[128];
 snprintf(tmp,sizeof(tmp),"%s.tmp",dest);
 snprintf(backup,sizeof(backup),"%s.maizobak",dest);
 FILE*f=fopen(tmp,"wb");
 if(!f)return 0;
 int ok=fwrite(n,1,sizeof(*n),f)==sizeof(*n);
 if(fclose(f))ok=0;
 if(!ok){remove(tmp);return 0;}
 if(rename(tmp,dest)==0){
  FILE *readback=fopen(dest,"rb");
  if(!readback)return 0;
  NIN_CFG stored;int verified=fread(&stored,1,sizeof(stored),readback)==sizeof(stored)&&
                          !memcmp(&stored,n,sizeof(stored));
  fclose(readback);return verified;
 }
 remove(backup);
 if(rename(dest,backup)!=0){remove(tmp);return 0;}
 if(rename(tmp,dest)==0){
  FILE *readback=fopen(dest,"rb");
  NIN_CFG stored;int verified=readback&&
    fread(&stored,1,sizeof(stored),readback)==sizeof(stored)&&
    !memcmp(&stored,n,sizeof(stored));
  if(readback)fclose(readback);
  if(verified){remove(backup);return 1;}
  remove(dest);rename(backup,dest);return 0;
 }
 rename(backup,dest);remove(tmp);return 0;
}
static int maizo_write_nincfg_root(const NIN_CFG *n,const char *root){
 char dest[128],dir[96];
 int ok=0;
 char mounted[12];snprintf(mounted,sizeof(mounted),"%s:/",root);
 DIR*d=opendir(mounted);if(!d)return 0;closedir(d);
 /* Root is the primary Nintendont location. */
 snprintf(dest,sizeof(dest),"%s:/nincfg.bin",root);
 ok|=maizo_write_nincfg_path(n,dest);
 /* Also write to common app folders so Nintendont finds the same config
  * regardless of where it was launched from. Build each path directly
  * from the short root token so no nested snprintf can truncate it. */
 snprintf(dir,sizeof(dir),"%s:/apps",root); mkdir(dir,0777);
 snprintf(dir,sizeof(dir),"%s:/apps/MaizoGameCube",root); mkdir(dir,0777);
 snprintf(dest,sizeof(dest),"%s:/apps/MaizoGameCube/nincfg.bin",root);
 ok|=maizo_write_nincfg_path(n,dest);
 snprintf(dir,sizeof(dir),"%s:/apps/MaizoNintendont",root); mkdir(dir,0777);
 snprintf(dest,sizeof(dest),"%s:/apps/MaizoNintendont/nincfg.bin",root);
 ok|=maizo_write_nincfg_path(n,dest);
 snprintf(dir,sizeof(dir),"%s:/apps/Nintendont",root); mkdir(dir,0777);
 snprintf(dest,sizeof(dest),"%s:/apps/Nintendont/nincfg.bin",root);
 ok|=maizo_write_nincfg_path(n,dest);
 snprintf(dir,sizeof(dir),"%s:/apps/nintendont",root); mkdir(dir,0777);
 snprintf(dest,sizeof(dest),"%s:/apps/nintendont/nincfg.bin",root);
 ok|=maizo_write_nincfg_path(n,dest);
 return ok;
}
/* Game profile overrides module selection; zero means use global default. */
static unsigned maizo_effective_tv_standard(const Config *c,System sys){
 if(!c||sys<0||sys>=SYSTEM_COUNT)return 0;
 unsigned selected=c->tv_module[sys];
 return selected<=5 && selected ? selected-1 : (c->tv_global<=4?c->tv_global:0);
}
/* Nintendont /nincfg.bin is a single active configuration, NOT a
 * database of per-game settings. Preserve its unexposed options, sync
 * frontend GC settings immediately, and use game profiles for overrides.
 * NO autoboot in a menu-settings save: only launching a title sets it. */
static int maizo_read_nincfg_file(const char *path,NIN_CFG*out){
 FILE*f=fopen(path,"rb");if(!f)return 0;
 NIN_CFG n;int ok=fread(&n,1,sizeof(n),f)==sizeof(n);
 fclose(f);
 if(!ok||n.Magicbytes!=NIN_CFG_MAGIC||n.Version!=NIN_CFG_VERSION||
    n.MaxPads>4)return 0;
 *out=n;return 1;
}
static int maizo_read_nincfg_root(const char *root,NIN_CFG*out){
 char path[96];
 snprintf(path,sizeof(path),"%s:/nincfg.bin",root);
 if(maizo_read_nincfg_file(path,out))return 1;
 snprintf(path,sizeof(path),"%s:/apps/MaizoGameCube/nincfg.bin",root);
 if(maizo_read_nincfg_file(path,out))return 1;
 snprintf(path,sizeof(path),"%s:/apps/MaizoNintendont/nincfg.bin",root);
 if(maizo_read_nincfg_file(path,out))return 1;
 snprintf(path,sizeof(path),"%s:/apps/Nintendont/nincfg.bin",root);
 if(maizo_read_nincfg_file(path,out))return 1;
 snprintf(path,sizeof(path),"%s:/apps/nintendont/nincfg.bin",root);
 if(maizo_read_nincfg_file(path,out))return 1;
 return 0;
}
static int maizo_build_nincfg(const Game*g,const Config*c,NIN_CFG*out,int autoboot){
 if(!c||!out)return 0;
 NIN_CFG n;
 if(!maizo_read_nincfg_root(g&&!strncmp(g->path,"sd:",3)?"sd":"usb",&n)&&
    !maizo_read_nincfg_root("sd",&n)&&
    !maizo_read_nincfg_root("usb",&n)){
  memset(&n,0,sizeof(n));
  n.Magicbytes=NIN_CFG_MAGIC;n.Version=NIN_CFG_VERSION;
  n.Language=0xFFFFFFFFu;n.MaxPads=4;n.MemCardBlocks=2;
 }
 const u32 owned=NIN_CFG_AUTO_BOOT|NIN_CFG_MEMCARDEMU|NIN_CFG_FORCE_WIDE|
       NIN_CFG_CHEATS|NIN_CFG_SKIP_IPL|NIN_CFG_MC_MULTI|
       NIN_CFG_NATIVE_SI|NIN_CFG_REMLIMIT;
 n.Config &= ~owned;
 n.Config|=(c->gc_memcard?NIN_CFG_MEMCARDEMU:0)|
          (c->gc_wide?NIN_CFG_FORCE_WIDE:0)|
          (c->gc_cheats?NIN_CFG_CHEATS:0)|
          (c->gc_skip_ipl?NIN_CFG_SKIP_IPL:0)|
          (c->gc_mc_multi?NIN_CFG_MC_MULTI:0)|
          (c->gc_native_si?NIN_CFG_NATIVE_SI:0)|
          (c->gc_rem_limit?NIN_CFG_REMLIMIT:0);
 if(autoboot)n.Config|=NIN_CFG_AUTO_BOOT;
 n.VideoMode=0; /* AUTO resets a previously forced standard. */
 if(c->gc_video==1)n.VideoMode=0x00010000u|8u; /* MPAL */
 if(c->gc_video==2)n.VideoMode=0x00010000u|4u; /* NTSC */
 if(c->gc_video==3)n.VideoMode=0x00010000u|1u; /* PAL50 */
 unsigned tv=maizo_effective_tv_standard(c,SYSTEM_GC);
 if(tv==1)n.VideoMode=0x00010000u|4u;
 else if(tv==2)n.VideoMode=0x00010000u|1u;
 else if(tv==3)n.VideoMode=0x00010000u|2u;
 else if(tv==4)n.VideoMode=0x00010000u|8u;
 unsigned width_pct=c->video_w*c->game_w480/100u;
 int scale=c->force_vi704?104:
   ((c->gc_scale>=40&&c->gc_scale<=120)?(int)c->gc_scale:0);
 if(!scale&&width_pct>100u){
  scale=40+(int)(width_pct-100u)*4;
  if(scale>120)scale=120;
  if(scale&1)scale--;
 }
 n.VideoScale=(s8)scale;
 int x=(int)c->video_x-50+(int)c->game_x480-50+
       (int)(c->gc_offset<=40?c->gc_offset:20)-20;
 if(x< -20)x=-20;if(x>20)x=20;
 n.VideoOffset=(s8)x;
 if(g){
  if(g->system!=SYSTEM_GC||
     !maizo_gc_relative_path(g->path,n.GamePath,sizeof(n.GamePath)))return 0;
  n.Config=(n.Config&~NIN_CFG_USB)|
           (!strncmp(g->path,"usb:",4)?NIN_CFG_USB:0);
  n.GameID=0;
  if(strlen(g->id)>=4)memcpy(&n.GameID,g->id,4);
 }
 *out=n;return 1;
}
static int save_nincfg(const Game*g,const Config*c,NIN_CFG*out){
 NIN_CFG n;
 if(!maizo_build_nincfg(g,c,&n,1))return 0;
 if(out)*out=n;
 int a=maizo_write_nincfg_root(&n,(n.Config&NIN_CFG_USB)?"usb":"sd");
 int b=maizo_write_nincfg_root(&n,(n.Config&NIN_CFG_USB)?"sd":"usb");
 return a||b;
}
/* Called when settings are changed or committed, even if no GC title is
 * launched. Users can then open Nintendont's own settings and see the same
 * persisted flags/video/geometry values. Never autostart an old game. */
int module_sync_maizogamecube(const Config*c,const Game*g){
 NIN_CFG n;
 if(!maizo_build_nincfg(g,c,&n,0))return 0;
 int a=maizo_write_nincfg_root(&n,(n.Config&NIN_CFG_USB)?"usb":"sd");
 int b=maizo_write_nincfg_root(&n,(n.Config&NIN_CFG_USB)?"sd":"usb");
 return a||b;
}

/* WI-04: merge effective per-game Wii options into the loader's
 * GXGameSettings.cfg before handoff. The loader argv accepts only
 * ID/IOS/port/sdmode; video/language/ocarina/return/aspect/
 * deflicker exist only in that file (CGameSettings::Load runs
 * before quick-boot). Nothing set = file untouched, so values the
 * user chose in the GX menu itself stand. A set option that cannot
 * reach the loader is a launch error, never a decorative row.
 * Config dir mirrors CSettings::FindConfig order: the initial
 * sd:/apps/usbloader_gx first, then usb:. Only an existing folder
 * is used; creating one could hijack the loader's config home. */
int wii_game_options_sync(const Game*g,const Config*c,
                          char*error,size_t cap){
 if(!g||!c||g->system!=SYSTEM_WII)return 1;
 unsigned enc[6]={c->wii_video,c->wii_language,c->wii_ocarina,
  c->wii_return,c->wii_aspect,c->wii_deflicker};
 unsigned mask=mz_wii_opts_effective_mask(enc,c->wii_opts_set);
 if(!mask)return 1;
 if(strlen(g->id)!=6){
  snprintf(error,cap,"Opcoes Wii (GX) precisam do ID6 do jogo");
  return 0;
 }
 MzWiiOpts opts;
 mz_wii_opts_decode(enc,MZ_WII_OPT_ALL,&opts);
 static const char*dirs[2]={"sd:/apps/usbloader_gx",
                            "usb:/apps/usbloader_gx"};
 const char*dir=NULL;
 for(int i=0;i<2;i++){
  DIR*d=opendir(dirs[i]);
  if(d){closedir(d);dir=dirs[i];break;}
 }
 if(!dir){
  snprintf(error,cap,
   "Opcoes Wii (GX): pasta apps/usbloader_gx nao encontrada "
   "no SD/USB; instale o loader ou volte as opcoes para HERDAR");
  return 0;
 }
 char path[96],tmp[104],backup[104];
 snprintf(path,sizeof(path),"%s/GXGameSettings.cfg",dir);
 snprintf(tmp,sizeof(tmp),"%s.tmp",path);
 snprintf(backup,sizeof(backup),"%s.bak",path);
 char *in=NULL;size_t in_len=0;
 FILE*f=fopen(path,"rb");
 if(f){
  struct stat st;
  if(stat(path,&st)!=0||st.st_size<0||st.st_size>256*1024){
   fclose(f);
   snprintf(error,cap,"GXGameSettings.cfg grande demais; "
    "opcoes Wii nao aplicadas");
   return 0;
  }
  in_len=(size_t)st.st_size;
  in=(char*)malloc(in_len+1);
  if(!in||fread(in,1,in_len,f)!=in_len){
   free(in);fclose(f);
   snprintf(error,cap,"Falha ao ler GXGameSettings.cfg");
   return 0;
  }
  fclose(f);
 }
 size_t out_cap=in_len+1024;
 char *out=(char*)malloc(out_cap);
 if(!out){free(in);snprintf(error,cap,"Sem memoria p/ opcoes Wii");
  return 0;}
 size_t out_len=0;
 int rc=mz_gx_game_settings_merge(in?in:"",in_len,g->id,&opts,mask,
                                  out,out_cap,&out_len);
 if(rc!=MZ_GX_OK){
  free(in);free(out);
  snprintf(error,cap,"%s",rc==MZ_GX_NO_VERSION?
   "GXGameSettings.cfg sem versao valida: o loader ignora esse "
   "arquivo; abra o USB Loader GX uma vez ou apague o arquivo":
   "Opcoes Wii (GX) invalidas; volte para HERDAR");
  return 0;
 }
 if(in_len==out_len&&(!in_len||!memcmp(in,out,in_len))){
  free(in);free(out);return 1; /* already applied */
 }
 FILE*w=fopen(tmp,"wb");
 int ok=w&&fwrite(out,1,out_len,w)==out_len;
 if(w&&fclose(w)!=0)ok=0;
 free(in);free(out);
 if(!ok){remove(tmp);
  snprintf(error,cap,"Falha ao gravar GXGameSettings.cfg");return 0;}
 if(rename(tmp,path)==0)return 1;
 /* FAT rename may refuse to overwrite: rollback copy, never
  * delete the working config before the new one lands. */
 remove(backup);
 if(rename(path,backup)!=0){remove(tmp);
  snprintf(error,cap,"Falha ao atualizar GXGameSettings.cfg");
  return 0;}
 if(rename(tmp,path)==0){remove(backup);return 1;}
 rename(backup,path);remove(tmp);
 snprintf(error,cap,"Falha ao atualizar GXGameSettings.cfg");
 return 0;
}

static void save_launch_record(const Game*g,const Config*c,const char*exe) {
 const char *root=(g->path[0]=='s')?"sd:":"usb:";
 char dest[96];snprintf(dest,sizeof(dest),"%s/maizo",root);
 char mounted[12];snprintf(mounted,sizeof(mounted),"%s/",root);
 DIR*d=opendir(mounted);if(!d)return;closedir(d);
 mkdir(dest,0777);
 /* Tiny TV-standard file for early module startup. Write it ONLY on the
  * device that owns the launched game and remove a stale copy from the
  * other device; otherwise a module probing USB first could apply an old
  * PAL/NTSC value while the launch record points to SD (or vice versa). */
 char tvp[96];
 unsigned tv=maizo_effective_tv_standard(c,g->system);
 snprintf(tvp,sizeof(tvp),"%s/maizo/maizo-tv.txt",root);
 FILE*tf=fopen(tvp,"wb");if(tf){fprintf(tf,"%u\n",tv);fclose(tf);}
 char stale[96];snprintf(stale,sizeof(stale),"%s/maizo/maizo-tv.txt",
                         (g->path[0]=='s')?"usb:":"sd:");
 remove(stale);
 /* Same hazard for the launch record itself: adapted modules probe
  * usb:/maizo/maizo-launch.txt before sd:/..., so a record left by a
  * previous USB game would silently apply its per-game geometry, TV
  * standard and HID flags to an SD game (and vice versa). */
 snprintf(stale,sizeof(stale),"%s/maizo/maizo-launch.txt",
          (g->path[0]=='s')?"usb:":"sd:");
 remove(stale);
 strncat(dest,"/maizo-launch.txt",sizeof(dest)-strlen(dest)-1);
 FILE*f=fopen(dest,"wb");if(!f)return;
 /* The frontend calibration is the baseline for games. Per-game mode
  * corrections are added, but frontend-only TV standard is never exported.
  * Clamp for malformed legacy settings before the game's renderer reads it. */
 /* Apply the global CRT calibration ONCE as the baseline for each game's
  * 240p/480i profile. The adapted module reads these values before drawing. */
 int x240=(int)c->video_x-50+(int)c->game_x240-50;
 int x480=(int)c->video_x-50+(int)c->game_x480-50;
 int y=(int)c->video_y-50;
 unsigned w240=c->video_w*c->game_w240/100u;
 unsigned w480=c->video_w*c->game_w480/100u;
 unsigned h=c->video_h;
 if(y< -50)y=-50;if(y>50)y=50;
 if(h<70)h=70;if(h>130)h=130;
 if(x240< -50)x240=-50;if(x240>50)x240=50;
 if(x480< -50)x480=-50;if(x480>50)x480=50;
 if(w240<70)w240=70;if(w240>130)w240=130;
 if(w480<70)w480=70;if(w480>130)w480=130;
 fprintf(f,"MAIZO-LAUNCH/3\nsystem=%d\nfile=%s\nmodule=%s\nmodule_path=%s\n"
 "media_volume=%u\nps1_interpreter=%u\nps1_frameskip=%u\n"
 "ps1_audio=%u\nps1_engine=%u\nps1_native=%u\n"
 "game_x240=%d\ngame_x480=%d\ngame_y240=%d\ngame_y480=%d\n"
 "game_w240=%u\ngame_w480=%u\ngame_h240=%u\ngame_h480=%u\nforce_vi704=%u\ntv_standard=%u\n",
 g->system,g->path,module_name(g->system),exe?exe:"",
 c->media_volume,c->ps1_interpreter,c->ps1_frameskip,c->ps1_audio,c->ps1_engine,c->ps1_native,
 x240,x480,y,y,w240,w480,h,h,(c->force_vi704&&g->system!=SYSTEM_MEDIA)?1u:0u,
 tv);
 if(g->system==SYSTEM_WII)
  fprintf(f,"wii_ios=%u\nwii_usb_port=%u\n"
   "wii_video=%u\nwii_language=%u\nwii_ocarina=%u\n"
   "wii_return=%u\nwii_aspect=%u\nwii_deflicker=%u\n",
   c->wii_ios,c->wii_usb_port,c->wii_video,c->wii_language,
   c->wii_ocarina,c->wii_return,c->wii_aspect,c->wii_deflicker);
 if(g->system==SYSTEM_GC)
  /* Honest engine identity: MaizoGameCube is the permanent default;
   * a stock/legacy Nintendont DOL that only exists as fallback must
   * never be recorded as if it were MaizoGameCube. */
  fprintf(f,"gc_device=%s\ngc_autoboot=1\ngc_engine=%s\n",
    !strncmp(g->path,"usb:",4)?"usb":"sd",
    exe&&(strstr(exe,"MaizoGameCube")||strstr(exe,"maizogamecube"))?
      "maizogamecube":"legacy-nintendont");
 if(g->system==SYSTEM_MEDIA&&c->wiimc_apply){
  fprintf(f,"wiimc_apply=1\n");
  for(unsigned i=0;i<MAIZO_WIIMC_OPTION_COUNT;i++)
   fprintf(f,"wiimc_%s=%u\n",maizo_wiimc_options[i].key,c->wiimc_opts[i]);
 }
 if(g->system==SYSTEM_MEDIA)
  fprintf(f,"media_hid=%u\n",c->media_player?0u:1u);
 /* IN-08: effective remap (game > system > global) for adapted
  * modules. Only their USB HID shim reads it; Wii/GC/HB modules and
  * native Wiimote/Classic/GameCube handling do not (declared in UI). */
 {MzRemap effective;int scope=0;char remap_text[64];
  config_remap_effective(c,g->system,1,&effective,&scope);
  if(mz_remap_serialize(&effective,remap_text,sizeof(remap_text)))
   fprintf(f,"input_remap=%s\ninput_remap_scope=%s\n",remap_text,
    scope==MZ_REMAP_SCOPE_GAME?"game":scope==MZ_REMAP_SCOPE_SYSTEM?
    "system":scope==MZ_REMAP_SCOPE_GLOBAL?"global":"identity");
 }
 fclose(f);
}
/* MEM2 bootstrap: do not copy target DOL sections over the running frontend.
 * Physical Wii testing and correct IOS selection remain necessary. */
extern const unsigned char maizo_bootstub[];
extern const unsigned maizo_bootstub_len;
#define MAIZO_DOL_IMAGE 0x92000000u
#define MAIZO_BOOT_ADDR 0x93000000u
#define MAIZO_ARG_ADDR 0x93200000u
/* MaizoGameCube (Nintendont kernel) embeds the literal 'argsboot' marker in its loader and
 * USB Loader GX uses the same check to avoid sending NIN_CFG to an
 * incompatible/outdated DOL. Do not launch into a game browser silently. */
static int maizo_nin_supports_args(const unsigned char *image,size_t length){
 static const unsigned char marker[]="argsboot";
 for(size_t i=0;i+sizeof(marker)-1<=length;i++)
  if(!memcmp(image+i,marker,sizeof(marker)-1))return 1;
 return 0;
}
/* ES-07/ES-09: DOL validation is the shared host-tested core
 * (big-endian, wrap-safe); reserved MEM2 bootstrap regions must
 * stay clear of every load range including BSS. */
static int valid_dol(const unsigned char*image,size_t len,char*error,size_t cap){
 MzDolInfo info;MzHostileReport report;
 if(!mz_dol_parse(image,len,len,&info,&report)){
  snprintf(error,cap,"%s",report.message);return 0;
 }
 if(mz_dol_check_reserved(&info,MAIZO_DOL_IMAGE,12*1024*1024u)||
    mz_dol_check_reserved(&info,MAIZO_BOOT_ADDR,0x20000u)||
    mz_dol_check_reserved(&info,MAIZO_ARG_ADDR,0x10000u)){
  snprintf(error,cap,"DOL invalido: secao sobre a area de boot");
  return 0;
 }
 return 1;
}
/* ES-09 breadcrumb + watchdog clock (TB counter via compat_time.c;
 * Wii timebase runs at bus_clock/4 ~= 60.75 MHz). */
extern uint64_t gettime(void);
static uint32_t wd_now_ms(void){return (uint32_t)(gettime()/60750u);}
static MzWatchdog launch_wd;
static void breadcrumb_clear(void){
 remove("usb:/maizo/launch-pending.txt");
 remove("sd:/maizo/launch-pending.txt");
}
static void breadcrumb_write(const Game*g){
 const char*root=(g->path[0]=='s')?"sd:":"usb:";
 const char*stale=(g->path[0]=='s')?"usb:":"sd:";
 char path[96];snprintf(path,sizeof(path),"%s/maizo/launch-pending.txt",stale);
 remove(path);
 snprintf(path,sizeof(path),"%s/maizo/launch-pending.txt",root);
 FILE*f=fopen(path,"wb");if(!f)return;
 char buf[384];
 if(mz_wd_breadcrumb_format(&launch_wd,buf,sizeof(buf)))
  fputs(buf,f);
 fclose(f);
}
int launch_pending_notice(char*out,size_t cap){
 if(!out||!cap)return 0;
 static const char*paths[2]={"usb:/maizo/launch-pending.txt",
                              "sd:/maizo/launch-pending.txt"};
 for(int i=0;i<2;i++){
  FILE*f=fopen(paths[i],"rb");if(!f)continue;
  char buf[512];size_t n=fread(buf,1,sizeof(buf)-1,f);fclose(f);
  MzWatchdog pending;
  int parsed=mz_wd_breadcrumb_parse(buf,n,&pending);
  breadcrumb_clear(); /* one notice, never a boot loop */
  if(mz_wd_boot_decision(1,parsed)!=MZ_WD_BOOT_SHOW_NOTICE)return 0;
  snprintf(out,cap,
   "ULTIMO LANCAMENTO: %s%s%s. SE ABRIU NORMAL, IGNORE. "
   "SE TRAVOU EM TELA PRETA, O CAMINHO DE VOLTA E HOME/RESET "
   "ATE O MAIZO, SEM DESLIGAR NA TOMADA.",
   pending.module[0]?pending.module:"MODULO",
   pending.game[0]?" - ":"",pending.game);
  return 1;
 }
 return 0;
}
int module_launch(const Game*g,const Config*c,char*error,size_t cap){
 if(!g||!c||!error||!cap)return 0;
 error[0]=0;
 /* ES-09: 120 s ceiling for the whole pre-handoff path (slow USB
  * DOL reads included); each stage checkpoints against it and a
  * timeout returns to the info page instead of hanging black. */
 mz_wd_arm(&launch_wd,wd_now_ms(),120000u,(int)g->system,
           g->name,module_name(g->system));
 /* MD-03 gate decides the media engine before any path is picked:
  * stable = WiiMC-official browser only; adapted = experimental
  * opt-in only; no silent fallback either way. */
 MzMediaDecision media_decision={MZ_MEDIA_NONE,0,0,0,""};
 if(g->system==SYSTEM_MEDIA){
  if(!modules_scanned)module_refresh_available();
  media_decision=mz_media_gate(c->media_player,c->media_autoboot,
   maizo_effective_tv_standard(c,SYSTEM_MEDIA)!=0,
   resolve_media_official()!=NULL,resolve_for(g)!=NULL);
  if(media_decision.engine==MZ_MEDIA_NONE){
   snprintf(error,cap,"%s",media_decision.reason);
   return 0;
  }
 }
 const char*exe=g->system==SYSTEM_HB?g->path:
                (g->system==SYSTEM_PS1&&c->ps1_engine)?resolve_ps1_wiisx_for(g):
                g->system==SYSTEM_MEDIA?
                (media_decision.engine==MZ_MEDIA_OFFICIAL?
                 resolve_media_official():resolve_for(g)):
                resolve_for(g);
 if(!exe){
  /* Name the selected engine and where it belongs; never silently
   * launch the other PS1 engine or a fallback the user did not pick. */
  snprintf(error,cap,"Módulo ausente: instale apps/%s/boot.dol no SD ou USB%s",
   module_folder(g->system,c),
   g->system==SYSTEM_PS1?" (ou troque o nucleo PS1 nas opcoes)":"");
  return 0;
 }
 if(g->system==SYSTEM_PS1){
  const char*e=strrchr(g->path,'.');
  if(e&&(!strcasecmp(e,".chd")||!strcasecmp(e,".m3u"))){
   snprintf(error,cap,"Formato PS1 não validado para autoboot. Use BIN/CUE ou ISO");return 0;
  }
 }
 /* Fail before reboot when CUE tracks/PS1 image are missing or malformed. */
 if(g->system==SYSTEM_PS1 && !maizo_probe_ps1_image(g->path,error,cap))return 0;
 /* WI-04: per-game Wii options must reach GXGameSettings.cfg
  * before the DOL swap, or the launch stops with the reason. */
 if(g->system==SYSTEM_WII && !wii_game_options_sync(g,c,error,cap))
  return 0;
 /* Construct arguments with the exact same portable code exercised in CI.
  * Nintendont additionally consumes the raw binary NIN_CFG as argv[1]. */
 MaizoLaunchSpec spec={0};
 spec.system=(int)g->system;spec.executable=exe;spec.path=g->path;spec.id=g->id;
 spec.wii_ios=c->wii_ios;spec.wii_usb_port=c->wii_usb_port;
 spec.ps1_interpreter=c->ps1_interpreter;spec.ps1_frameskip=c->ps1_frameskip;
 spec.ps1_audio=c->ps1_audio;
 spec.ps1_engine=c->ps1_engine;spec.ps1_native=c->ps1_native;
 spec.ps1_video=c->ps1_video;spec.ps1_aspect=c->ps1_aspect;
 spec.ps1_deflicker=c->ps1_deflicker;spec.ps1_dither=c->ps1_dither;
 spec.ps1_fps=c->ps1_fps;spec.ps1_limit=c->ps1_limit;
 spec.media_autoboot=g->system==SYSTEM_MEDIA?
  (unsigned)media_decision.autoboot:c->media_autoboot;
 MaizoLaunchArgs command;
 if(!maizo_build_args(&spec,&command,error,cap))return 0;
 if(!mz_wd_checkpoint(&launch_wd,MZ_WD_READ_DOL,wd_now_ms())){
  mz_wd_recovery_text(&launch_wd,error,cap);return 0;
 }
 FILE*f=fopen(exe,"rb");if(!f){snprintf(error,cap,"Não abre o módulo. Confira se o módulo está instalado.");return 0;}
 if(fseek(f,0,SEEK_END)!=0){fclose(f);snprintf(error,cap,"Seek falhou");return 0;}
 long size=ftell(f);rewind(f);
 if(size<256||size>12*1024*1024){fclose(f);snprintf(error,cap,"DOL muito grande/inválido");return 0;}
 unsigned char*image=(unsigned char*)0x92000000;
 if(fread(image,1,(size_t)size,f)!=(size_t)size){fclose(f);snprintf(error,cap,"Falha ao ler DOL");return 0;}fclose(f);
 if(!mz_wd_checkpoint(&launch_wd,MZ_WD_VALIDATE,wd_now_ms())){
  mz_wd_recovery_text(&launch_wd,error,cap);return 0;
 }
 if(!valid_dol(image,(size_t)size,error,cap))return 0;
 if(g->system==SYSTEM_GC&&!maizo_nin_supports_args(image,(size_t)size)){
  snprintf(error,cap,"Motor GC sem argsboot (%s): use o boot.dol atual do MaizoGameCube",exe);
  return 0;
 }
 if(g->system==SYSTEM_GC){
  NIN_CFG nin;
  /* argv[1] carries the complete NIN_CFG directly (Nintendont main.c).
   * The root nincfg.bin is a compatibility cache, not a prerequisite:
   * previous code aborted direct boot on USB write/rename failures. */
  memset(&nin,0,sizeof(nin));
  (void)save_nincfg(g,c,&nin);
  /* A failed FAT write may be harmless because the binary argv is
   * authoritative; an invalid GamePath/Magic can NEVER be ignored. */
  if(nin.Magicbytes!=NIN_CFG_MAGIC||nin.Version!=NIN_CFG_VERSION||
     !(nin.Config&NIN_CFG_AUTO_BOOT)||!nin.GamePath[0]){
   snprintf(error,cap,"Nintendont: configuracao de autoboot invalida");
   return 0;
  }
  /* Nintendont loader/source/main.c reads argv[1] as the NIN_CFG
   * binary. nincfg.bin alone does not provide reliable direct boot. */
  const size_t count=sizeof(nin)+1;
  if(command.length+count>sizeof(command.data)){
   snprintf(error,cap,"Autoboot excede argv");return 0;
  }
  memcpy(command.data+command.length,&nin,sizeof(nin));
  command.data[command.length+sizeof(nin)]=0;
  command.length+=count;command.argc++;
 }
 if(!mz_wd_checkpoint(&launch_wd,MZ_WD_WRITE_RECORD,wd_now_ms())){
  mz_wd_recovery_text(&launch_wd,error,cap);return 0;
 }
 save_launch_record(g,c,exe);
 /* The stand-alone bootstub executes from MEM2 so its memory copy cannot
  * overwrite the frontend while the child DOL is being installed. */
 if(maizo_bootstub_len==0||maizo_bootstub_len>65536u){
  snprintf(error,cap,"Bootstub ausente/inválido");return 0;
 }
 struct __argv *args=(struct __argv*)(uintptr_t)MAIZO_ARG_ADDR;
 const u32 argv_base=(MAIZO_ARG_ADDR+sizeof(struct __argv)+31u)&~31u;
 char*line=(char*)(uintptr_t)argv_base;
 if(command.length>0x10000u-(argv_base-MAIZO_ARG_ADDR)){
  snprintf(error,cap,"Argumentos excedem região reservada");return 0;
 }
 /* Official USB Loader GX and the Nintendont autoboot forwarder both
  * leave one EXTRA terminal NUL after their NUL-separated argv payload.
  * Mirror that ABI exactly; the binary NIN_CFG remains argv[1]. */
 if(command.length+1>0x10000u-(argv_base-MAIZO_ARG_ADDR)){
  snprintf(error,cap,"Argumentos excedem terminador");return 0;
 }
 memset(args,0,sizeof(*args));memcpy(line,command.data,command.length);
 line[command.length]=0;
 args->argvMagic=ARGV_MAGIC;
 args->commandLine=line;args->length=command.length+1;
 args->argc=command.argc;
 args->argv=&args->commandLine;args->endARGV=args->argv+1;
 DCFlushRange(args,(u32)(argv_base-MAIZO_ARG_ADDR+command.length+1u+31u)&~31u);
 memcpy((void*)(uintptr_t)MAIZO_BOOT_ADDR,maizo_bootstub,maizo_bootstub_len);
 DCFlushRange((void*)(uintptr_t)MAIZO_BOOT_ADDR,(maizo_bootstub_len+31u)&~31u);
 ICInvalidateRange((void*)(uintptr_t)MAIZO_BOOT_ADDR,(maizo_bootstub_len+31u)&~31u);
 DCFlushRange(image,(u32)((size+31L)&~31L));
 /* Preserve the IOS/HBC privileges as far as the standard libogc handoff
  * allows. USB and FAT must be shut down before the child reinitializes. */
 /* Breadcrumb at the last reversible moment: any failure above
  * returns to the info page with no breadcrumb left behind; from
  * here the frontend is gone and the breadcrumb is the record. */
 mz_wd_checkpoint(&launch_wd,MZ_WD_HANDOFF,wd_now_ms());
 breadcrumb_write(g);
 frontend_release_resources();
 VIDEO_WaitVSync();
 input_shutdown();
 fatUnmount("sd");fatUnmount("usb");
 SYS_ResetSystem(SYS_SHUTDOWN,0,0);
 u32 level;_CPU_ISR_Disable(level);
 ((void(*)(void))(uintptr_t)MAIZO_BOOT_ADDR)();
 _CPU_ISR_Restore(level);
 mz_wd_fail(&launch_wd,"Bootstub retornou inesperadamente");
 snprintf(error,cap,"Bootstub retornou inesperadamente");return 0;
}
