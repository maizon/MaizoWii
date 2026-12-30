#!/usr/bin/env python3
"""Frente D: CP-02 matching classicos, CP-03 midia/homebrew,
CP-10/CP-11 metadados + database versionada, CP-14 capa travada.

Host-compiles the production core (source/cover_match.c) and runs
real assertions; integration contracts check library/covers/
cover_download/main/ui wiring. Wii/FAT/network NOT established here.
"""
from pathlib import Path
import importlib.util
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

HARNESS = r"""
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "cover_match.h"

static int has(char out[][160], int n, const char *want){
 for(int i=0;i<n;i++) if(!strcmp(out[i],want)) return i;
 return -1;
}
int main(void){
 /* CP-02 parse: regiao/revisao/disco/hack declarados saem do titulo
  * base, mas ficam registrados (nunca adivinhados). */
 MzTitleInfo t;
 mz_title_parse("Final Fantasy VII (USA) (Disc 2) (Rev 1)", &t);
 assert(!strcmp(t.base,"Final Fantasy VII"));
 assert(!strcmp(t.region,"USA") && t.disc==2);
 assert(!strcmp(t.revision,"1") && !(t.flags&MZ_TF_HACK));
 mz_title_parse("Chrono Trigger [T+Por_CBT] (J) [!]", &t);
 assert(!strcmp(t.base,"Chrono Trigger"));
 assert(!strcmp(t.region,"JAPAO"));
 assert(t.flags&MZ_TF_TRANSLATION);
 mz_title_parse("Super Mario World (Europe) (En,Fr,De) (Rev A) [h1]", &t);
 assert(!strcmp(t.base,"Super Mario World") && !strcmp(t.region,"EUROPA"));
 assert(!strcmp(t.revision,"A") && (t.flags&MZ_TF_HACK));
 mz_title_parse("Crash Bandicoot - CD1 [NTSC-U]", &t);
 assert(!strcmp(t.base,"Crash Bandicoot") && t.disc==1);
 assert(!strcmp(t.region,"USA"));
 mz_title_parse("Jogo Qualquer (Beta) (Proto)", &t);
 assert(t.flags&MZ_TF_BETA);
 mz_title_parse("Sem Tags Nenhuma", &t);
 assert(!strcmp(t.base,"Sem Tags Nenhuma") && !t.region[0] && !t.disc);

 /* CP-02 candidatos ordenados: exato > regiao declarada+disco >
  * regiao declarada > outras regioes > base; sem duplicados. */
 char cand[10][160];
 int n = mz_title_candidates("Final Fantasy VII (USA) (Disc 2)", cand, 10);
 assert(n>=4);
 assert(!strcmp(cand[0],"Final Fantasy VII (USA) (Disc 2)"));
 assert(has(cand,n,"Final Fantasy VII (USA)")>0);
 assert(has(cand,n,"Final Fantasy VII (Europe) (Disc 2)")>0);
 assert(has(cand,n,"Final Fantasy VII")>0);
 assert(has(cand,n,"Final Fantasy VII (USA)") <
        has(cand,n,"Final Fantasy VII (Europe) (Disc 2)"));
 n = mz_title_candidates("Chrono Trigger [T+Por]", cand, 10);
 assert(has(cand,n,"Chrono Trigger (USA)")>=0);
 assert(has(cand,n,"Chrono Trigger")>=0);

 /* CP-02 melhor match com explicacao: disco errado nunca casa,
  * empate nao adivinha, hack declarado casa com a base avisando. */
 const char *prov[] = {"Final Fantasy VII (USA) (Disc 1)",
                       "Final Fantasy VII (Europe) (Disc 2)",
                       "Final Fantasy VII (USA) (Disc 2)"};
 int score=0; char why[96];
 int best = mz_cover_match_best("Final Fantasy VII (USA) (Disc 2)",
                                prov,3,&score,why,sizeof(why));
 assert(best==2 && score>=90 && why[0]);
 const char *only_d1[] = {"Final Fantasy VII (USA) (Disc 1)"};
 best = mz_cover_match_best("Final Fantasy VII (USA) (Disc 2)",
                            only_d1,1,&score,why,sizeof(why));
 assert(best==-1 && strstr(why,"disco"));
 const char *tie[] = {"Mario (Europe)","Mario (Japan)"};
 best = mz_cover_match_best("Mario",tie,2,&score,why,sizeof(why));
 assert(best==-1 && strstr(why,"ambiguo"));
 const char *hack[] = {"Chrono Trigger (USA)"};
 best = mz_cover_match_best("Chrono Trigger [T+Por]",hack,1,
                            &score,why,sizeof(why));
 assert(best==0 && strstr(why,"traducao"));
 const char *none[] = {"Outro Jogo (USA)"};
 best = mz_cover_match_best("Mario (USA)",none,1,&score,why,sizeof(why));
 assert(best==-1 && why[0]);

 /* CP-03 arte local: homebrew usa icon.png do proprio app; midia
  * usa poster sidecar; jogo aceita arte propria ao lado do arquivo. */
 char art[6][512];
 n = mz_local_art_candidates(8,"sd:/apps/wiimc/boot.dol",art,6);
 assert(n>=1 && !strcmp(art[0],"sd:/apps/wiimc/icon.png"));
 n = mz_local_art_candidates(7,"usb:/movies/Filme Legal.mkv",art,6);
 assert(n>=3 && !strcmp(art[0],"usb:/movies/Filme Legal.png"));
 int found_poster=0;
 for(int i=0;i<n;i++) if(strstr(art[i],"poster.png")) found_poster=1;
 assert(found_poster);
 n = mz_local_art_candidates(3,"usb:/roms/snes/Mario.sfc",art,6);
 assert(n>=1 && !strcmp(art[0],"usb:/roms/snes/Mario.png"));
 assert(mz_local_art_candidates(99,"usb:/x.iso",art,6)==0);
 assert(mz_local_art_candidates(7,NULL,art,6)==0);

 /* CP-10/CP-11 titles.tsv v1 (5 col) e v2 (9 col) no mesmo parser;
  * invalido e rejeitado inteiro, nunca meio-aplicado. */
 MzMeta m;
 assert(mz_meta_parse_line(
   "SNES\tSuper Mario World (USA)\tSuper Mario World\t1990\tUSA\n",&m));
 assert(m.system==3 && m.year==1990 && !strcmp(m.region,"USA"));
 assert(!m.publisher[0] && m.players==0);
 assert(mz_meta_parse_line(
   "PS1\tCrash (USA)\tCrash Bandicoot\t1996\tUSA\tNaughty Dog\t"
   "Plataforma\t1\tUm bandicoot gira.\n",&m));
 assert(!strcmp(m.publisher,"Naughty Dog"));
 assert(!strcmp(m.genre,"Plataforma") && m.players==1);
 assert(strstr(m.description,"bandicoot"));
 assert(!mz_meta_parse_line("XXX\tA\tB\t1990\tUSA\n",&m));
 assert(!mz_meta_parse_line("SNES\t\tB\t1990\tUSA\n",&m));
 assert(!mz_meta_parse_line("SNES\tA\tB\t1800\tUSA\n",&m));
 assert(!mz_meta_parse_line("SNES\tA\tB\t1990\tUSA\tP\tG\t99\tD\n",&m));
 assert(!mz_meta_parse_line("# comentario\n",&m));

 /* CP-11 cabecalho versionado + linha TITLES do GameTDB viram
  * informacao visivel (fonte/data/versao), sem inventar data. */
 MzDbInfo db;
 assert(mz_db_header_parse(
   "#MAIZODB2\tversion=2\tsource=No-Intro SNES\tdate=2026-12-30\t"
   "records=42\n",&db));
 assert(db.version==2 && db.records==42);
 assert(!strcmp(db.source,"No-Intro SNES"));
 assert(!strcmp(db.date,"2026-12-30"));
 char info[160];
 mz_db_info_format(&db,info,sizeof(info));
 assert(strstr(info,"No-Intro") && strstr(info,"2026-12-30"));
 assert(mz_db_wiitdb_parse(
   "TITLES = https://www.gametdb.com (type: Wii language: EN "
   "version: 20250826093514)\n",&db));
 assert(strstr(db.source,"GameTDB") && !strcmp(db.date,"2025-08-26"));
 assert(!mz_db_header_parse("# qualquer coisa\n",&db));
 memset(&db,0,sizeof(db));
 mz_db_info_format(&db,info,sizeof(info));
 assert(strstr(info,"sem database")); /* honesto, nao inventa */

 /* CP-14 trava: lote nunca sobrescreve capa travada (nem com
  * atualizar); escolha explicita do jogo pode trocar e retravar. */
 assert(mz_lock_decision(1,0,1)==MZ_LOCK_SKIP);
 assert(mz_lock_decision(1,0,0)==MZ_LOCK_SKIP);
 assert(mz_lock_decision(1,1,1)==MZ_LOCK_ALLOW);
 assert(mz_lock_decision(0,0,1)==MZ_LOCK_ALLOW);
 MzCoverLock locks[2]; char line[256];
 assert(mz_lock_parse_line("3\tSUPER-MARIO-WORLD\tlocal\n",&locks[0]));
 assert(mz_lock_parse_line("0\tRMCE01\tgametdb\n",&locks[1]));
 assert(mz_lock_contains(locks,2,3,"super-mario-world"));
 assert(!mz_lock_contains(locks,2,3,"OUTRO"));
 assert(!mz_lock_contains(locks,2,0,"SUPER-MARIO-WORLD"));
 int ln = mz_lock_format_line(&locks[0],line,sizeof(line));
 assert(ln>0 && strstr(line,"SUPER-MARIO-WORLD"));
 MzCoverLock back;
 assert(mz_lock_parse_line(line,&back) && back.system==3);
 assert(!mz_lock_parse_line("99\tX\tlocal\n",&back));
 assert(!mz_lock_parse_line("3\t\tlocal\n",&back));
 puts("frenteD core OK");
 return 0;
}
"""


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8", errors="ignore")


