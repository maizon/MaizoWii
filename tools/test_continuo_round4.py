import pathlib, unittest
R=pathlib.Path(__file__).resolve().parents[1]
def read(p): return (R/p).read_text(errors='ignore')
class Round4(unittest.TestCase):
 def test_reduce_motion_setting_persisted(self):
  self.assertIn('reduce_motion',read('include/app.h'))
  self.assertIn('reduce_motion=%u',read('source/config.c'))
  self.assertIn('"reduce_motion"',read('source/config.c'))
  self.assertIn('ACESSIBILIDADE MOVIMENTO',read('source/settings.c'))
  self.assertIn('case SYSTEM_COUNT:return 22',read('source/settings.c'))
 def test_reduce_motion_ui(self):
  ui=read('source/ui.c')
  self.assertIn('reduce_motion',ui)
  self.assertIn('motion_reduced',ui)
if __name__=='__main__': unittest.main()
class Round5(unittest.TestCase):
 def test_calibration_test_pattern(self):
  ui=read('source/ui.c'); self.assertIn('calibration_pattern',ui); self.assertIn('MIRA',ui)
 def test_diag_log(self):
  self.assertIn('maizo_log',read('include/app.h')); self.assertIn('diagnostico.log',read('source/config.c'))
class Round6(unittest.TestCase):
 def test_corrupt_cover_quarantine(self):
  c=read('source/covers.c');self.assertIn('cover_quarantine',c);self.assertIn('.bad',c)
 def test_contrast_tool(self):
  self.assertTrue((R/'tools/contrast_check.py').exists())
class Round7(unittest.TestCase):
 def test_large_text_mode(self):
  self.assertIn('TEXTO GRANDE',read('source/settings.c'));self.assertIn('text_scale',read('source/ui.c'))
