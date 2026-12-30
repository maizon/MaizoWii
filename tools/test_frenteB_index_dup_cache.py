#!/usr/bin/env python3
"""Frente B: CP-07 indexacao incremental, CP-09 duplicados,
CP-15 limpeza de cache orfao.

Host-compiles the production core (source/library_index.c) and runs
real assertions; integration contracts check library/covers/main/ui
wiring. Wii/FAT behaviour is NOT established here.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "library_index.h"

int main(void){
 /* CP-07 freshness: same size+mtime reuses; any change rescans;
  * unknown mtime (0, FAT quirk) never claims fresh. */
 assert(mz_index_fresh(1000, 12345, 1000, 12345) == 1);
 assert(mz_index_fresh(1000, 12345, 1001, 12345) == 0);
 assert(mz_index_fresh(1000, 12345, 1000, 12346) == 0);
 assert(mz_index_fresh(1000, 0, 1000, 0) == 0);
 assert(mz_index_fresh(0, 12345, 0, 12345) == 0);

 /* CP-07 honest progress: unknown total is indeterminate (-1),
  * never a fake percentage; known total clamps to 0..100. */
 assert(mz_progress_percent(5, 0) == -1);
 assert(mz_progress_percent(0, 42) == 0);
 assert(mz_progress_percent(21, 42) == 50);
 assert(mz_progress_percent(99, 42) == 100);
 assert(mz_progress_percent(-3, 42) == 0);

 /* CP-07 round-trip line format incl. escaping of tab/backslash. */
 MzIndexEntry e; memset(&e, 0, sizeof(e));
 e.system = 0; e.year = 2008; e.size_kb = 4096;
 e.file_size = 4194304LL; e.mtime = 1700000000LL;
 snprintf(e.path, sizeof(e.path), "usb:/wbfs/Mario [RMCE01].wbfs");
 snprintf(e.name, sizeof(e.name), "Mario\tKart \\ Wii");
 snprintf(e.id, sizeof(e.id), "RMCE01");
 snprintf(e.region, sizeof(e.region), "USA");
 char line[1200];
 int n = mz_index_format_line(&e, line, sizeof(line));
 assert(n > 0);
 MzIndexEntry back; memset(&back, 0, sizeof(back));
 assert(mz_index_parse_line(line, &back) == 1);
 assert(back.system == 0 && back.year == 2008 && back.size_kb == 4096);
 assert(back.file_size == 4194304LL && back.mtime == 1700000000LL);
 assert(strcmp(back.path, e.path) == 0);
 assert(strcmp(back.name, e.name) == 0);
 assert(strcmp(back.id, "RMCE01") == 0);
 assert(strcmp(back.region, "USA") == 0);
 /* malformed lines are rejected, never half-trusted */
 assert(mz_index_parse_line("garbage\n", &back) == 0);
 assert(mz_index_parse_line("99\tusb:/x.iso\tX\t\t\t\t0\t1\t1\t1\t\t\n", &back) == 0);
 assert(mz_index_parse_line("", &back) == 0);

 /* CP-07 checksum detects a flipped byte (truncated/corrupt index
  * must fall back to a full scan, not preload wrong games). */
 unsigned sum = mz_index_checksum(line, (size_t)n);
 char broken[1200]; memcpy(broken, line, (size_t)n + 1);
 broken[5] ^= 1;
 assert(mz_index_checksum(broken, (size_t)n) != sum);

 /* CP-09 duplicate keys: same Wii ID in ISO vs WBFS and SD vs USB
  * is one game; different region ID is NOT a duplicate; systems
  * never collide; no-ID games key on folded name per system. */
 char k1[160], k2[160], k3[160], k4[160], k5[160];
 mz_dup_key(0, "RMCE01", "Mario Kart Wii", k1, sizeof(k1));
 mz_dup_key(0, "RMCE01", "outro nome", k2, sizeof(k2));
 mz_dup_key(0, "RMCP01", "Mario Kart Wii", k3, sizeof(k3));
 mz_dup_key(1, "RMCE01", "Mario Kart Wii", k4, sizeof(k4));
 mz_dup_key(3, "", "Pokémon: Ação!", k5, sizeof(k5));
 assert(strcmp(k1, k2) == 0);
 assert(strcmp(k1, k3) != 0);
 assert(strcmp(k1, k4) != 0);
 char k6[160]; mz_dup_key(3, "", "pokemon acao", k6, sizeof(k6));
 assert(strcmp(k5, k6) == 0);
 /* empty name+id yields empty key: never grouped as duplicate */
 char k7[160]; mz_dup_key(3, "", "!!!", k7, sizeof(k7));
 assert(k7[0] == 0);

 /* CP-09 marking: primary = largest copy, then USB over SD;
  * duplicates point at the primary; nothing is hidden/removed. */
 MzDupRef refs[5] = {
  {0, "RMCE01", "Mario Kart", "sd:/wbfs/mk.wbfs", 3000},
  {0, "RMCE01", "Mario Kart", "usb:/wbfs/mk.iso", 4200},
  {0, "RMCP01", "Mario Kart", "usb:/wbfs/mk-pal.iso", 4200},
  {2, "", "Crash", "usb:/ps1/crash.cue", 500},
  {2, "", "crash", "sd:/ps1/crash.bin", 500},
 };
 int dup_of[5];
 int dups = mz_dup_mark(refs, 5, dup_of);
 assert(dups == 2);
 assert(dup_of[1] == -1);          /* largest copy is primary */
 assert(dup_of[0] == 1);
 assert(dup_of[2] == -1);          /* PAL is a different game */
 assert(dup_of[3] == -1);          /* tie: USB wins over SD */
 assert(dup_of[4] == 3);

 /* CP-15 orphan classification: only Maizo cache files are ever
  * candidates. Referenced covers and platform icons are kept;
  * user files (any other extension) are never touched; abandoned
  * .part downloads are candidates. */
 const char *referenced[] = {"RMCE01", "CRASH-BANDICOOT"};
 assert(mz_cache_classify("RMCE01.gxt", referenced, 2) == MZ_CACHE_KEEP);
 assert(mz_cache_classify("rmce01.GXT", referenced, 2) == MZ_CACHE_KEEP);
 assert(mz_cache_classify("OLDGAME.gxt", referenced, 2) == MZ_CACHE_ORPHAN);
 assert(mz_cache_classify("IWII.gxt", referenced, 2) == MZ_CACHE_KEEP);
 assert(mz_cache_classify("TGC2.gxt", referenced, 2) == MZ_CACHE_KEEP);
 assert(mz_cache_classify("RMCE01.gxt.part", referenced, 2) == MZ_CACHE_PART);
 assert(mz_cache_classify("download.part", referenced, 2) == MZ_CACHE_PART);
 assert(mz_cache_classify("minha-foto.png", referenced, 2) == MZ_CACHE_KEEP);
 assert(mz_cache_classify("leia-me.txt", referenced, 2) == MZ_CACHE_KEEP);
 assert(mz_cache_classify("jogo.iso", referenced, 2) == MZ_CACHE_KEEP);
 assert(mz_cache_classify(".gxt", referenced, 2) == MZ_CACHE_KEEP);
 assert(mz_cache_classify("", referenced, 2) == MZ_CACHE_KEEP);
 printf("FRENTEB CORE OK\n");
 return 0;
}
"""


