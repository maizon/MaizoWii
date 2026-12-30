"""ECC dashboards round: Aurora/Freestyle/PS4/PS5/Series UX replication.

Homebrew basis: layout/behaviour only, no proprietary assets/marks.
"""
import pathlib, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
def read(p): return (ROOT/p).read_text(errors="ignore")

class DashboardsRound(unittest.TestCase):
    def test_study_doc_covers_five_references(self):
        doc = read("docs/ESTUDO_DASHBOARDS.md")
        for s in ["Aurora", "Freestyle", "PS4", "PS5", "Series",
                  "coverflow", "Guide", "Control Center"]:
            self.assertIn(s, doc)
        self.assertIn("sem assets", doc.lower())

    def test_home_cards_are_focusable_shelves(self):
        app = read("include/app.h"); main = read("source/main.c"); ui = read("source/ui.c")
        self.assertIn("home_row", app); self.assertIn("home_card", app)
        self.assertIn("home_row=1", main)          # down enters card shelf
        self.assertIn("Continuar jogando", ui)
        self.assertIn("xbox_card_focused", ui)     # focused card rendering

    def test_guide_overlay_glass_over_page(self):
        ui = read("source/ui.c")
        self.assertIn("guide_overlay", ui)
        self.assertIn("menu_return_page", ui)      # draws page underneath

    def test_aurora_coverflow_seven_covers(self):
        ui = read("source/ui.c")
        self.assertIn("coverflow", ui.lower())
        self.assertIn("-3,-2,-1,0,1,2,3", ui.replace(" ", ""))

    def test_global_search_wildcard(self):
        lib = read("source/library.c"); app = read("include/app.h")
        self.assertIn("sys>=SYSTEM_COUNT", lib.split("view_build")[1][:900])  # wildcard lives in the cached view-model now
        self.assertIn("search_global", app)
        self.assertIn("TODOS OS SISTEMAS", read("source/ui.c"))

    def test_title_scrim_and_tokens(self):
        ui = read("source/ui.c")
        self.assertIn("title_scrim", ui)
        self.assertIn("TOKENS", ui)

    def test_review_fixes(self):
        main = read("source/main.c"); ui = read("source/ui.c")
        # favorites card count is global -> opens global favorites
        self.assertIn("state.search_global=1;state.search[0]=0", main)
        # typing a search letter resets selection
        self.assertIn("state.selected=state.scroll=0;}}", main)
        # stale backdrop pointer guarded by library bounds
        self.assertIn("previous<l->games+l->count", ui)

if __name__ == "__main__":
    unittest.main()
