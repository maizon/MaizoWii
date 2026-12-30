"""Continuous round 2: region sort, HB author/version, PS1 BIOS,
cover privacy notice, video-scope honesty."""
import pathlib, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
def read(p): return (ROOT/p).read_text(errors="ignore")
class ContinuoRound2(unittest.TestCase):
    def test_region_sort_mode(self):
        self.assertIn("MZ_STR_REGION_NAME", read("source/settings.c"))
        self.assertIn("library_sort_mode==4", read("source/library.c"))
        self.assertIn("c->sort_mode=val%5", read("source/config.c"))
    def test_hb_author_version_from_meta(self):
        # ES-14: meta parsing moved to the bounded safe_parse module.
        lib = read("source/library.c")
        self.assertIn("maizo_parse_meta_xml", lib)
        parser = read("source/safe_parse.c")
        self.assertIn('"author"', parser)
        self.assertIn('"version"', parser)
    def test_ps1_bios_detected_and_declared(self):
        self.assertIn("ps1_bios_present", read("include/app.h"))
        self.assertIn("scph", read("source/launch.c").lower())
        ui = read("source/ui.c")
        self.assertIn("BIOS PS1", ui)
        self.assertIn("NÃO DISTRIBUÍMOS BIOS", ui)
    def test_cover_privacy_notice(self):
        ui = read("source/ui.c")
        self.assertIn("mz_net_privacy_text()", ui)  # RD-12 texto no nucleo
        core = read("source/net_trust.c")
        self.assertIn("PRIVACIDADE", core)
        self.assertIn("OFFLINE", core)
    def test_video_scope_honesty(self):
        ui = read("source/ui.c")
        self.assertIn("FRONTEND", ui.split("static void detail")[1][:9000])
if __name__ == "__main__":
    unittest.main()
