"""ECC round: UI-16 first-run guide, UI-07 honest detail, UI-06 cache migration."""
import pathlib, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
def read(p): return (ROOT/p).read_text(errors="ignore")
class EccRoundUi(unittest.TestCase):
    def test_first_run_welcome_only_without_settings(self):
        main = read("source/main.c")
        self.assertIn("config_has_settings()", main)
        self.assertIn("PAGE_WELCOME", main)
        self.assertIn("welcome_row", read("include/app.h"))
    def test_welcome_rows_theme_layout_renderer_folders(self):
        ui = read("source/ui.c")
        for s in ["TEMA", "LAYOUT", "RENDERIZADOR", "wbfs", "games", "roms"]:
            self.assertIn(s, ui)
    def test_detail_shows_size_module_state_and_product(self):
        self.assertIn("size_kb", read("include/app.h"))
        self.assertIn("size_kb", read("source/library.c"))
        ui = read("source/ui.c")
        for s in ["TAMANHO", "MODULO", "PRESENTE", "AUSENTE", "product_code"]:
            self.assertIn(s, ui)
    def test_stale_icon_cache_migration(self):
        self.assertIn("cover_cache_migrate", read("include/app.h"))
        covers = read("source/covers.c")
        self.assertIn("cover_cache_migrate", covers)
        self.assertIn("IGC.gxt", covers)
        self.assertIn("TGC.gxt", covers)
        self.assertIn("cover_cache_migrate()", read("source/main.c"))
    def test_home_favorite_opens_favorites_shelf(self):
        main = read("source/main.c")
        self.assertIn("state.favorites=1", main)
if __name__ == "__main__":
    unittest.main()
