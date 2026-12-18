#!/usr/bin/env python3
"""Dashboard shelf geometry and category-navigation contracts."""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DashboardShelfTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.ui = (ROOT / "source/ui.c").read_text(encoding="utf-8")
        cls.main = (ROOT / "source/main.c").read_text(encoding="utf-8")

    def test_shelf_cards_stay_inside_the_480_line_dashboard(self):
        row_text = re.search(r"row_y\[3\]=\{([^}]+)\}", self.ui).group(1)
        cover_text = re.search(r"cover_x\[5\]=\{([^}]+)\}", self.ui).group(1)
        rows = [float(value) for value in row_text.split(",")]
        covers = [float(value) for value in cover_text.split(",")]
        self.assertEqual(len(rows), 3)
        self.assertEqual(len(covers), 5)
        self.assertEqual(covers[4], 342)
        self.assertTrue(all(y >= 118 and y + 96 <= 444 for y in rows))
        self.assertTrue(all(x >= 25 and x + 60 <= 615 for x in covers))
        self.assertIn("static const int offsets[3]={-1,0,1}", self.ui)
        self.assertIn("static const int order[5]={-2,2,-1,1,0}", self.ui)

    def test_home_has_a_carousel_per_system_and_remembers_each_selection(self):
        app = (ROOT / "include/app.h").read_text(encoding="utf-8")
        self.assertIn("home_selected[SYSTEM_COUNT]", app)
        self.assertIn("library_total(l,(System)sys", self.ui)
        self.assertIn("cover_draw(g,art_x,card_y+4,art_w,art_h)", self.ui)
        self.assertIn("if(i->up)change_system(-1)", self.main)
        self.assertIn("if(i->down)change_system(1)", self.main)
        self.assertIn("if(count>0&&i->left)", self.main)
        self.assertIn("if(count>0&&i->right)", self.main)
        self.assertIn("play_game(idx,PAGE_HOME)", self.main)
        prefetch = self.main.split("static void prefetch_covers(void)", 1)[1].split(
            "static void clamp_selection", 1)[0]
        self.assertIn("static const int offsets[5]={0,-1,1,-2,2}", prefetch)
        self.assertIn("cover_prefetch(&library_state.games[idx])", prefetch)

    def test_original_layout_restores_the_legacy_platform_and_game_carousel(self):
        self.assertIn('"GRADE","LISTA","MODERNO","ORIGINAL"', self.ui)
        self.assertIn("case 3:carousel(u,l,home);break;", self.ui)
        self.assertIn("home&&layout==2?\"PRATELEIRAS\"", self.ui)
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
        self.assertIn("if(c->layout==2){", self.ui)
        self.assertIn("sinf(angle*", self.ui)
        self.assertIn("ambient_background(u,c,target);", self.ui)
        self.assertIn("ASND_SetVoice(1,VOICE_STEREO_16BIT_BE", self.ui)
        self.assertIn("c->ui_sounds=1;", config)
        self.assertIn('else if(!strcmp(key,"ui_sounds"))c->ui_sounds=!!val;', config)
        self.assertIn("ui_sounds=%u", config)
        self.assertIn("case SYSTEM_COUNT:return 9", settings)
        self.assertIn("SOM DE NAVEGACAO", settings)
        self.assertIn("c->ui_sounds=!c->ui_sounds", settings)
        self.assertIn("-lasnd", makefile)

    def test_modern_home_uses_proportional_font_and_larger_cover_rails(self):
        font = (ROOT / "include/ui_font.h").read_text(encoding="utf-8")
        generator = (ROOT / "tools/generate_ui_font.c").read_text(encoding="utf-8")
        license_text = (ROOT / "assets/fonts/LiberationFonts-COPYRIGHT.txt").read_text(
            encoding="utf-8"
        )
        regular_font = font.split(
            "maizo_font_regular[MAIZO_FONT_GLYPHS][MAIZO_FONT_HEIGHT]={", 1
        )[1].split("};", 1)[0]
        glyph_rows = re.findall(r"\{([^{}]+)\}", regular_font)
        capital_a = [int(value.removesuffix("u"), 0) for value in glyph_rows[ord("A") - 32].split(",")]
        self.assertIn("modern_typography=c->layout==2", self.ui)
        self.assertIn("modern_txt(x,y,s,scale,col,max,0)", self.ui)
        self.assertIn("float x=cover_x[slot],card_y=y+3,w=76,h=88", self.ui)
        self.assertIn("Sua biblioteca", self.ui)
        self.assertIn("MAIZO_FONT_HEIGHT 24", font)
        self.assertIn("maizo_font_bold", font)
        self.assertIn("1u<<(FONT_WIDTH-1-x)", generator)
        self.assertIn("SIL Open Font License", license_text)
        self.assertEqual(len(glyph_rows), 95)
        self.assertTrue(any(capital_a))


if __name__ == "__main__":
    unittest.main()
