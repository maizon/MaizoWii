"""MaizoGameCube e o motor GameCube padrao permanente (2026-12-25).

O projeto do Maicon vive em maizon/MaizoNintendont (fork do kernel
FIX94/Nintendont com UI propria) e, desde 2026-12-25, a fonte mora
vendorizada em vendor/MaizoGameCube (overlay + kernel pinado),
compilada offline pelo build_all.py. O protocolo nincfg.bin/autoboot
e o mesmo. Nintendont stock so resta como fallback legado.
"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

class MaizoGameCubeDefaultTest(unittest.TestCase):
    def test_gc_paths_prefer_maizogamecube_stock_last(self):
        launch = (ROOT / "source/launch.c").read_text()
        order = [launch.index(p) for p in (
            "apps/MaizoGameCube/boot.dol",
            "maizo/modules/maizogamecube/boot.dol",
            "apps/MaizoNintendont/boot.dol",
            "apps/Nintendont/boot.dol",
        )]
        self.assertEqual(order, sorted(order))
        self.assertIn('case SYSTEM_GC:return "MAIZOGAMECUBE";', launch)
        self.assertNotIn('return "NINTENDONT"', launch)

    def test_nincfg_written_to_maizogamecube_dirs(self):
        launch = (ROOT / "source/launch.c").read_text()
        self.assertIn("apps/MaizoGameCube/nincfg.bin", launch)
        self.assertIn("int module_sync_maizogamecube", launch)
        main = (ROOT / "source/main.c").read_text()
        self.assertNotIn("module_sync_nintendont", main)
        self.assertIn("MAIZOGAMECUBE NAO GRAVOU", main)

    def test_maizogamecube_build_cleans_before_parallel_compile(self):
        build = (ROOT / "tools/build_all.py").read_text()
        clean = build.index('run(["make", "clean"], cwd=source, env=env)')
        compile_all = build.index('run(["make", "-j2", "all"], cwd=source, env=env)')
        self.assertLess(clean, compile_all)
        self.assertNotIn('run(["make", "forced", "-j2"], cwd=source, env=env)', build)

    def test_packaging_requires_maizogamecube_dol_no_stock_loader(self):
        pkg = (ROOT / "tools/package_all.py").read_text()
        self.assertIn("--maizogamecube-dol", pkg)
        self.assertIn("apps/MaizoGameCube/boot.dol", pkg)
        self.assertIn("maizo/modules/maizogamecube/boot.dol", pkg)
        self.assertNotIn('"loader/loader.dol"', pkg)
        self.assertNotIn("apps/Nintendont/boot.dol", pkg)
        verify = (ROOT / "tools/verify_bundle.py").read_text()
        self.assertIn('"MaizoGameCube"', verify)
        self.assertNotIn('"Nintendont"', verify)

if __name__ == "__main__":
    unittest.main()