class FrenteDCore(unittest.TestCase):
    def test_core_c(self):
        cc = shutil.which("cc") or shutil.which("gcc")
        self.assertIsNotNone(cc)
        with tempfile.TemporaryDirectory() as td:
            src = Path(td) / "harness.c"
            exe = Path(td) / "harness"
            src.write_text(HARNESS, encoding="utf-8")
            subprocess.run(
                [cc, "-std=c99", "-Wall", "-Wextra", "-Werror",
                 "-Wno-unused-function",
                 "-I", str(ROOT / "include"), str(src),
                 str(ROOT / "source/cover_match.c"), "-o", str(exe)],
                check=True, capture_output=True, text=True)
            out = subprocess.run([str(exe)], check=True,
                                 capture_output=True, text=True)
            self.assertIn("frenteD core OK", out.stdout)

    def test_wiring(self):
        lib = read("source/library.c")
        dl = read("source/cover_download.c")
        covers = read("source/covers.c")
        ui = read("source/ui.c")
        main = read("source/main.c")
        app = read("include/app.h")
        # CP-02: candidatos normalizados no download + match na base
        self.assertIn("mz_title_candidates", dl)
        self.assertIn("mz_cover_match_best", lib)
        # CP-03: icon.png/poster local convertido sem rede no single
        self.assertIn("mz_local_art_candidates", dl)
        self.assertIn("maizo_cover_import_local", dl)
        self.assertIn("maizo_cover_import_local", main)
        # CP-10: campos completos no Game e no detalhe
        for token in ("publisher", "genre", "players"):
            self.assertIn(token, app)
            self.assertIn(token, ui)
        self.assertIn("g->genre[0]", ui)  # real genre, "--" só sem dado
        # CP-11: versao da base visivel (cover pick / ajustes)
        self.assertIn("maizo_database_info", lib)
        self.assertIn("maizo_database_info", ui)
        self.assertIn("mz_db_header_parse", lib)
        # CP-14: trava respeitada no lote e alternavel na UI
        self.assertIn("mz_lock_decision", dl)
        self.assertIn("cover_locked", covers)
        self.assertIn("cover_lock_set", covers)
        self.assertIn("TRAVAR CAPA", ui)
        # indice persiste metadados novos
        idx = read("include/library_index.h") + read("source/library_index.c")
        self.assertIn("publisher", idx)

    def test_importer_v2(self):
        spec = importlib.util.spec_from_file_location(
            "metaimport_d", ROOT / "tools/import_nointro_dat.py")
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        with tempfile.TemporaryDirectory() as td:
            dat = Path(td) / "snes.dat"
            dat.write_text(
                '<datafile><header><name>No-Intro SNES</name>'
                '<version>20261230</version></header>'
                '<game name="Super Mario World (USA)" year="1990" '
                'publisher="Nintendo" genre="Plataforma" players="2">'
                '<description>Super Mario World (USA)</description>'
                '<rom name="Super Mario World (USA).sfc"/></game>'
                '<game name="Crash (Europe) (Disc 1)">'
                '<rom name="Crash (Europe) (Disc 1).cue"/></game>'
                '</datafile>', encoding="utf-8")
            records = mod.import_dat("SNES", dat)
            rec = records[("SNES", "Super Mario World (USA)")]
            self.assertEqual(rec[0], "Super Mario World (USA)")
            self.assertEqual(rec[1], "1990")
            self.assertIn("Nintendo", rec)
            self.assertIn("Plataforma", rec)
            out = Path(td) / "titles.tsv"
            mod.write_titles(out, records, source="No-Intro SNES",
                             date="2026-12-30")
            text = out.read_text(encoding="utf-8")
            self.assertTrue(text.startswith("#MAIZODB2"))
            self.assertIn("source=No-Intro SNES", text)
            self.assertIn("date=2026-12-30", text)
            self.assertIn("Nintendo", text)

    def test_cover_sync_normalization_and_lock(self):
        spec = importlib.util.spec_from_file_location(
            "cover_sync_d", ROOT / "tools/cover_sync.py")
        mod = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mod)
        cands = mod.titles_for_lookup(
            "Final Fantasy VII (USA) (Disc 2) (Rev 1) [T+Por]")
        self.assertIn("Final Fantasy VII (USA) (Disc 2)", cands)
        self.assertIn("Final Fantasy VII (USA)", cands)
        with tempfile.TemporaryDirectory() as td:
            root = Path(td)
            (root / "maizo/covers").mkdir(parents=True)
            (root / "maizo/covers/locked.tsv").write_text(
                "3\tSUPER-MARIO-WORLD\tlocal\n", encoding="utf-8")
            locked = mod.load_locked_keys(root)
            self.assertIn(("snes", "SUPER-MARIO-WORLD"), locked)


if __name__ == "__main__":
    unittest.main()
