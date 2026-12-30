#!/usr/bin/env python3
"""Recents history, accent-folded search and config robustness.

The folding logic is compiled and executed for real with host GCC
(HW-12); the recents/config wiring is checked as source contracts.
On-Wii behaviour (FAT writes, handoff) still needs the physical Wii.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <assert.h>
#include <string.h>
#include "text_fold.h"
int main(void){
 /* A-Z keyboard query finds accented UTF-8 titles */
 assert(maizo_text_match("A\xc3\xa7\xc3\xa3o Total","ACAO"));
 assert(maizo_text_match("Pok\xc3\xa9mon Snap","POKEMON"));
 assert(maizo_text_match("S\xc3\xa3o Paulo GP","SAO PAULO"));
 assert(maizo_text_match("\xc3\x87" "a Va","CA"));
 /* Raw Latin-1 bytes (FAT/meta.xml) fold the same way */
 assert(maizo_text_match("A\xe7\xe3o Total","ACAO"));
 assert(maizo_text_match("Pok\xe9mon","POKEMON"));
 /* Combining accent sequence */
 assert(maizo_text_match("Cafe\xcc\x81 Racer","CAFE"));
 /* Punctuation becomes a single space on both sides */
 assert(maizo_text_match("Mario Kart: Double Dash","MARIO KART"));
 assert(maizo_text_match("Mario Kart - Double Dash","KART DOUBLE"));
 assert(maizo_text_match("F-Zero GX","F ZERO"));
 assert(maizo_text_match("F-Zero GX","F-ZERO"));
 /* Apostrophe is dropped, not a word break */
 assert(maizo_text_match("Mario's Tennis","MARIOS"));
 /* Case and substring still work; blank query matches everything */
 assert(maizo_text_match("Super Mario World","mario"));
 assert(maizo_text_match("Super Mario World",""));
 assert(maizo_text_match("Super Mario World","   "));
 /* Non-matches stay non-matches */
 assert(!maizo_text_match("Super Mario World","ZELDA"));
 assert(!maizo_text_match("A\xc3\xa7\xc3\xa3o","ACAOX"));
 assert(!maizo_text_match(NULL,"MARIO"));
 /* Folded output shape */
 char out[64];
 maizo_fold_text("  Pok\xc3\xa9mon:  Snap! ",out,sizeof(out));
 assert(!strcmp(out,"pokemon snap"));
 return 0;
}
"""


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="replace")


class FoldExecution(unittest.TestCase):
    def test_fold_header_executes(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        if not cc:
            self.skipTest("no host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "harness.c"
            exe = Path(tmp) / "harness"
            src.write_text(HARNESS)
            subprocess.run(
                [cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                 "-I", str(ROOT / "include"), str(src), "-o", str(exe)],
                check=True, capture_output=True, text=True)
            subprocess.run([str(exe)], check=True)


class RecentsContracts(unittest.TestCase):
    def test_record_before_handoff_forget_on_error(self):
        main = read("source/main.c")
        record = main.index("recents_record(&library_state,g);")
        launch = main.index("module_launch(g,&effective", record)
        forget = main.index("recents_forget(&library_state,g);", launch)
        self.assertLess(record, launch)
        self.assertLess(launch, forget)

    def test_recents_persistence_is_atomic_and_capped(self):
        config = read("source/config.c")
        self.assertIn("recents.txt", config)
        self.assertIn("MAIZO_RECENTS_MAX 32", config)
        self.assertIn("commit_file(tmp,p)", config)
        self.assertIn('"%s.bak"', config)

    def test_recents_loaded_and_sortable(self):
        library = read("source/library.c")
        self.assertIn("favorites_load(l);recents_load(l);", library)
        self.assertIn("library_sort_mode==3", library)
        self.assertIn("mode%5", library)
        settings = read("source/settings.c")
        self.assertIn("MZ_STR_RECENT_FIRST", settings)
        self.assertIn("v=&c->sort_mode;lim=5", settings)
        self.assertIn("c->sort_mode=val%5", read("source/config.c"))


class RobustnessContracts(unittest.TestCase):
    def test_settings_parse_skips_corrupt_lines(self):
        config = read("source/config.c")
        self.assertIn("while(fgets(line,sizeof(line),f))", config)
        self.assertIn('sscanf(line," %63[^=]=%u",key,&val)!=2)continue',
                      config)
        self.assertNotIn("while(fscanf(f,", config)

    def test_ps1_unplayable_formats_not_listed(self):
        library = read("source/library.c")
        allowed = [ln for ln in library.splitlines()
                   if "SYSTEM_PS1)return ext" in ln]
        self.assertEqual(len(allowed), 1)
        self.assertNotIn(".chd", allowed[0])
        self.assertNotIn(".m3u", allowed[0])
        # The launch-side guard stays as defence in depth.
        self.assertIn('ext_is(s->path,".chd")',
                      read("source/launch_args.c"))

    def test_search_uses_folding(self):
        self.assertIn("maizo_text_match(s,q)", read("source/library.c"))


if __name__ == "__main__":
    unittest.main()
