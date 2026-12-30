#!/usr/bin/env python3
"""Host source-contract regressions; NEVER substitutes for real Wii tests."""
import unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def src(path):return (ROOT/path).read_text(encoding="utf-8")
class FirstReleaseRegression(unittest.TestCase):
    def test_gc_autoboot_contract_never_truncates(self):
        a=src("source/launch_args.c")
        launch=src("source/launch.c")
        self.assertIn("char game_path[255]",a)
        self.assertIn("n>=cap",a)
        self.assertIn("MaizoNinCfgSizeCheck",launch)
        self.assertIn("maizo_gc_relative_path(g->path,n.GamePath",launch)
    def test_stock_wiimc_media_engine_remains(self):
        p=src("tools/patch_upstreams.py")
        self.assertIn("WiiMC browser null device entry guard",p)
        self.assertIn("WiiMC browser empty-parent underflow guard",p)
        self.assertIn("WiiMC empty media filename GetExt guard",p)
        self.assertIn("WiiMC ORIGINAL 3.0 media engine retained",p)
    def test_global_crt_calibration_is_inherited_by_games(self):
        launch=src("source/launch.c")
        self.assertIn("int x240=(int)c->video_x-50+(int)c->game_x240-50;",launch)
        self.assertIn("unsigned w480=c->video_w*c->game_w480/100u;",launch)
        self.assertIn("int y=(int)c->video_y-50;",launch)
        self.assertIn("n.VideoScale=(s8)scale",launch)
        self.assertIn("n.VideoOffset=(s8)x",launch)
        # The frontend VI TV standard is never exported blindly.
        self.assertNotIn("frontend_video_mode=",launch)
    def test_platform_icons_and_three_shelf_covers_have_resident_caches(self):
        ui=src("source/ui.c")
        cover=src("source/covers.c")
        self.assertIn("tab_halo((int)x+22,31+dy)",ui)
        self.assertIn("cover_draw_icon(&icon,x+10,17+dy,24,30)",ui)
        self.assertIn("static Cache cache[36]",cover)
        self.assertIn("kind==0?18:9",cover)
        self.assertIn("const int first=kind==1?0:kind==2?9:18",cover)
        self.assertNotIn("fopen(",ui)
    def test_homebrew_details_show_meta_description_and_per_game_options(self):
        lib=src("source/library.c")
        main=src("source/main.c")
        ui=src("source/ui.c")
        self.assertIn("maizo_parse_meta_xml",lib)
        self.assertIn('"short_description"',src("source/safe_parse.c"))
        self.assertIn("g->description",ui)
        self.assertIn("game_metadata(g,393)",ui)
        self.assertIn("state.settings_return=PAGE_DETAIL",main)
        self.assertIn("state.page=state.settings_return",main)
    def test_classic_first_run_does_not_overwrite_user_settings(self):
        c=src("source/config.c")
        self.assertIn("c->theme=5;",c)
        self.assertIn("c->layout=2;",c)
        self.assertIn('if(!strcmp(key,"theme"))c->theme=val%6;',c)
if __name__=="__main__":unittest.main()
