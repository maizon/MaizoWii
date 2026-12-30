#!/usr/bin/env python3
"""Frente G: WI-04 opcoes Wii por jogo (GXGameSettings.cfg merge),
GC-05 saves GC gerenciaveis (listar/backup/restaurar com hash),
PS-03 PBP/IMG validados ou fora, SN-03/GBA-04/GB-04 declaracoes
no detalhe. Executa o C de producao no host (ASan/UBSan); wiring
checks so provam que os nucleos sao chamados."""
from pathlib import Path
import hashlib, os, struct, subprocess, tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#define _GNU_SOURCE 1
#include "wii_game_options.h"
#include "gc_saves.h"
#include "detail_notes.h"
#include "game_identity.h"
#include "hostile_guard.h"
#include "launch_args.h"
#include "ps1_cue.h"
#include "library_index.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails;
#define CHECK(c) do{ if(!(c)){ printf("FAIL %d %s\n",__LINE__,#c); fails++; } }while(0)
static char *slurp(const char*p,size_t*n){
 FILE*f=fopen(p,"rb"); if(!f)return NULL;
 fseek(f,0,SEEK_END); long s=ftell(f); fseek(f,0,SEEK_SET);
 char*b=malloc((size_t)s+1);
 if(!b||fread(b,1,(size_t)s,f)!=(size_t)s){fclose(f);return NULL;}
 fclose(f); b[s]=0; *n=(size_t)s; return b;
}
int main(int argc,char**argv){
 if(argc<2)return 9;
 if(!strcmp(argv[1],"wii")){
  /* merge into an existing GX file: other games/fields preserved,
     last duplicate wins (AddGame replaces), unknown fields kept */
  const char *in=
   "# USB Loader GX R1283 - Individual game settings file\n"
   "# Num Games: 3\n"
   "game:RSBE01 = video:0; language:1; ocarina:0; Locked:1;\n"
   "game:RMCE01 = video:4; alternatedolname:foo.dol; NandEmuPath:usb:/nands/01/;\n"
   "game:RSBE01 = video:2; customfield:7;\n"
   "# END\n";
  MzWiiOpts o={-1,-1,-1,-1,-1,-1};
  o.video=3; o.language=4; o.ocarina=1; o.return_to=0; o.aspect=1; o.deflicker=2;
  unsigned mask=MZ_WII_OPT_VIDEO|MZ_WII_OPT_LANGUAGE|MZ_WII_OPT_OCARINA|
                MZ_WII_OPT_RETURN|MZ_WII_OPT_ASPECT|MZ_WII_OPT_DEFLICKER;
  char out[8192]; size_t outlen=0;
  CHECK(mz_gx_game_settings_merge(in,strlen(in),"RSBE01",&o,mask,
                                  out,sizeof(out),&outlen)==MZ_GX_OK);
  out[outlen]=0;
  /* untouched other game, byte for byte */
  CHECK(strstr(out,"game:RMCE01 = video:4; alternatedolname:foo.dol; "
                   "NandEmuPath:usb:/nands/01/;")!=NULL);
  /* first duplicate preserved (shadowed), last one updated */
  CHECK(strstr(out,"game:RSBE01 = video:0; language:1; ocarina:0; Locked:1;")!=NULL);
  const char *last=strstr(out,"customfield:7");
  CHECK(last!=NULL);
  CHECK(strstr(out,"video:3;")!=NULL&&strstr(out,"language:4;")!=NULL);
  CHECK(strstr(out,"ocarina:1;")!=NULL&&strstr(out,"returnTo:0;")!=NULL);
  CHECK(strstr(out,"aspectratio:1;")!=NULL&&strstr(out,"deflicker:2;")!=NULL);
  CHECK(strstr(out,"# USB Loader GX R1283")!=NULL);
  /* idempotent: merging the result again with same opts is stable */
  char out2[8192]; size_t outlen2=0;
  CHECK(mz_gx_game_settings_merge(out,outlen,"RSBE01",&o,mask,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_OK);
  CHECK(outlen2==outlen&&!memcmp(out,out2,outlen));
  /* partial mask: only masked field changes, others preserved */
  MzWiiOpts p={-1,-1,-1,-1,-1,-1}; p.ocarina=0;
  CHECK(mz_gx_game_settings_merge(out,outlen,"RSBE01",&p,MZ_WII_OPT_OCARINA,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_OK);
  out2[outlen2]=0;
  CHECK(strstr(out2,"ocarina:0;")!=NULL&&strstr(out2,"video:3;")!=NULL);
  /* inherit writes -1 for inherit-capable fields */
  MzWiiOpts inh={-1,-1,-1,-1,-1,-1};
  CHECK(mz_gx_game_settings_merge(out,outlen,"RSBE01",&inh,MZ_WII_OPT_VIDEO,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_OK);
  out2[outlen2]=0; CHECK(strstr(out2,"video:-1;")!=NULL);
  /* returnTo has no INHERIT in the loader: masked -1 is refused */
  CHECK(mz_gx_game_settings_merge(out,outlen,"RSBE01",&inh,MZ_WII_OPT_RETURN,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_BAD_OPTS);
  /* out-of-range values refused, nothing written */
  MzWiiOpts bad={99,-1,-1,-1,-1,-1};
  CHECK(mz_gx_game_settings_merge(in,strlen(in),"RSBE01",&bad,MZ_WII_OPT_VIDEO,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_BAD_OPTS);
  bad.video=0; bad.language=11;
  CHECK(mz_gx_game_settings_merge(in,strlen(in),"RSBE01",&bad,MZ_WII_OPT_LANGUAGE,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_BAD_OPTS);
  bad.language=0; bad.deflicker=6;
  CHECK(mz_gx_game_settings_merge(in,strlen(in),"RSBE01",&bad,MZ_WII_OPT_DEFLICKER,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_BAD_OPTS);
  /* bad id refused */
  CHECK(mz_gx_game_settings_merge(in,strlen(in),"RSB",&o,mask,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_BAD_ID);
  CHECK(mz_gx_game_settings_merge(in,strlen(in),"RSBE0!",&o,mask,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_BAD_ID);
  /* new game appended; new file gets a valid-version header
     (loader ValidVersion ignores files without R>=1031) */
  CHECK(mz_gx_game_settings_merge("",0,"SMNE01",&o,mask,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_OK);
  out2[outlen2]=0;
  CHECK(strstr(out2,"# USB Loader GX R1283")!=NULL);
  CHECK(strstr(out2,"game:SMNE01 = ")!=NULL&&strstr(out2,"video:3;")!=NULL);
  /* existing file WITHOUT valid version: refuse, never silently
     activate entries the loader was ignoring */
  const char *noversion="game:RSBE01 = video:0;\n";
  CHECK(mz_gx_game_settings_merge(noversion,strlen(noversion),"RSBE01",&o,mask,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_NO_VERSION);
  const char *oldversion="# USB Loader GX R1000 - x\ngame:RSBE01 = video:0;\n";
  CHECK(mz_gx_game_settings_merge(oldversion,strlen(oldversion),"RSBE01",&o,mask,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_NO_VERSION);
  /* mask 0 = no-op success, output equals input */
  CHECK(mz_gx_game_settings_merge(in,strlen(in),"RSBE01",&o,0,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_OK);
  CHECK(outlen2==strlen(in)&&!memcmp(out2,in,outlen2));
  /* tiny output buffer refused, not truncated */
  char tiny[16];
  CHECK(mz_gx_game_settings_merge(in,strlen(in),"RSBE01",&o,mask,
                                  tiny,sizeof(tiny),&outlen2)==MZ_GX_NO_SPACE);
  /* CRLF file: target line rewritten, other lines keep CRLF */
  const char *crlf="# USB Loader GX R1283 - x\r\n"
                   "game:AAAA01 = video:1;\r\n"
                   "game:RSBE01 = video:0;\r\n";
  CHECK(mz_gx_game_settings_merge(crlf,strlen(crlf),"RSBE01",&o,
                                  MZ_WII_OPT_VIDEO,
                                  out2,sizeof(out2),&outlen2)==MZ_GX_OK);
  out2[outlen2]=0;
  CHECK(strstr(out2,"game:AAAA01 = video:1;\r\n")!=NULL);
  CHECK(strstr(out2,"video:3;")!=NULL);
  /* config encoding round-trip: 0=inherit else value+1 */
  unsigned enc[6]; unsigned setmask=0;
  MzWiiOpts from={3,4,1,0,1,2};
  mz_wii_opts_encode(&from,mask,enc);
  CHECK(enc[0]==4&&enc[1]==5&&enc[2]==2&&enc[3]==1&&enc[4]==2&&enc[5]==3);
  MzWiiOpts back; mz_wii_opts_decode(enc,mask,&back);
  CHECK(back.video==3&&back.language==4&&back.ocarina==1&&
        back.return_to==0&&back.aspect==1&&back.deflicker==2);
  unsigned enc0[6]={0,0,0,0,0,0};
  mz_wii_opts_decode(enc0,0,&back);
  CHECK(back.video==-1&&back.return_to==-1);
  /* effective mask: explicit profile mask OR non-inherit value */
  CHECK(mz_wii_opts_effective_mask(enc0,0)==0);
  CHECK(mz_wii_opts_effective_mask(enc0,MZ_WII_OPT_VIDEO)==MZ_WII_OPT_VIDEO);
  CHECK(mz_wii_opts_effective_mask(enc,0)==mask);
  (void)setmask;
  printf("fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"gcclass")){
  MzGcSaveInfo info;
  CHECK(mz_gc_save_classify("GS8P.raw",&info)==1&&
        info.kind==MZ_GC_SAVE_PER_GAME&&info.slot==0&&
        !strcmp(info.game_id,"GS8P"));
  CHECK(mz_gc_save_classify("GS8P_B.raw",&info)==1&&info.slot==1);
  CHECK(mz_gc_save_classify("ninmem.raw",&info)==1&&
        info.kind==MZ_GC_SAVE_MULTI&&info.japan==0&&info.slot==0);
  CHECK(mz_gc_save_classify("ninmemj.raw",&info)==1&&info.japan==1);
  CHECK(mz_gc_save_classify("ninmemb.raw",&info)==1&&info.slot==1);
  CHECK(mz_gc_save_classify("ninmemjb.raw",&info)==1&&
        info.japan==1&&info.slot==1);
  CHECK(mz_gc_save_classify("ninmem.raw.bak",&info)==0);
  CHECK(mz_gc_save_classify("../GS8P01.raw",&info)==0);
  CHECK(mz_gc_save_classify("GS8P.RAW",&info)==1);
  CHECK(mz_gc_save_classify("readme.txt",&info)==0);
  CHECK(mz_gc_save_classify(".raw",&info)==0);
  CHECK(mz_gc_save_classify("GS8.raw",&info)==0);
  /* expected filename for a game: multi vs per-game, JP region */
  char name[32];
  CHECK(mz_gc_save_name("GS8P01",0,name,sizeof(name))&&
        !strcmp(name,"GS8P.raw"));
  CHECK(mz_gc_save_name("GS8P01",1,name,sizeof(name))&&
        !strcmp(name,"ninmem.raw"));
  CHECK(mz_gc_save_name("GS8J01",1,name,sizeof(name))&&
        !strcmp(name,"ninmemj.raw"));
  CHECK(mz_gc_save_name("GS8K01",1,name,sizeof(name))&&
        !strcmp(name,"ninmemj.raw"));
  CHECK(mz_gc_save_name("",0,name,sizeof(name))==0);
  CHECK(mz_gc_save_name("GS8",0,name,sizeof(name))==0);
  /* valid card sizes: MEM_CARD_SIZE(x)=1<<(x+19), x=0..5 */
  CHECK(mz_gc_card_size_ok(512u*1024u));
  CHECK(mz_gc_card_size_ok(2u*1024u*1024u));
  CHECK(mz_gc_card_size_ok(16u*1024u*1024u));
  CHECK(!mz_gc_card_size_ok(0));
  CHECK(!mz_gc_card_size_ok(1000000u));
  CHECK(!mz_gc_card_size_ok(32u*1024u*1024u));
  CHECK(mz_gc_card_blocks(2u*1024u*1024u)==251);
  CHECK(mz_gc_card_blocks(512u*1024u)==59);
  printf("fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"gccard")){ /* gccard <path>: header validation */
  size_t n; unsigned char*b=(unsigned char*)slurp(argv[2],&n);
  if(!b)return 9;
  MzGcCardReport r;
  int ok=mz_gc_card_validate(b,n<0x200?n:0x200,n,&r);
  printf("ok=%d err=%d size_mbit=%u encoding=%u blocks=%u\n",
         ok,r.error,r.size_mbit,r.encoding,r.blocks);
  free(b); return 0;
 }
 if(!strcmp(argv[1],"gcbackup")){ /* gcbackup <src> <backupdir> <seq> */
  char dst[1024],hash[65]; unsigned long long size=0;
  int ok=mz_gc_save_backup(argv[2],argv[3],(unsigned)atoi(argv[4]),
                           dst,sizeof(dst),hash,&size);
  printf("ok=%d dst=%s hash=%s size=%llu\n",ok,ok?dst:"-",ok?hash:"-",size);
  return ok?0:2;
 }
 if(!strcmp(argv[1],"gcrestore")){ /* gcrestore <backup> <dst> <expected_hash|-> */
  const char *exp=strcmp(argv[4],"-")?argv[4]:NULL;
  char safety[1024];
  int ok=mz_gc_save_restore(argv[2],argv[3],exp,safety,sizeof(safety));
  printf("ok=%d safety=%s\n",ok,ok?safety:"-");
  return ok?0:2;
 }
 if(!strcmp(argv[1],"gchash")){ /* gchash <path> */
  char hash[65]; unsigned long long size=0;
  int ok=mz_gc_file_sha256(argv[2],hash,&size);
  printf("ok=%d hash=%s size=%llu\n",ok,ok?hash:"-",size);
  return ok?0:2;
 }
 if(!strcmp(argv[1],"gcmanifest")){
  /* manifest line round-trip + latest-backup selection */
  char line[512];
  CHECK(mz_gc_manifest_format("GS8P.raw",3,2097152,
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
        line,sizeof(line))>0);
  char name[64],hash[65]; unsigned seq=0; unsigned long long size=0;
  CHECK(mz_gc_manifest_parse(line,name,sizeof(name),&seq,&size,hash)==1);
  CHECK(!strcmp(name,"GS8P.raw")&&seq==3&&size==2097152);
  CHECK(mz_gc_manifest_parse("lixo qualquer",name,sizeof(name),
                             &seq,&size,hash)==0);
  CHECK(mz_gc_manifest_parse("GS8P.raw\t3\t2097152\tzz",name,sizeof(name),
                             &seq,&size,hash)==0);
  /* backup filename carries seq and stays inside the backup dir */
  char bn[128];
  CHECK(mz_gc_backup_name("GS8P.raw",3,bn,sizeof(bn))&&
        !strcmp(bn,"GS8P.raw.3.bak"));
  CHECK(mz_gc_backup_name("../evil.raw",1,bn,sizeof(bn))==0);
  CHECK(mz_gc_backup_name("GS8P.raw",0,bn,sizeof(bn))==0);
  printf("fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"ps1args")){
  MaizoLaunchSpec s; memset(&s,0,sizeof(s));
  s.system=MAIZO_ARG_PS1; s.executable="usb:/apps/WiiSXRX/boot.dol";
  s.path="usb:/ps1/Jogo.pbp"; s.ps1_engine=0;
  MaizoLaunchArgs a; char err[160];
  /* PBP on WiiSXRX: blocked before DOL swap, actionable */
  CHECK(maizo_build_args(&s,&a,err,sizeof(err))==0);
  CHECK(strstr(err,"PBP")!=NULL&&strstr(err,"WiiSX")!=NULL);
  /* PBP on WiiSX 4.2.2: rearmed handlepbp consumes it */
  s.ps1_engine=1; s.executable="usb:/apps/WiiSX/boot.dol";
  CHECK(maizo_build_args(&s,&a,err,sizeof(err))==1);
  /* IMG raw: both engines open it uncompressed */
  s.path="usb:/ps1/Jogo.img"; s.ps1_engine=0;
  s.executable="usb:/apps/WiiSXRX/boot.dol";
  CHECK(maizo_build_args(&s,&a,err,sizeof(err))==1);
  s.ps1_engine=1; s.executable="usb:/apps/WiiSX/boot.dol";
  CHECK(maizo_build_args(&s,&a,err,sizeof(err))==1);
  /* CHD/M3U still blocked on both */
  s.path="usb:/ps1/Jogo.chd";
  CHECK(maizo_build_args(&s,&a,err,sizeof(err))==0);
  printf("fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"probe")){ /* probe <system> <path> */
  MzHostileReport r; int ok=mz_hostile_probe_file(argv[3],atoi(argv[2]),&r);
  printf("ok=%d kind=%d err=%d blocking=%d msg=%s\n",
         ok,r.kind,r.error,r.blocking,r.message);
  return 0;
 }
 if(!strcmp(argv[1],"ps1probe")){ /* ps1probe <path> */
  char err[200]; int ok=maizo_probe_ps1_image(argv[2],err,sizeof(err));
  printf("ok=%d err=%s\n",ok,ok?"-":err);
  return 0;
 }
 if(!strcmp(argv[1],"notes")){
  char out[256]; MzDetailCtx ctx; memset(&ctx,0,sizeof(ctx));
  /* SN-03: only consumed options exposed; rest declared global/core */
  ctx.system=3; ctx.path="usb:/snes9xgx/roms/Jogo.sfc";
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"SNES9X GX")!=NULL);
  CHECK(strstr(out,"GLOBA")!=NULL||strstr(out,"MENU DO NUCLEO")!=NULL);
  /* GBA-04: BIOS HLE declared, RTC known vs unknown */
  ctx.system=5; ctx.path="usb:/vbagx/roms/Jogo.gba";
  ctx.cart_flags=MZ_CART_GBA_RTC;
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"RTC")!=NULL&&strstr(out,"HLE")!=NULL);
  ctx.cart_flags=0;
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"HLE")!=NULL);
  /* RTC heuristic mirrors vbagx fallback families */
  CHECK(mz_gba_rtc_known("AXVE")==1); /* Pokemon Ruby US */
  CHECK(mz_gba_rtc_known("BPEE")==1); /* Emerald */
  CHECK(mz_gba_rtc_known("U3IE")==1); /* Boktai */
  CHECK(mz_gba_rtc_known("RZWE")==1); /* WarioWare Twisted */
  CHECK(mz_gba_rtc_known("AGBE")==0);
  CHECK(mz_gba_rtc_known("")==0);
  /* GB-04: SGB flag declared with border/palette reality */
  ctx.system=6; ctx.path="usb:/vbagx/roms/Jogo.gb";
  ctx.cart_flags=MZ_CART_SGB;
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"SGB")!=NULL);
  ctx.cart_flags=MZ_CART_GBC;
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"GBC")!=NULL||strstr(out,"COLOR")!=NULL);
  ctx.cart_flags=0;
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  /* PS-03 declarations */
  ctx.system=2; ctx.path="usb:/ps1/Jogo.pbp"; ctx.ps1_engine=0;
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"PBP")!=NULL&&strstr(out,"WIISX")!=NULL);
  ctx.path="usb:/ps1/Jogo.img";
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"IMG")!=NULL);
  /* WI-04 declaration: argv limits + GX per-game file */
  ctx.system=0; ctx.path="usb:/wbfs/Jogo [RSBE01].wbfs"; ctx.id="RSBE01";
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"GX")!=NULL);
  /* GC-05 declaration names the save file + backup keys */
  ctx.system=1; ctx.path="usb:/games/Jogo.iso"; ctx.id="GS8P01";
  ctx.gc_multi=0;
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"GS8P.raw")!=NULL);
  ctx.gc_multi=1;
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==1);
  CHECK(strstr(out,"ninmem.raw")!=NULL);
  /* media/hb: no fake note */
  ctx.system=7; ctx.path="usb:/videos/filme.mp4";
  CHECK(mz_detail_note(&ctx,out,sizeof(out))==0);
  printf("fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"indexflags")){
  MzIndexEntry e; memset(&e,0,sizeof(e));
  e.system=6; snprintf(e.path,sizeof(e.path),"usb:/vbagx/roms/Jogo.gb");
  snprintf(e.name,sizeof(e.name),"Jogo");
  e.file_size=32768; e.mtime=123; e.cart_flags=MZ_CART_SGB|MZ_CART_GBC;
  char line[4096];
  int n=mz_index_format_line(&e,line,sizeof(line));
  CHECK(n>0);
  MzIndexEntry back;
  CHECK(mz_index_parse_line(line,&back)==1);
  CHECK(back.cart_flags==(MZ_CART_SGB|MZ_CART_GBC));
  /* old line without cart_flags still parses, flags unknown=0 */
  const char *old="6\tusb:/vbagx/roms/Jogo.gb\tJogo\t\t\t\t0\t32\t32768\t123"
                  "\t\t\t\t\t0\t0\n";
  CHECK(mz_index_parse_line(old,&back)==1);
  CHECK(back.cart_flags==0&&back.hostile_error==0);
  printf("fails=%d\n",fails); return fails?1:0;
 }
 return 9;
}
"""

SOURCES = [
    "source/wii_game_options.c", "source/gc_saves.c",
    "source/detail_notes.c", "source/hostile_guard.c",
    "source/launch_args.c", "source/ps1_cue.c", "source/sha256.c",
    "source/safe_parse.c", "source/download_guard.c",
    "source/library_index.c", "source/game_identity.c",
]


def build_harness(tmp):
    src = Path(tmp) / "harness.c"
    src.write_text(HARNESS)
    exe = Path(tmp) / "harness"
    cmd = ["cc", "-std=c99", "-Wall", "-Wextra", "-Werror",
           "-Wno-unused-function",  # text_fold.h static helpers
           "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
           "-I", str(ROOT / "include"), str(src)]
    cmd += [str(ROOT / s) for s in SOURCES]
    cmd += ["-o", str(exe)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise AssertionError("harness build failed:\n" + r.stdout + r.stderr)
    return exe


def make_card(path, size=2 * 1024 * 1024, encoding=0, corrupt=False,
              size_mbit=None):
    data = bytearray(b"\xff" * size)
    # header fields (big-endian), MemCard.c card_header layout
    struct.pack_into(">Q", data, 12, 0)          # formatTime
    struct.pack_into(">I", data, 20, 0x17CA2A85)  # sramBias
    struct.pack_into(">I", data, 24, 0)           # sramLang
    struct.pack_into(">I", data, 28, 0)           # reserved2
    struct.pack_into(">H", data, 32, 0)           # device_id
    struct.pack_into(">H", data, 34,
                     size_mbit if size_mbit is not None else size >> 17)
    struct.pack_into(">H", data, 36, encoding)
    # payload marker so backups are distinguishable
    data[0xA000:0xA010] = b"MAIZO-SAVE-DATA!"
    c1 = c2 = 0
    for i in range(0, 0x1FC, 2):
        w = struct.unpack_from(">H", data, i)[0]
        c1 = (c1 + w) & 0xFFFF
        c2 = (c2 + (w ^ 0xFFFF)) & 0xFFFF
    if c1 == 0xFFFF:
        c1 = 0
    if c2 == 0xFFFF:
        c2 = 0
    if corrupt:
        c1 ^= 0x1234
    struct.pack_into(">H", data, 0x1FC, c1)
    struct.pack_into(">H", data, 0x1FE, c2)
    Path(path).write_bytes(bytes(data))
    return bytes(data)


def make_pbp(path, psar_sig=b"PSISOIMG00", magic=b"\x00PBP",
             psar_offs=0x10000, total=0x110000):
    data = bytearray(total)
    data[0:4] = magic
    struct.pack_into("<I", data, 0x24, psar_offs)  # psar_offs (LE in file,
    # handlepbp SWAP32s it on big-endian Wii)
    if psar_offs + len(psar_sig) <= total:
        data[psar_offs:psar_offs + len(psar_sig)] = psar_sig
    Path(path).write_bytes(bytes(data))


class FrenteG(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp(prefix="frenteG-")
        cls.exe = build_harness(cls.tmp)

    def run_h(self, *args):
        r = subprocess.run([str(self.exe), *args],
                           capture_output=True, text=True)
        return r

    def test_wii04_gx_merge(self):
        r = self.run_h("wii")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_gc05_classify_and_names(self):
        r = self.run_h("gcclass")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        r = self.run_h("gcmanifest")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_gc05_card_header_validation(self):
        d = Path(self.tmp)
        good = d / "GS8P.raw"
        make_card(good)
        r = self.run_h("gccard", str(good))
        self.assertIn("ok=1", r.stdout, r.stdout + r.stderr)
        self.assertIn("blocks=251", r.stdout)
        bad = d / "bad.raw"
        make_card(bad, corrupt=True)
        r = self.run_h("gccard", str(bad))
        self.assertIn("ok=0", r.stdout)
        wrong = d / "wrong.raw"
        make_card(wrong, size_mbit=64)  # header says 8MiB, file is 2MiB
        r = self.run_h("gccard", str(wrong))
        self.assertIn("ok=0", r.stdout)
        odd = d / "odd.raw"
        odd.write_bytes(b"\xff" * 1000000)
        r = self.run_h("gccard", str(odd))
        self.assertIn("ok=0", r.stdout)

    def test_gc05_backup_restore_hash(self):
        d = Path(self.tmp) / "saves"
        d.mkdir(exist_ok=True)
        src = d / "GS8P.raw"
        original = make_card(src)
        backup_dir = Path(self.tmp) / "backup"
        backup_dir.mkdir(exist_ok=True)
        r = self.run_h("gcbackup", str(src), str(backup_dir), "1")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        want_hash = hashlib.sha256(original).hexdigest()
        self.assertIn("hash=" + want_hash, r.stdout)
        backup = backup_dir / "GS8P.raw.1.bak"
        self.assertTrue(backup.exists())
        self.assertEqual(backup.read_bytes(), original)
        # manifest recorded beside backups with the same hash
        manifest = (backup_dir / "manifest.tsv").read_text()
        self.assertIn("GS8P.raw\t1\t%d\t%s" % (len(original), want_hash),
                      manifest)
        # second backup of identical content: still a new seq file,
        # original untouched
        r = self.run_h("gcbackup", str(src), str(backup_dir), "2")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(src.read_bytes(), original)
        # corrupt the live card, restore with expected hash:
        # safety copy of the corrupt card is kept, live == original
        make_card(src, corrupt=True)
        corrupt = src.read_bytes()
        r = self.run_h("gcrestore", str(backup), str(src), want_hash)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(src.read_bytes(), original)
        safety = [p for p in d.iterdir() if "pre-restore" in p.name]
        self.assertEqual(len(safety), 1)
        self.assertEqual(safety[0].read_bytes(), corrupt)
        # restore with WRONG expected hash refuses, live untouched
        r = self.run_h("gcrestore", str(backup), str(src), "0" * 64)
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(src.read_bytes(), original)
        # backup of a corrupt-header card refuses (never bless garbage)
        badsrc = d / "BAD1.raw"
        make_card(badsrc, corrupt=True)
        r = self.run_h("gcbackup", str(badsrc), str(backup_dir), "1")
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse((backup_dir / "BAD1.raw.1.bak").exists())
        # restore of a truncated backup refuses
        trunc = backup_dir / "GS8P.raw.9.bak"
        trunc.write_bytes(original[:100000])
        r = self.run_h("gcrestore", str(trunc), str(src), "-")
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(src.read_bytes(), original)

    def test_ps03_pbp_img(self):
        r = self.run_h("ps1args")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        d = Path(self.tmp)
        # IMG: raw sector multiples validate, odd size blocked
        img = d / "Jogo.img"
        img.write_bytes(b"\x00" * (2352 * 100))
        r = self.run_h("probe", "2", str(img))
        self.assertIn("ok=1", r.stdout, r.stdout + r.stderr)
        img.write_bytes(b"\x00" * (2048 * 100))
        r = self.run_h("probe", "2", str(img))
        self.assertIn("ok=1", r.stdout, r.stdout + r.stderr)
        img.write_bytes(b"\x00" * 100000)
        r = self.run_h("probe", "2", str(img))
        self.assertIn("ok=0", r.stdout)
        self.assertIn("blocking=1", r.stdout)
        r = self.run_h("ps1probe", str(img))
        self.assertIn("ok=0", r.stdout)
        # PBP: magic + PSAR signature validate; garbage blocked
        pbp = d / "Jogo.pbp"
        make_pbp(pbp)
        r = self.run_h("probe", "2", str(pbp))
        self.assertIn("ok=1", r.stdout, r.stdout + r.stderr)
        r = self.run_h("ps1probe", str(pbp))
        self.assertIn("ok=1", r.stdout, r.stdout + r.stderr)
        make_pbp(pbp, magic=b"NOPE")
        r = self.run_h("probe", "2", str(pbp))
        self.assertIn("ok=0", r.stdout)
        self.assertIn("blocking=1", r.stdout)
        make_pbp(pbp, psar_sig=b"GARBAGE!!!")
        r = self.run_h("probe", "2", str(pbp))
        self.assertIn("ok=0", r.stdout)
        make_pbp(pbp, psar_offs=0x900000)  # beyond EOF
        r = self.run_h("probe", "2", str(pbp))
        self.assertIn("ok=0", r.stdout)
        # multidisk PSTITLEIMG also accepted by handlepbp
        make_pbp(pbp, psar_sig=b"PSTITLEIMG")
        r = self.run_h("probe", "2", str(pbp))
        self.assertIn("ok=1", r.stdout, r.stdout + r.stderr)

    def test_detail_notes(self):
        r = self.run_h("notes")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        r = self.run_h("indexflags")
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_wiring(self):
        def read(p):
            return (ROOT / p).read_text(errors="replace")
        launch = read("source/launch.c")
        # WI-04 sync happens in the launch path before handoff
        self.assertIn("mz_gx_game_settings_merge", launch)
        self.assertIn("GXGameSettings.cfg", launch)
        config = read("source/config.c")
        for key in ("wii_video", "wii_language", "wii_ocarina",
                    "wii_return", "wii_aspect", "wii_deflicker"):
            self.assertIn(key, config)
        settings = read("source/settings.c")
        self.assertIn("SYSTEM_WII:return 14", settings)
        ui = read("source/ui.c")
        self.assertIn("mz_detail_note", ui)
        main = read("source/main.c")
        self.assertIn("mz_gc_save_backup", main)
        self.assertIn("mz_gc_save_restore", main)
        library = read("source/library.c")
        self.assertIn("cart_flags", library)
        # no decorative Wii rows: every new label maps to a GX field
        for label in ("VÍDEO WII (GX)", "IDIOMA WII (GX)",
                      "OCARINA / CHEATS (GX)", "RETORNO (GX)"):
            self.assertIn(label, settings)


if __name__ == "__main__":
    unittest.main()
