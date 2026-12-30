#!/usr/bin/env python3
"""Dashboard shelf geometry and category-navigation contracts."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DashboardHomeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.ui = (ROOT / "source/ui.c").read_text(encoding="utf-8")
        cls.main = (ROOT / "source/main.c").read_text(encoding="utf-8")

    def test_single_game_carousel_and_action_tiles_fit_the_480_line_dashboard(self):
        # Xbox dashboard geometry: one big square tile, four smaller
        # square tiles baseline-aligned, wide cards underneath; all
        # inside the 640x480 canvas with CRT-safe margins.
        self.assertIn("#define XB_BIG_X 28.0f", self.ui)
        self.assertIn("#define XB_BIG_S 192.0f", self.ui)
        self.assertIn("#define XB_SMALL_S 88.0f", self.ui)
        self.assertIn("232+slot*96", self.ui)
        self.assertTrue(232 + 3 * 96 + 88 <= 640)
        self.assertIn('xbox_card_focused(recent,28,"R","Continuar jogando"', self.ui)
        self.assertIn('xbox_card_focused(favorite,177,"F",mz_str(MZ_STR_FAVORITES)', self.ui)
        self.assertIn('xbox_card_focused(g,326,"Y","Meus jogos e apps"', self.ui)
        self.assertIn('xbox_card_focused(NULL,475,"S",mz_str(MZ_STR_SETTINGS_GENERAL)', self.ui)
        self.assertIn("xbox_backdrop(u,l,c,g);", self.ui)
        self.assertIn("cover_draw_fill(g,0,0,640,480)", self.ui)

    def test_active_system_has_a_carousel_and_remembers_each_selection(self):
        app = (ROOT / "include/app.h").read_text(encoding="utf-8")
        self.assertIn("home_selected[SYSTEM_COUNT]", app)
        self.assertIn('library_total(l,u->system,"",0)', self.ui)
        self.assertIn("xbox_game_tile(u,l,selected,XB_BIG_X,XB_BIG_Y,XB_BIG_S,1)", self.ui)
        self.assertIn("cover_draw_fill(g,x,y,s,s)", self.ui)
        self.assertIn("modern_cover_fallback(g,x,y,s,s)", self.ui)
        self.assertIn("if(i->up)change_system(-1)", self.main)
        self.assertIn("if(i->down){state.home_row=1", self.main)  # DOWN = card shelf
        # Modern home: LEFT/RIGHT picks the shelf game, DOWN cards, UP/L/R
        # L/R switches platform; other layouts keep left/right=system.
        self.assertIn("state.selected=(state.selected+count-1)%count", self.main)
        self.assertIn("state.selected=(state.selected+1)%count", self.main)
        self.assertIn("if(i->tab_prev)change_system(-1)", self.main)
        self.assertIn("if(i->tab_next)change_system(1)", self.main)
        self.assertIn("play_game(idx,PAGE_HOME)", self.main)
        prefetch = self.main.split("static void prefetch_covers(void)", 1)[1].split(
            "static void clamp_selection", 1)[0]
        self.assertIn("static const int offsets[5]={0,1,2,3,4}", prefetch)
        self.assertIn("cover_prefetch(&library_state.games[idx])", prefetch)

    def test_original_layout_restores_the_legacy_platform_and_game_carousel(self):
        self.assertIn('"GRADE","LISTA","MODERNO","ORIGINAL"', self.ui)
        self.assertIn("case 3:carousel(u,l,home);break;", self.ui)
        settings = (ROOT / "source/settings.c").read_text()
        config = (ROOT / "source/config.c").read_text()
        self.assertIn('if(row==1)return "LAYOUT";', settings)
        self.assertIn('"GRADE","LISTA","MODERNO","ORIGINAL"', settings)
        self.assertIn("else if(row==1){v=&c->layout;lim=4;}", settings)
        self.assertIn("c->layout=val%4;", config)
        self.assertIn("if(config.layout!=2){", self.main)

    def test_modern_dashboard_motion_and_ui_sounds_are_configurable(self):
        config = (ROOT / "source/config.c").read_text(encoding="utf-8")
        settings = (ROOT / "source/settings.c").read_text(encoding="utf-8")
        makefile = (ROOT / "Makefile").read_text(encoding="utf-8")
        self.assertIn("backdrop_orbs(frame,hue);", self.ui)
        self.assertIn("sinf(angle*", self.ui)
        self.assertIn("ambient_background(u,c,target);", self.ui)
        self.assertIn("ASND_SetVoice(1,VOICE_STEREO_16BIT_BE", self.ui)
        self.assertIn("c->ui_sounds=1;", config)
        self.assertIn('else if(!strcmp(key,"ui_sounds"))c->ui_sounds=!!val;', config)
        self.assertIn("ui_sounds=%u", config)
        self.assertIn("case SYSTEM_COUNT:return 23", settings)
        self.assertIn("MZ_STR_UI_SOUND", settings)
        self.assertIn("c->ui_sound_volume=levels[idx]", settings)
        self.assertIn("-lasnd", makefile)

    def test_modern_home_uses_proportional_font_and_source_launcher_composition(self):
        font = (ROOT / "include/ui_font.h").read_text(encoding="utf-8")
        generator = (ROOT / "tools/generate_ui_font.c").read_text(encoding="utf-8")
        license_text = (ROOT / "assets/fonts/LiberationFonts-COPYRIGHT.txt").read_text(
            encoding="utf-8"
        )
        # Anti-aliased font: 4-bit coverage packed two pixels per byte.
        regular_font = font.split(
            "maizo_font_regular[MAIZO_FONT_GLYPHS]"
            "[MAIZO_FONT_HEIGHT][MAIZO_FONT_ROW_BYTES]={", 1
        )[1].split("};", 1)[0]
        packed = [int(v, 16) for v in re.findall(r"0x([0-9a-f]{2})", regular_font)]
        glyph_count = len(packed) // (24 * 12)
        capital_a = packed[(ord("A") - 32) * 288:(ord("A") - 31) * 288]
        levels = set()
        for byte in packed:
            levels.add(byte >> 4); levels.add(byte & 15)
        self.assertIn("modern_typography=1;", self.ui)
        self.assertIn("modern_txt(x,y,s,scale,col,max,0)", self.ui)
        self.assertIn("Nenhum titulo ainda", self.ui)
        self.assertIn("Meus jogos e apps", self.ui)
        self.assertIn("Continuar jogando", self.ui)
        self.assertIn("disc(43,34,16", self.ui)
        self.assertIn("if(modern_typography){", self.ui)
        self.assertIn("maizo_video_cover_tilt", (ROOT / "source/video_sw.c").read_text())
        self.assertIn("GX_Position2f32(x+tilt,y)", (ROOT / "source/video_gx.c").read_text())
        self.assertIn("modern_typography||u->in_system", self.ui)
        self.assertIn("MAIZO_FONT_HEIGHT 24", font)
        self.assertIn("maizo_font_bold", font)
        self.assertIn("FT_LOAD_TARGET_LIGHT", generator)
        self.assertNotIn("FT_LOAD_TARGET_MONO", generator)
        self.assertIn("SIL Open Font License", license_text)
        self.assertEqual(glyph_count, 173)
        self.assertTrue(any(capital_a))
        # Real AA: many intermediate coverage levels, not 1-bit mono.
        self.assertGreaterEqual(len(levels), 12)
        self.assertIn("MAIZO_FONT_GLYPHS 173", font)


if __name__ == "__main__":
    unittest.main()