class CoreTests(unittest.TestCase):
    def test_core_host_compiled(self):
        cc = shutil.which("gcc") or shutil.which("cc")
        if not cc:
            self.skipTest("No host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "harness.c"
            exe = Path(tmp) / "harness"
            src.write_text(HARNESS)
            subprocess.run(
                [cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                 # text_fold.h header-only helpers: unused ones warn
                 "-Wno-unused-function",
                 "-I", str(ROOT / "include"), str(src),
                 str(ROOT / "source/library_index.c"), "-o", str(exe)],
                check=True, capture_output=True, text=True)
            out = subprocess.run([str(exe)], check=True,
                                 capture_output=True, text=True)
            self.assertIn("FRENTEB CORE OK", out.stdout)


def read(p):
    return (ROOT / p).read_text(errors="ignore")


class IntegrationContracts(unittest.TestCase):
    def test_cp07_incremental_library(self):
        lib = read("source/library.c")
        # persisted index, checksum-gated preload, atomic save
        self.assertIn("library-index.tsv", lib)
        self.assertIn("mz_index_checksum", lib)
        self.assertIn("mz_index_fresh", lib)
        self.assertIn("library-index.tmp", lib)
        # reuse skips the identity probe; removed files are dropped
        # only after a complete (non-cancelled) scan
        self.assertIn("index_reused", lib)
        self.assertIn("index_removed", lib)
        self.assertIn("library_cancel", lib)
        app = read("include/app.h")
        self.assertIn("library_cancel", app)
        self.assertIn("dup_of", app)
        # honest progress in status: roots done/total + cancel hint
        self.assertIn("pastas", lib)
        self.assertIn("B cancela", lib)

    def test_cp09_duplicates_visible_not_hidden(self):
        lib = read("source/library.c")
        self.assertIn("mz_dup_mark", lib)
        self.assertIn("dup_count", lib)
        ui = read("source/ui.c")
        self.assertIn("DUPLICADO", ui)
        # duplicates stay listed: view filter must not drop dup_of
        self.assertNotIn("dup_of>=0)continue", lib.replace(" ", ""))

    def test_cp15_orphan_cleanup_needs_confirmation(self):
        covers = read("source/covers.c")
        self.assertIn("cover_orphan_report", covers)
        self.assertIn("cover_orphan_clean", covers)
        self.assertIn("mz_cache_classify", covers)
        main = read("source/main.c")
        # two-step: first press only reports, second confirms
        self.assertIn("cache_clean_armed", main)
        self.assertIn("cover_orphan_report", main)
        self.assertIn("cover_orphan_clean", main)
        settings = read("source/settings.c")
        self.assertIn("MZ_STR_CLEAN_ORPHAN", settings)


if __name__ == "__main__":
    unittest.main()
