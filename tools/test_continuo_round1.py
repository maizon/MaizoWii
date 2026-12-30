"""Continuous round 1: detail clip, PS1 cue size, single stat, welcome
back/settings, settings split-brain, search view-model/prefetch, CRT text."""
import pathlib, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
def read(p): return (ROOT/p).read_text(errors="ignore")
class ContinuoRound1(unittest.TestCase):
    def test_detail_id_clipped_before_size_field(self):
        ui = read("source/ui.c")
        self.assertIn("clipped_fit(266,212,id,0.92f", ui)
    def test_ps1_cue_size_sums_referenced_bins(self):
        lib = read("source/library.c")
        self.assertIn("cue_total_kb", lib)
        self.assertIn('FILE', lib)
    def test_scan_stats_each_file_once(self):
        lib = read("source/library.c")
        # insert receives the size from the scan stat; no second stat(path)
        self.assertNotIn("stat(path,&st)", lib)
        self.assertIn("insert(l,sys,full,d->d_name", lib)
        self.assertIn("st.st_size", lib)
    def test_welcome_back_goes_to_continue_not_exit(self):
        main = read("source/main.c")
        self.assertIn("state.welcome_row=4", main)
        self.assertNotIn("||i->back||i->settings", main)
    def test_settings_found_on_either_device(self):
        cfg = read("source/config.c")
        self.assertIn("usb:/maizo/settings.ini", cfg)
        self.assertIn("sd:/maizo/settings.ini", cfg)
    def test_filtered_view_cached_and_search_prefetch_global(self):
        lib = read("source/library.c")
        self.assertIn("view_cache", lib)
        main = read("source/main.c")
        self.assertIn("PAGE_SEARCH", main.split("prefetch_covers")[1].split("clamp_selection")[0])
        self.assertIn("scope_system(),state.search,state.favorites,pos", main)
    def test_crt_minimum_text_sizes(self):
        ui = read("source/ui.c")
        welcome = ui.split("static void welcome")[1].split("static void hid_page")[0]
        self.assertNotIn("0.60f", welcome)
        search = ui.split("static void search_ui")[1].split("static void welcome")[0]
        self.assertNotIn("0.58f", search)
if __name__ == "__main__":
    unittest.main()
