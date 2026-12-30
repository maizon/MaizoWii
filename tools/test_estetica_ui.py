#!/usr/bin/env python3
"""Estética 99%: tipografia AA, movimento, ícones e hints por controle.

Estes testes provam estrutura e contratos no host; aparência final
continua precisando do Wii físico (GX e VI, CRT e 480p).
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf-8")


def face_bytes(font, face):
    body = font.split(
        f"maizo_font_{face}[MAIZO_FONT_GLYPHS]"
        "[MAIZO_FONT_HEIGHT][MAIZO_FONT_ROW_BYTES]={", 1
    )[1].split("};", 1)[0]
    return [int(v, 16) for v in re.findall(r"0x([0-9a-f]{2})", body)]


class AntiAliasedTypography(unittest.TestCase):
    def test_coverage_is_real_antialiasing_not_mono(self):
        font = read("include/ui_font.h")
        for face in ("regular", "bold"):
            packed = face_bytes(font, face)
            self.assertEqual(len(packed), 173 * 24 * 12)
            levels = set()
            for byte in packed:
                levels.add(byte >> 4)
                levels.add(byte & 15)
            # Full 4-bit ramp: smooth diagonals, not thresholded mono.
            self.assertEqual(levels, set(range(16)))

    def test_accented_glyphs_exist_and_are_drawn(self):
        font = read("include/ui_font.h")
        packed = face_bytes(font, "regular")
        # Index layout: ASCII, 6 Latin-1 punctuation, U+00C0..U+00FF, ...
        for ch in "ãçéíõúÁÇÉ":
            index = 95 + 6 + (ord(ch) - 0xC0)
            glyph = packed[index * 288:(index + 1) * 288]
            self.assertTrue(any(glyph), ch)
        self.assertIn("0x00e3", font)   # ã in the codepoint table
        self.assertIn("0x2026", font)   # ellipsis

    def test_generator_uses_light_hinting_and_coverage(self):
        generator = read("tools/generate_ui_font.c")
        self.assertIn("FT_LOAD_TARGET_LIGHT", generator)
        self.assertNotIn("FT_LOAD_TARGET_MONO", generator)
        self.assertIn("coverage_level", generator)

    def test_renderer_blends_coverage_on_both_backends(self):
        ui = read("source/ui.c")
        self.assertIn("coverage_alpha[level]*text_alpha/255u", ui)
        self.assertIn("maizo_video_rect_alpha(rx,ry,rw,scale,col,alpha)", ui)
        self.assertIn("utf8_decode", ui)
        self.assertIn("clipped_fit", ui)
        # VI rect_alpha is a real YUYV blend; GX is vertex alpha.
        self.assertIn("uint32_t overlay=yuyv_pair(", read("source/video_sw.c"))
        self.assertIn("GX_Color4u8(c.r,c.g,c.b,c.a)", read("source/video_gx.c"))


class MotionLanguage(unittest.TestCase):
    def test_one_easing_curve_drives_focus_page_and_fanart(self):
        ui = read("source/ui.c")
        self.assertIn("ease_out_cubic", ui)
        self.assertIn("motion_update(u);", ui)
        self.assertIn("focus_anim", ui)
        self.assertIn("page_anim", ui)
        # Focus grow + crisp light border (Xbox signature).
        self.assertIn("float inset=(1.0f-focus_anim)*6.0f;", ui)
        self.assertIn("0xfff4fbffu,border", ui)
        # Row/fileira slide and smooth list scrolling.
        self.assertIn("(1.0f-focus_anim)*26.0f*(float)focus_dir", ui)
        self.assertIn("scroll_slide(u,start)", ui)
        self.assertIn("scroll_slide(u,top)", ui)

    def test_fanart_crossfades_on_gx_and_veils_on_vi(self):
        ui = read("source/ui.c")
        self.assertIn("cover_draw_fill(previous,0,0,640,480)", ui)
        self.assertIn("cover_draw_fill_alpha(g,0,0,640,480", ui)
        self.assertIn("if(!c->video_backend&&t<1.0f)", ui)
        gx = read("source/video_gx.c")
        self.assertIn("maizo_video_gx_cover_uv_alpha", gx)
        sw = read("source/video_sw.c")
        self.assertIn("maizo_video_cover_uv_alpha", sw)
        # Detail page shares the fanart language.
        detail = ui.split("static void detail(", 1)[1].split("\n}\n", 1)[0]
        self.assertIn("xbox_backdrop(u,l,c,g);", detail)


class HintsPerController(unittest.TestCase):
    def test_hint_table_matches_input_map(self):
        ui = read("source/ui.c")
        input_map = read("include/input_map.h")
        # Wiimote: X->1 (search), Y->2 (detail); keyboard: F2/F1/F/Q/E.
        self.assertIn('{"1","X","X","X","F2"}', ui)
        self.assertIn('{"2","Y","Y","Y","-"}', ui)
        self.assertIn('{"-","+","START","START","F1"}', ui)
        self.assertIn('{"-/+","L/R","L/R","L/R","Q/E"}', ui)
        self.assertIn('{"A","A","A","A","ENTER"}', ui)
        self.assertIn("hint_device=d.last_device;", ui)
        # The physical keys named above really map to those actions.
        self.assertIn("MZ_WPAD_1)m|=MZ_ACT_SEARCH", input_map)
        self.assertIn("MZ_WPAD_2)m|=MZ_ACT_DETAIL", input_map)
        self.assertIn("case 0x3b: return MZ_ACT_SEARCH", input_map)   # F2
        self.assertIn("case 0x3a: return MZ_ACT_SETTINGS", input_map)  # F1
        self.assertIn("case 0x09: return MZ_ACT_REFRESH", input_map)   # F


class FinalIconsAndStates(unittest.TestCase):
    def test_no_text_placeholder_icons(self):
        prep = read("tools/prepare_system_icons.py")
        self.assertNotIn("ImageFont", prep)
        self.assertNotIn("draw.text", prep)
        self.assertNotIn("textbbox", prep)
        self.assertIn('LOCAL_ICONS = ("IWII", "IGC2", "IMEDIA", "IHB")', prep)
        # Media no longer depends on a downloaded image.
        self.assertNotIn('"IMEDIA": "VIDEOS"', prep)

    def test_local_icons_render_at_tile_and_topbar_sizes(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools"))
        try:
            import prepare_system_icons as icons
        except ImportError:
            # Pillow is installed only in the packaging job; the
            # frontend validate step runs in the bare devkitPPC image.
            self.skipTest("Pillow absent in this CI image")
        for code in icons.LOCAL_ICONS:
            for transparent in (False, True):
                data = icons.render_icon(code, transparent)
                self.assertEqual(data[:4], b"MZG1")
                self.assertEqual(len(data), 8 + 128 * 176 * 4)
        for code in ("IWII", "IMEDIA", "IHB"):
            alpha = icons.local_icon(code, silhouette=True).getchannel("A")
            coverage = sum(1 for v in alpha.getdata() if v > 10) / (200 * 200)
            # A real silhouette: drawn, but not a filled box.
            self.assertGreater(coverage, 0.15, code)
            self.assertLess(coverage, 0.65, code)

    def test_empty_search_and_modern_boot(self):
        ui = read("source/ui.c")
        self.assertIn("Nenhum jogo com esse nome em TODOS OS SISTEMAS.", ui)
        boot = ui.split("void ui_boot_message(", 1)[1].split("int ui_init(", 1)[0]
        self.assertIn("modern_typography=1;", boot)


if __name__ == "__main__":
    unittest.main()
