#!/usr/bin/env python3
"""WiiMC v6.3 source regression: retain stock media and GUI code."""
import ast
import unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
class WiiMCMinimalAdapter(unittest.TestCase):
 def test_wiimc_isolated_patch(self):
  s=(ROOT/"tools/patch_upstreams.py").read_text()
  ast.parse(s)
  a=s.index("def patch_wiimc(")
  b=s.index("def patch_wiisx422(",a)
  section=s[a:b]
  self.assertIn("maizo_hid_tick_attached",section)
  self.assertIn("maizo_hid_down",s[:a])
  self.assertIn("maizo_hid_held",s[:a])
  self.assertIn("patch_file(root,\"source/video.cpp\",wiimc_color)",section)
  self.assertNotIn("patch_file(root, \"source/menu.cpp\"",section)
  self.assertNotIn("player_deadlock_guards",section)
  self.assertIn("WiiMC autoplay video unblank",section)
  self.assertIn("maizo_hid_configure_from_launch();",section)
  hid=(ROOT/"integrations/maizo_hid.inc").read_text()
  launch=(ROOT/"source/launch.c").read_text()
  self.assertIn("media_hid=%u",launch)
  self.assertIn("system_ok&&file_ok&&mode_found&&!duplicate",hid)
  self.assertIn("mh_launch_file_matches",hid)
  self.assertIn("maizo_hid_register_exit_detach();",section)
  self.assertIn("if(c->media_autoboot)return modules_present[sys]",launch)
  self.assertNotIn("AutobootExit = false",section)
  self.assertNotIn("controlledbygui=1",section)
  self.assertIn("source/input.cpp",section)
  self.assertIn("WiiMC no-Wiimote NULL guard",section)
  self.assertIn("WiiMC missing argv media falls back to stock browser",section)
  self.assertIn("WiiMC filesystem browser overlapping sprintf guard",section)
  self.assertIn('source/filebrowser.cpp',section)
  self.assertIn("snprintf(loadedFile, sizeof(loadedFile)",section)
  self.assertIn("WiiMC ORIGINAL 3.0 media engine retained",section)
  self.assertIn("WiiMC argv-autoplay HID pre-attach",section)
  self.assertIn("WiiMC TV mode after mounted FAT",section)
  self.assertIn("WiiMC IFO filename slash NULL guard",section)
  self.assertIn("WiiMC browser invalid mount must abort",section)
  self.assertIn("maizo_hid_tick_attached();",section)
  self.assertIn("maizo_hid_tick();",section)
if __name__=="__main__":unittest.main()
