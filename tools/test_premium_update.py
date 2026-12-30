#!/usr/bin/env python3
"""Premium 1.0 work-in-progress contract tests; never substitute for Wii tests."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def source(path):
    return (ROOT / path).read_text(encoding="utf-8")


class PremiumUpdateContracts(unittest.TestCase):
    def test_boot_splash_is_black_and_persistent_brand(self):
        ui = source("source/ui.c")
        section = ui[ui.index("void ui_boot_message("):ui.index("int ui_init(")]
        self.assertIn("quad(0,0,640,480,0xff000000u,0xff000000u)", section)
        self.assertIn("brand_overlay();", section)
        self.assertIn('label(25,23,"MAIZO",logo_scale', ui)
        self.assertNotIn('label(280,223,"MAIZO"', section)
        self.assertIn("clipped(px,447,stage", section)
        self.assertNotIn("INICIANDO WII HUB", section)
        main = source("source/main.c")
        for stage in ("MONTANDO DISPOSITIVOS...", "CARREGANDO MODULOS...",
                      "VERIFICANDO LISTA DE JOGOS...", "DETECTANDO CONTROLES..."):
            self.assertIn(stage, main)

    def test_aspect_safety_and_legacy_covers(self):
        builder = source("tools/build_cover_cache.py")
        self.assertIn("W,H=128,176", builder)
        self.assertIn("ImageOps.contain", builder)
        self.assertIn('rglob("*.png")', builder)
        ui = source("source/ui.c")
        self.assertIn("static void shelf_dashboard(", ui)
        self.assertIn("#define XB_BIG_S 192.0f", ui)
        self.assertIn("232+slot*96", ui)
        self.assertIn('xbox_card_focused(recent,28,"R","Continuar jogando"', ui)
        self.assertIn("modern_cover_fallback(g,x,y,s,s)", ui)
        self.assertNotIn("x+=shift",ui)
        covers = source("source/covers.c")
        self.assertIn("(hdr[7]!=128&&hdr[7]!=160&&hdr[7]!=176)", covers)
        self.assertIn("w/wanted", covers)
        video = source("source/video_sw.c")
        self.assertIn("tex_h!=128&&tex_h!=160&&tex_h!=176", video)
        self.assertIn("int ty=(int)(fv*(float)tex_h);", video)

    def test_home_shelves_have_independent_selection_and_vertical_navigation(self):
        app = source("include/app.h")
        main = source("source/main.c")
        ui = source("source/ui.c")
        self.assertIn("home_selected[SYSTEM_COUNT]", app)
        self.assertIn("state.home_selected[state.system]=state.selected", main)
        home = main.split("/* Modern home:", 1)[1].split(
            "if(state.page==PAGE_SETTINGS){", 1)[0]
        self.assertIn("if(i->up)change_system(-1)", home)
        self.assertIn("if(i->down){state.home_row=1", home)  # DOWN enters card shelf; L/R switch platform
        self.assertIn("state.selected=(state.selected+count-1)%count", home)
        self.assertIn("state.selected=(state.selected+1)%count", home)
        self.assertIn("if(i->tab_prev)change_system(-1)", home)
        self.assertIn('library_total(l,u->system,"",0)', ui)
        self.assertIn("xbox_game_tile(u,l,selected,XB_BIG_X", ui)
        self.assertIn("cover_draw_fill(g,x,y,s,s)", ui)
        self.assertIn("play_game(idx,PAGE_HOME)", main)
        self.assertIn('xbox_hint_pill("A",mz_str(MZ_STR_START),"Y",mz_str(MZ_STR_FAVORITES))', ui)

    def test_system_scoped_covers_and_both_devices(self):
        covers = source("source/covers.c")
        for system in ('"wii"', '"gc"', '"ps1"', '"snes"', '"nes"',
                       '"gba"', '"gb"', '"media"'):
            self.assertIn(system, covers)
        self.assertIn('"/maizo/covers/"', covers.replace('%s:/maizo/covers/', '"/maizo/covers/"'))
        self.assertIn('!strncmp(g->path,"sd:/",4)', covers)
        for system in ('wii', 'gc', 'ps1', 'snes', 'nes', 'gba', 'gb'):
            library = source("source/library.c")
            self.assertIn("usb:/", library)
            self.assertIn("sd:/", library)
        self.assertIn('out / folder / (key + ".png")',
                      source("tools/cover_sync.py"))

    def test_direct_play_and_offline_error(self):
        main = source("source/main.c")
        self.assertIn("static void play_game(", main)
        self.assertIn("if(i->favorite && state.page==PAGE_LIBRARY)", main)
        self.assertIn("if(idx>=0)play_game(idx,PAGE_LIBRARY)", main)
        self.assertIn("JOGO INDISPONIVEL.", main)
        self.assertIn("int old_usb=storage_usb,old_sd=storage_sd", main)

    def test_cover_fat_io_is_off_the_render_path(self):
        covers = source("source/covers.c")
        main = source("source/main.c")
        self.assertIn("Cache*c=lookup(g,0)", covers)
        self.assertIn("(void)lookup(g,1)", covers)
        self.assertIn("void cover_reset(void)", covers)
        self.assertIn("prefetch_covers();", main)
        self.assertLess(main.index("ui_draw(&state,&library_state,&config,in.hid_present);"),
                        main.index("  else prefetch_covers();"))
        self.assertIn('ui_boot_message("CARREGANDO CAPAS...")', main)

    def test_vi_software_renderer_avoids_repeated_slow_divisions(self):
        video = source("source/video_sw.c")
        self.assertIn("const int solid=a==b", video)
        self.assertIn("unsigned char tex_x[720]",video)
        self.assertIn("int tx=tex_x[px]",video)

    def test_six_themes_and_dynamic_palette_no_fat_in_draw(self):
        self.assertIn("c->theme=val%6", source("source/config.c"))
        self.assertIn("OLED", source("source/settings.c"))
        ui = source("source/ui.c")
        self.assertIn("cover_tint(g)", ui)
        self.assertIn("previous=0xff000000u|channels", ui)
        self.assertNotIn("fopen(", ui)


if __name__ == "__main__":
    unittest.main()
