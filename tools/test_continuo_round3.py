"""Continuous round 3: video recovery flag, own-app identification,
config recovery notice."""
import pathlib, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
def read(p): return (ROOT/p).read_text(errors="ignore")
class ContinuoRound3(unittest.TestCase):
    def test_video_recovery_flag(self):
        self.assertIn("config_recovery_requested", read("include/app.h"))
        cfg = read("source/config.c")
        self.assertIn("recovery.txt", cfg)
        main = read("source/main.c")
        self.assertIn("Modo de recuperação", main)
        self.assertIn("config.video_backend=0", main)
    def test_own_apps_identified(self):
        lib = read("source/library.c")
        self.assertIn("[MAIZO]", lib)
    def test_config_recovery_notice(self):
        self.assertIn("config_recovered_from_backup", read("include/app.h"))
        self.assertIn("Configuração recuperada do backup", read("source/main.c"))
if __name__ == "__main__":
    unittest.main()
