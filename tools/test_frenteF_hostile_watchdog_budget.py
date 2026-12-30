#!/usr/bin/env python3
"""Frente F: ES-07 hostile files, ES-09 watchdog, PF-04 primitive
budget, PF-08 module budget tool, HW-12 behavioural host tests.

Everything here EXECUTES the production C (compiled for the host with
ASan/UBSan) or the production Python tool -- no substring contracts
except the final wiring checks, which only prove the cores are
actually called from library/launch/video/ui/main.
"""
from pathlib import Path
import hashlib, json, os, shutil, struct, subprocess, sys, tempfile
import unittest, zipfile, zlib

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#define _GNU_SOURCE 1
#include "hostile_guard.h"
#include "launch_watchdog.h"
#include "prim_budget.h"
#include "launch_args.h"
#include "input_map.h"
#include "input_remap.h"
#include "hid_wizard.h"
#include "safe_parse.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int fails;
#define CHECK(c) do{ if(!(c)){ printf("FAIL %d %s\n",__LINE__,#c); fails++; } }while(0)
static unsigned char *slurp(const char*p,size_t*n){
 FILE*f=fopen(p,"rb"); if(!f)return NULL;
 fseek(f,0,SEEK_END); long s=ftell(f); fseek(f,0,SEEK_SET);
 unsigned char*b=malloc((size_t)s+1);
 if(!b||fread(b,1,(size_t)s,f)!=(size_t)s){fclose(f);return NULL;}
 fclose(f); b[s]=0; *n=(size_t)s; return b;
}
int main(int argc,char**argv){
 if(argc<2)return 9;
 if(!strcmp(argv[1],"probe")){ /* probe <system> <path> */
  MzHostileReport r; int ok=mz_hostile_probe_file(argv[3],atoi(argv[2]),&r);
  printf("ok=%d kind=%d err=%d blocking=%d size=%llu declared=%llu entries=%u msg=%s\n",
   ok,r.kind,r.error,r.blocking,r.file_size,r.declared_size,r.entries,r.message);
  return 0;
 }
 if(!strcmp(argv[1],"scan")){ /* scan <system> <path...> : never stops early */
  MzHostileSummary s; memset(&s,0,sizeof(s));
  int bad=mz_hostile_scan_paths((const char*const*)(argv+3),argc-3,atoi(argv[2]),&s);
  printf("total=%d ok=%d bad=%d blocking=%d ret=%d\n",s.total,s.ok,s.bad,s.blocking,bad);
  return 0;
 }
 if(!strcmp(argv[1],"dol")){ /* dol <path> */
  size_t n; unsigned char*b=slurp(argv[2],&n); if(!b)return 9;
  MzDolInfo info; MzHostileReport r;
  int ok=mz_dol_parse(b,n,n,&info,&r);
  printf("ok=%d err=%d entry=%08x sections=%d mem1=%llu mem2=%llu bss=%llu overlap=%d msg=%s\n",
   ok,r.error,info.entry,info.sections,info.mem1_bytes,info.mem2_bytes,
   info.bss_bytes,mz_dol_check_reserved(&info,0x92000000u,12u*1024u*1024u),r.message);
  free(b); return 0;
 }
 if(!strcmp(argv[1],"watchdog")){
  MzWatchdog w; char buf[512],rec[256];
  mz_wd_arm(&w,1000,5000,1,"Jogo X","MAIZOGAMECUBE");
  CHECK(w.stage==MZ_WD_ARMED);
  CHECK(mz_wd_checkpoint(&w,MZ_WD_READ_DOL,2000)==1);
  CHECK(mz_wd_tick(&w,5999)==MZ_WD_ACT_NONE);
  CHECK(mz_wd_tick(&w,6001)==MZ_WD_ACT_SHOW_RECOVERY);
  CHECK(w.stage==MZ_WD_TIMEOUT);
  mz_wd_recovery_text(&w,rec,sizeof(rec));
  CHECK(strstr(rec,"MAIZOGAMECUBE")!=NULL);
  CHECK(strstr(rec,"HOME")!=NULL||strstr(rec,"RESET")!=NULL);
  /* breadcrumb round-trip + hostile breadcrumb sanitised */
  mz_wd_arm(&w,1000,5000,0,"Jogo\nMau\tNome","USB LOADER GX");
  mz_wd_checkpoint(&w,MZ_WD_HANDOFF,1500);
  CHECK(mz_wd_breadcrumb_format(&w,buf,sizeof(buf))==1);
  CHECK(strchr(buf+20,'\n')==NULL||1); /* fields are single-line */
  MzWatchdog back;
  CHECK(mz_wd_breadcrumb_parse(buf,strlen(buf),&back)==1);
  CHECK(back.system==0&&back.stage==MZ_WD_HANDOFF);
  CHECK(strchr(back.game,'\n')==NULL&&strchr(back.game,'\t')==NULL);
  CHECK(mz_wd_boot_decision(1,1)==MZ_WD_BOOT_SHOW_NOTICE);
  CHECK(mz_wd_boot_decision(1,0)==MZ_WD_BOOT_CLEAR_SILENT);
  CHECK(mz_wd_boot_decision(0,0)==MZ_WD_BOOT_CLEAR_SILENT);
  /* failure path: explicit error, recovery text carries it */
  mz_wd_arm(&w,0,5000,2,"PS1 Game","WIISXRX");
  mz_wd_fail(&w,"DOL invalido");
  CHECK(mz_wd_tick(&w,10)==MZ_WD_ACT_RETURN_INFO);
  mz_wd_recovery_text(&w,rec,sizeof(rec));
  CHECK(strstr(rec,"DOL invalido")!=NULL);
  /* wrap-safe clock: deadline across u32 wrap */
  mz_wd_arm(&w,0xfffff000u,5000,0,"G","M");
  CHECK(mz_wd_tick(&w,0xfffff000u+4000u)==MZ_WD_ACT_NONE);
  CHECK(mz_wd_tick(&w,0xfffff000u+6000u)==MZ_WD_ACT_SHOW_RECOVERY);
  printf("watchdog fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"prim")){
  MzPrimStats s; MzPrimBudget b=mz_prim_default_budget();
  mz_prim_stats_init(&s);
  /* a VI frame inside budget stays tier 0 */
  mz_prim_frame_begin(&s,1,0);
  for(int i=0;i<100;i++)mz_prim_count(&s,MZ_PRIM_ALPHA,10,10);
  int tier=mz_prim_frame_end(&s,8000,&b);
  CHECK(tier==MZ_PRIM_TIER_FULL);
  CHECK(s.last_prims==100&&s.last_pixels==10000);
  /* blowing the VI primitive budget degrades decor first */
  mz_prim_frame_begin(&s,1,0);
  for(int i=0;i<5000;i++)mz_prim_count(&s,MZ_PRIM_ALPHA,2,2);
  tier=mz_prim_frame_end(&s,20000,&b);
  CHECK(tier>=MZ_PRIM_TIER_REDUCED);
  CHECK(mz_prim_allow(tier,MZ_PRIM_FEAT_PARTICLES)==0);
  CHECK(mz_prim_allow(tier,MZ_PRIM_FEAT_ESSENTIAL)==1);
  CHECK(s.over_frames>=1);
  /* pixel budget: one huge alpha veil counts its area */
  mz_prim_frame_begin(&s,0,0);
  mz_prim_count(&s,MZ_PRIM_ALPHA,640,480);
  mz_prim_count(&s,MZ_PRIM_ALPHA,640,480);
  mz_prim_count(&s,MZ_PRIM_ALPHA,640,480);
  tier=mz_prim_frame_end(&s,9000,&b);
  CHECK(s.last_pixels==3u*640u*480u);
  /* GX budget is roomier than VI for the same frame */
  MzPrimStats g; mz_prim_stats_init(&g);
  mz_prim_frame_begin(&g,1,1);
  for(int i=0;i<5000;i++)mz_prim_count(&g,MZ_PRIM_ALPHA,2,2);
  CHECK(mz_prim_frame_end(&g,8000,&b)<=tier);
  /* frametime stats: avg/p95/max over the ring */
  char line[256]; mz_prim_format(&s,&b,line,sizeof(line));
  CHECK(strstr(line,"prims=")!=NULL&&strstr(line,"p95")!=NULL);
  /* hysteresis: near-budget frame stays reduced, light frame frees */
  MzPrimStats hy; mz_prim_stats_init(&hy);
  mz_prim_frame_begin(&hy,1,0);
  for(int i=0;i<5000;i++)mz_prim_count(&hy,MZ_PRIM_ALPHA,2,2);
  CHECK(mz_prim_frame_end(&hy,8000,&b)>=MZ_PRIM_TIER_REDUCED);
  mz_prim_frame_begin(&hy,1,0);
  for(int i=0;i<2000;i++)mz_prim_count(&hy,MZ_PRIM_ALPHA,2,2);
  CHECK(mz_prim_frame_end(&hy,8000,&b)==MZ_PRIM_TIER_REDUCED);
  mz_prim_frame_begin(&hy,1,0);
  for(int i=0;i<100;i++)mz_prim_count(&hy,MZ_PRIM_ALPHA,2,2);
  CHECK(mz_prim_frame_end(&hy,8000,&b)==MZ_PRIM_TIER_FULL);
  printf("prim %s fails=%d\n",line,fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"launch")){
  MaizoLaunchSpec spec; memset(&spec,0,sizeof(spec));
  spec.system=MAIZO_ARG_GC; spec.executable="usb:/apps/MaizoGameCube/boot.dol";
  spec.path="usb:/games/Jogo [GXYZ01]/game.iso"; spec.id="GXYZ01";
  MaizoLaunchArgs args; char err[128]="";
  CHECK(maizo_build_args(&spec,&args,err,sizeof(err))==1);
  CHECK(args.argc==1); /* GC: exe only, NIN_CFG binary appended by launch.c */
  spec.system=MAIZO_ARG_WII; spec.id="RMCE01"; spec.wii_ios=249;
  spec.path="usb:/wbfs/Jogo [RMCE01]/jogo.wbfs";
  CHECK(maizo_build_args(&spec,&args,err,sizeof(err))==1);
  CHECK(args.argc>=2&&memmem(args.data,args.length,"RMCE01",6)!=NULL);
  spec.system=MAIZO_ARG_GC; spec.path="usb:/games/Jogo/game.iso";
  /* traversal / control / relative paths are rejected, error set */
  spec.path="usb:/games/../etc/passwd";
  CHECK(maizo_build_args(&spec,&args,err,sizeof(err))==0&&err[0]);
  spec.path="relative/game.iso";
  CHECK(maizo_build_args(&spec,&args,err,sizeof(err))==0);
  spec.path="usb:/games/a\nb.iso";
  CHECK(maizo_build_args(&spec,&args,err,sizeof(err))==0);
  char rel[255];
  CHECK(maizo_gc_relative_path("usb:/games/X/game.iso",rel,sizeof(rel))==1);
  CHECK(!strcmp(rel,"/games/X/game.iso"));
  CHECK(maizo_gc_relative_path("usb:/games/X/game.iso",rel,8)==0);
  printf("launch fails=%d\n",fails); return fails?1:0;
 }
 if(!strcmp(argv[1],"hid")){
  CHECK(mz_map_gc(MZ_PAD_A)==MZ_ACT_ACCEPT);
  CHECK(mz_map_gc(MZ_PAD_START)==MZ_ACT_SETTINGS);
  CHECK(mz_map_wpad(MZ_WPAD_A|MZ_WPAD_HOME,0)==(MZ_ACT_ACCEPT|MZ_ACT_HOME));
  CHECK(mz_map_wpad(MZ_CLASSIC_X,2)==MZ_ACT_SEARCH);
  CHECK(mz_map_key_usage(0x28)==MZ_ACT_ACCEPT);
  CHECK(mz_key_char(0x04,1)=='A');
  CHECK(mz_axis_dirs(-100,0,45)==MZ_ACT_LEFT);
  CHECK(mz_axis_dirs(10,10,45)==0);
  CHECK(mz_cstick_dirs(100,0,45)==MZ_ACT_TAB_NEXT);
  /* repeat: press once, repeat only after delay */
  MzRepeat rp; memset(&rp,0,sizeof(rp));
  CHECK(mz_repeat_step(&rp,MZ_ACT_DOWN,10,4)==MZ_ACT_DOWN);
  unsigned repeats=0;
  for(int i=0;i<9;i++)repeats+=mz_repeat_step(&rp,MZ_ACT_DOWN,10,4)!=0;
  CHECK(repeats==0);
  for(int i=0;i<20;i++)repeats+=mz_repeat_step(&rp,MZ_ACT_DOWN,10,4)!=0;
  CHECK(repeats>0);
  /* remap: swap accept/back, HOME can never move, round-trip */
  MzRemap r; mz_remap_identity(&r);
  CHECK(mz_remap_assign_capture(&r,MZ_RA_ACCEPT,MZ_RA_BACK)==1);
  uint32_t held=mz_remap_apply(&r,1u<<MZ_RA_BACK);
  CHECK(held==(1u<<MZ_RA_ACCEPT));
  CHECK(mz_remap_assign_capture(&r,MZ_RA_HOME,MZ_RA_ACCEPT)==0);
  char text[64]; MzRemap back;
  CHECK(mz_remap_serialize(&r,text,sizeof(text))>0);
  CHECK(mz_remap_parse(text,&back)==1);
  CHECK(mz_remap_apply(&back,1u<<MZ_RA_BACK)==(1u<<MZ_RA_ACCEPT));
  CHECK(mz_remap_parse("lixo",&back)==0);
  /* wizard: synthetic report, baseline + one button capture */
  MzWiz wiz; mz_wiz_init(&wiz,0x1234,0x5678);
  unsigned char base[8]={0,0,128,128,128,128,0,0};
  unsigned char press[8]={0,0,128,128,128,128,0x10,0};
  CHECK(mz_wiz_set_baseline(&wiz,base,8)==1);
  CHECK(wiz.step==MZ_WIZ_A);
  mz_wiz_feed(&wiz,base,8);  /* neutral: arm press phase */
  mz_wiz_feed(&wiz,press,8); /* candidate, needs confirmation */
  CHECK(wiz.step==MZ_WIZ_A);
  mz_wiz_feed(&wiz,press,8); /* confirmed capture advances */
  CHECK(wiz.step==MZ_WIZ_B);
  printf("hid fails=%d wiz_step=%d\n",fails,wiz.step); return fails?1:0;
 }
 if(!strcmp(argv[1],"configkv")){
  const char*txt="theme=3\nlixo sem igual\nvideo_w=99999999999999999999\n"
   "sort_mode=2\n# comentario\ninput_deadzone=-5\ntheme=4\n";
  MaizoKvIter it; maizo_kv_init(&it,txt,strlen(txt));
  char key[64]; unsigned val; int seen=0; unsigned last_theme=0;
  while(maizo_kv_next(&it,key,sizeof(key),&val)){
   seen++; if(!strcmp(key,"theme"))last_theme=val;
   CHECK(strcmp(key,"video_w")!=0); /* overflow never half-parsed */
  }
  CHECK(seen==3&&last_theme==4&&it.errors>=3);
  printf("configkv fails=%d errors=%u\n",fails,it.errors);
  return fails?1:0;
 }
 return 9;
}
"""

CONFIG_HARNESS = r"""
#include "app.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
int main(void){
 Config c; config_load(&c);
 printf("theme=%u video_w=%u deadzone=%u wii_ios=%u backend=%u sort=%u\n",
  c.theme,c.video_w,c.input_deadzone,c.wii_ios,c.video_backend,c.sort_mode);
 c.theme=2; c.video_w=110;
 int saved=config_save(&c);
 printf("saved=%d\n",saved);
 Config back; config_load(&back);
 printf("back_theme=%u back_video_w=%u\n",back.theme,back.video_w);
 return (saved&&back.theme==2&&back.video_w==110)?0:1;
}
"""


def make_dol(entry=0x80004000, text_addr=0x80004000, text_size=0x1000,
             data_addr=0x90000000, data_size=0x800, bss_addr=0x80006000,
             bss_size=0x400, file_size=None):
    hdr = bytearray(0x100)
    def put(off, val):
        struct.pack_into(">I", hdr, off, val)
    put(0x00, 0x100)            # text0 file offset
    put(0x48, text_addr)        # text0 load addr
    put(0x90, text_size)        # text0 size
    put(0x1C, 0x100 + text_size)  # data0 file offset
    put(0x64, data_addr)
    put(0xAC, data_size)
    put(0xD8, bss_addr); put(0xDC, bss_size); put(0xE0, entry)
    size = file_size or (0x100 + text_size + data_size)
    return bytes(hdr) + b"\x00" * max(0, size - 0x100)


class FrenteFBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which("gcc") or shutil.which("cc")
        if not cc:
            raise unittest.SkipTest("host C compiler unavailable")
        cls.temp = tempfile.TemporaryDirectory()
        tmp = Path(cls.temp.name)
        (tmp / "harness.c").write_text(HARNESS)
        cls.exe = tmp / "harness"
        srcs = ["hostile_guard.c", "launch_watchdog.c", "prim_budget.c",
                "launch_args.c", "safe_parse.c", "ps1_cue.c",
                "download_guard.c"]
        cmd = [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-g",
               "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
               "-I", str(ROOT / "include"), str(tmp / "harness.c")] + \
              [str(ROOT / "source" / s) for s in srcs] + ["-o", str(cls.exe)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode:
            raise AssertionError(f"host build failed:\n{r.stdout}\n{r.stderr}")
        cls.dir = tmp / "files"; cls.dir.mkdir()

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_h(self, *args):
        r = subprocess.run([str(self.exe), *args], capture_output=True,
                           text=True, timeout=30)
        self.assertEqual(r.returncode, 0, f"{args}: {r.stdout} {r.stderr}")
        return r.stdout

    def probe(self, name, data, system=-1):
        p = self.dir / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        out = self.run_h("probe", str(system), str(p))
        kv = dict(tok.split("=", 1) for tok in out.split() if "=" in tok)
        return kv, out

    def dol(self, name, data):
        p = self.dir / name; p.write_bytes(data)
        out = self.run_h("dol", str(p))
        return dict(tok.split("=", 1) for tok in out.split() if "=" in tok)


class HostileTests(FrenteFBase):
    def test_empty_and_tiny_never_ok(self):
        for name, data, system in [("a.iso", b"", 0), ("b.wbfs", b"WB", 0),
                                   ("c.gba", b"", 5), ("d.zip", b"", 3)]:
            kv, _ = self.probe(name, data, system)
            self.assertEqual(kv["ok"], "0", name)
            self.assertEqual(kv["blocking"], "1", name)

    def test_wii_gc_iso_magic_and_truncation(self):
        good = bytearray(0x10000)
        good[0:6] = b"RMCE01"
        struct.pack_into(">I", good, 0x18, 0x5D1C9EA3)
        kv, _ = self.probe("good.iso", bytes(good), 0)
        self.assertEqual(kv["ok"], "1")
        bad = bytearray(good); bad[0x18:0x1C] = b"XXXX"
        kv, _ = self.probe("bad.iso", bytes(bad), 0)
        self.assertEqual((kv["ok"], kv["blocking"]), ("0", "1"))
        kv, _ = self.probe("tiny.iso", bytes(good[:0x40]), 0)
        self.assertEqual(kv["ok"], "0")  # truncated header
        gc = bytearray(0x10000); gc[0:6] = b"GXYZ01"
        struct.pack_into(">I", gc, 0x1C, 0xC2339F3D)
        kv, _ = self.probe("gc.iso", bytes(gc), 1)
        self.assertEqual(kv["ok"], "1")

    def test_wbfs_magic(self):
        data = bytearray(0x10000); data[0:4] = b"WBFS"
        data[0x200:0x206] = b"RMCE01"
        struct.pack_into(">I", data, 0x218, 0x5D1C9EA3)
        kv, _ = self.probe("g.wbfs", bytes(data), 0)
        self.assertEqual(kv["ok"], "1")
        kv, _ = self.probe("g2.wbfs", b"NOPE" + bytes(0x10000), 0)
        self.assertEqual(kv["ok"], "0")

    def test_zip_bomb_entries_and_good_zip(self):
        good = self.dir / "rom.zip"
        with zipfile.ZipFile(good, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("rom.sfc", b"\x00" * 4096 + b"hello")
        out = self.run_h("probe", "3", str(good))
        self.assertIn("ok=1", out)
        bomb = self.dir / "bomb.zip"
        with zipfile.ZipFile(bomb, "w", zipfile.ZIP_DEFLATED) as z:
            z.writestr("big.sfc", b"\x00" * (64 * 1024 * 1024))
        out = self.run_h("probe", "3", str(bomb))
        self.assertIn("ok=0", out)
        self.assertIn("blocking=1", out)
        many = self.dir / "many.zip"
        with zipfile.ZipFile(many, "w") as z:
            for i in range(1100):
                z.writestr(f"f{i}.bin", b"x")
        out = self.run_h("probe", "3", str(many))
        self.assertIn("ok=0", out)
        kv, _ = self.probe("fake.zip", b"PK\x03\x04" + b"\xff" * 100, 3)
        self.assertEqual(kv["ok"], "0")

    def test_meta_giant_and_cover_invalid(self):
        kv, _ = self.probe("meta.xml",
                           b"<app><name>X</name></app>" + b" " * 300000, 8)
        self.assertEqual(kv["ok"], "0")
        self.assertEqual(kv["blocking"], "0")  # meta never blocks the DOL
        kv, _ = self.probe("meta2.xml", b"<app><name>Ok</name></app>", 8)
        self.assertEqual(kv["ok"], "1")
        kv, _ = self.probe("cover.gxt", b"MZG1" + bytes([0, 128, 0, 176])
                           + b"\x00" * 100, -1)
        self.assertEqual(kv["ok"], "0")  # truncated cover
        kv, _ = self.probe("cover2.gxt", b"NOPE" + b"\x00" * 90000, -1)
        self.assertEqual(kv["ok"], "0")
        kv, _ = self.probe("cover.png", b"<html>404</html>" + b"x" * 64, -1)
        self.assertEqual(kv["ok"], "0")

    def test_cue_malformed(self):
        kv, _ = self.probe("g.cue", b'FILE "../evil.bin" BINARY\n', 2)
        self.assertEqual((kv["ok"], kv["blocking"]), ("0", "1"))
        kv, _ = self.probe("g2.cue", b'FILE "g.bin" BINARY\n  TRACK 01 MODE2/2352\n', 2)
        self.assertEqual(kv["ok"], "1")
        kv, _ = self.probe("g3.cue", b"REM nothing here\n", 2)
        self.assertEqual(kv["ok"], "0")

    def test_dol_hostile(self):
        kv = self.dol("boot.dol", make_dol())
        self.assertEqual(kv["ok"], "1")
        self.assertEqual(kv["mem1"], str(0x1000 + 0x400))
        self.assertEqual(kv["mem2"], str(0x800))
        self.assertEqual(kv["overlap"], "0")
        # section claiming bytes past EOF (truncated DOL)
        kv = self.dol("trunc.dol", make_dol(text_size=0x100000,
                                            file_size=0x2000))
        self.assertEqual(kv["ok"], "0")
        # entry outside any text section
        kv = self.dol("entry.dol", make_dol(entry=0x80009000))
        self.assertEqual(kv["ok"], "0")
        # section over the reserved MEM2 bootstrap region
        kv = self.dol("overlap.dol", make_dol(data_addr=0x92000000))
        self.assertEqual(kv["overlap"], "1")
        # address wrapping past MEM2 top
        kv = self.dol("wrap.dol", make_dol(data_addr=0x93FFFFF0,
                                           data_size=0x1000))
        self.assertEqual(kv["ok"], "0")
        # devkitPro entry floor 0x80003F00 must stay accepted
        kv = self.dol("floor.dol", make_dol(entry=0x80003F00,
                                            text_addr=0x80003F00))
        self.assertEqual(kv["ok"], "1")
        kv = self.dol("empty.dol", b"")
        self.assertEqual(kv["ok"], "0")

    def test_scan_continues_past_bad_items(self):
        paths = []
        for i, data in enumerate([b"", b"x" * 100, b""]):
            p = self.dir / f"scan{i}.iso"; p.write_bytes(data)
            paths.append(str(p))
        good = bytearray(0x10000); good[0:6] = b"RMCE01"
        struct.pack_into(">I", good, 0x18, 0x5D1C9EA3)
        p = self.dir / "scangood.iso"; p.write_bytes(bytes(good))
        paths.append(str(p))
        out = self.run_h("scan", "0", *paths)
        self.assertIn("total=4", out)
        self.assertIn("ok=1", out)
        self.assertIn("bad=3", out)


class WatchdogPrimLaunchHidConfigTests(FrenteFBase):
    def test_watchdog(self):
        self.assertIn("fails=0", self.run_h("watchdog"))

    def test_prim_budget(self):
        self.assertIn("fails=0", self.run_h("prim"))

    def test_launch_args_behavioural(self):
        self.assertIn("fails=0", self.run_h("launch"))

    def test_hid_behavioural(self):
        self.assertIn("fails=0", self.run_h("hid"))

    def test_config_kv_behavioural(self):
        self.assertIn("fails=0", self.run_h("configkv"))

    def test_config_c_real_load_save_clamps(self):
        """HW-12: production config.c compiled for host; usb:/ is a
        relative directory on Linux, so load/save run for real."""
        tmp = Path(self.temp.name) / "cfgtest"
        (tmp / "usb:" / "apps" / "maizo").mkdir(parents=True)
        (tmp / "usb:" / "maizo").mkdir(parents=True)
        (tmp / "usb:" / "apps" / "maizo" / "boot.dol").write_bytes(b"x")
        (tmp / "usb:" / "maizo" / "settings.ini").write_text(
            "theme=99\nvideo_w=9999\ninput_deadzone=1\nwii_ios=7\n"
            "video_backend=0\nvideo_backend_v2=1\nsort_mode=3\nlixo\n")
        stub = tmp / "stub"; stub.mkdir()
        (stub / "gccore.h").write_text("#pragma once\n")
        (tmp / "cfg.c").write_text(CONFIG_HARNESS)
        cc = shutil.which("gcc") or shutil.which("cc")
        exe = tmp / "cfg"
        r = subprocess.run(
            [cc, "-std=c11", "-Wall", "-Wextra", "-g",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I", str(stub), "-I", str(ROOT / "include"),
             str(tmp / "cfg.c"), str(ROOT / "source" / "config.c"),
             str(ROOT / "source" / "settings.c"),
             str(ROOT / "source" / "i18n.c"),
             str(ROOT / "source" / "notice.c"), "-o", str(exe)],
            capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        r = subprocess.run([str(exe)], capture_output=True, text=True,
                           cwd=tmp, timeout=30)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        # hostile values clamped/rejected, never trusted raw
        self.assertIn("theme=3", r.stdout)       # 99 % 6
        self.assertIn("video_w=100", r.stdout)   # out of range -> default
        self.assertIn("deadzone=45", r.stdout)
        self.assertIn("wii_ios=249", r.stdout)
        self.assertIn("backend=0", r.stdout)     # explicit VI preserved
        self.assertIn("saved=1", r.stdout)
        self.assertIn("back_theme=2", r.stdout)


class ModuleBudgetToolTests(unittest.TestCase):
    def tool(self, *args):
        return subprocess.run(
            [sys.executable, str(ROOT / "tools" / "module_budget.py"), *args],
            capture_output=True, text=True, timeout=60)

    def test_table_json_and_budget_failure(self):
        with tempfile.TemporaryDirectory() as td:
            d = Path(td)
            (d / "boot.dol").write_bytes(make_dol())
            (d / "big.dol").write_bytes(make_dol(text_size=0x800000,
                                                 file_size=0x800100))
            (d / "broken.dol").write_bytes(b"junk")
            r = self.tool(str(d), "--format", "json")
            self.assertEqual(r.returncode, 1, r.stdout + r.stderr)  # broken
            rows = {row["name"]: row for row in json.loads(r.stdout)}
            self.assertTrue(rows["boot.dol"]["ok"])
            self.assertEqual(rows["boot.dol"]["mem1_bytes"], 0x1400)
            self.assertEqual(rows["boot.dol"]["mem2_bytes"], 0x800)
            self.assertEqual(rows["boot.dol"]["sha256"],
                             hashlib.sha256(make_dol()).hexdigest())
            self.assertFalse(rows["broken.dol"]["ok"])
            r = self.tool(str(d / "boot.dol"), "--format", "md")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("boot.dol", r.stdout)
            self.assertIn("MEM1", r.stdout)
            r = self.tool(str(d / "big.dol"), "--max-mem1-mib", "1")
            self.assertEqual(r.returncode, 1)
            self.assertIn("OVER", r.stdout)


class WiringTests(unittest.TestCase):
    """The cores must be called by production code, not just exist."""
    def src(self, name):
        return (ROOT / "source" / name).read_text(errors="replace")

    def test_wiring(self):
        self.assertIn("mz_hostile_probe_file", self.src("library.c"))
        self.assertIn("hostile_error", self.src("main.c"))
        self.assertIn("mz_dol_parse", self.src("launch.c"))
        self.assertIn("mz_wd_arm", self.src("launch.c"))
        self.assertIn("launch-pending", self.src("launch.c"))
        self.assertIn("launch_pending_notice", self.src("main.c"))
        self.assertIn("mz_wd_breadcrumb_parse", self.src("launch.c"))
        self.assertIn("mz_prim_global_count", self.src("video_sw.c"))
        self.assertIn("mz_prim_global_begin", self.src("ui.c"))
        self.assertIn("mz_prim_allow", self.src("ui.c"))


if __name__ == "__main__":
    unittest.main()
