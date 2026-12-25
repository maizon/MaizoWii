#!/usr/bin/env python3
"""Static constraints for the Maizo carousel and single top-strip brand.
Hardware/appearance must still be checked on a physical Wii/CRT.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ui = (ROOT / "source/ui.c").read_text()
main = (ROOT / "source/main.c").read_text()

assert "footer(u,c);" in ui
assert "if(i->favorite && state.page==PAGE_LIBRARY)" in main
assert "static void brand_overlay(void){" in ui
brand = ui.split("static void brand_overlay(void){", 1)[1].split("\n}", 1)[0]
assert 'label(25,23,"MAIZO",logo_scale' in brand
assert "modern_typography?1.35f:2.0f" in brand
assert 'label(25,23+dy,"MAIZO"' not in ui
topbar = ui.split("static void topbar(", 1)[1].split("static void brand_overlay", 1)[0]
assert 'label(25,23,"MAIZO"' not in topbar

render = ui.split("void ui_draw(", 1)[1].split("void ui_shutdown", 1)[0]
# Exactly one MAIZO mark per screen: topbar/xbox_topbar own it and
# ui_draw never paints the old duplicate brand overlay on top.
assert "brand_overlay();" not in render
assert "xbox_topbar(u,l,c);" in render
# Focus polish is deliberately restricted to the focused dashboard tile and
# remains renderer-neutral (alpha rectangles only; no new assets or I/O).
assert "static void dashboard_focus_polish(" in ui
focus = ui.split("static void dashboard_focus_polish(", 1)[1].split("\n}", 1)[0]
assert "maizo_video_rect_alpha" in focus
assert "frame%240u" in focus
tile = ui.split("static void xbox_game_tile(", 1)[1].split("/* Square platform tile", 1)[0]
assert "if(focused){" in tile
assert "dashboard_focus_polish(x,y,s,(unsigned)u->frame);" in tile
assert "dashboard_focus_polish" not in ui.split("static void xbox_platform_tile(", 1)[1]
assert render.rfind("topbar(u,l,hid);") > render.rfind("footer(u,c);")
assert render.rfind("topbar(u,l,hid);") < render.rfind("maizo_video_present();")

boot = ui.split("void ui_boot_message(", 1)[1].split("int ui_init(", 1)[0]
assert "brand_overlay();" in boot
assert "maizo_video_present();" in boot
print("PASS premium carousel and single top-strip MAIZO branding")

print("PASS premium dashboard focus treatment is bounded to selected game tile")
