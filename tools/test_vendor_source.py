#!/usr/bin/env python3
"""Vendored-source contracts: modules live in the repo, nothing downloads."""
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

EXPECTED = {"usbloader_gx", "WiiSXRX", "WiiSX", "snes9xgx", "fceugx",
            "vbagx", "WiiMC", "yawm", "libsmb2", "libwupc", "libwiidrc",
            "MaizoGameCube"}


class VendorSource(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.manifest = json.loads(
            (ROOT / "vendor/MANIFEST.json").read_text(encoding="utf-8"))

    def test_all_modules_vendored_with_pin_and_license(self):
        modules = self.manifest["modules"]
        self.assertTrue(EXPECTED <= set(modules),
                        EXPECTED - set(modules))
        for name in EXPECTED:
            entry = modules[name]
            self.assertEqual(len(entry["ref"]), 40, name)
            self.assertTrue(entry["license"], name)
            self.assertTrue((ROOT / "vendor" / entry["path"]).is_dir(),
                            name)
            self.assertTrue(
                (ROOT / "vendor" / entry["path"]
                 / "VENDOR_PROVENANCE.md").is_file(), name)

    def test_no_ready_made_dol_in_vendor(self):
        dols = [str(p) for p in (ROOT / "vendor").rglob("*.dol")]
        self.assertEqual(dols, [])

    def test_package_all_downloads_nothing(self):
        package = (ROOT / "tools/package_all.py").read_text()
        for token in ("urllib", "urlopen", "releases/download",
                      "raw.githubusercontent"):
            self.assertNotIn(token, package)

    def test_materialize_roundtrip_small_module(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools"))
        import vendor_materialize
        with tempfile.TemporaryDirectory() as tmp:
            out = vendor_materialize.materialize(
                "libwiidrc", Path(tmp) / "libwiidrc", self.manifest)
            self.assertTrue((out / "LICENSE").is_file())
            self.assertTrue(
                (out / "include/wiidrc/wiidrc.h").is_file()
                or any(out.rglob("wiidrc.h")))

    def test_wiimc_prune_contract(self):
        entry = self.manifest["modules"]["WiiMC"]
        self.assertEqual(entry["upstream"], "SuperrSonic/WiiMC-SSLC")
        self.assertIn("prune", entry)
        # Pruned: far below the 7,590-file upstream tree, GUI present,
        # no ready DOL/WAD/sample media smuggled in.
        self.assertLess(entry["files"], 1000)
        vendor = ROOT / "vendor/WiiMC"
        self.assertTrue((vendor / "source/input.cpp").is_file())
        self.assertTrue((vendor / "deps/libogc/include/ogcsys.h").is_file())
        self.assertEqual(list(vendor.rglob("*.wad")), [])
        # The five original codec archives ride xz+b64 with SHA-256.
        for rel in ("source/mplayer/libmplayerwii.a",
                    "source/mplayer/ffmpeg/libavcodec/libavcodec.a",
                    "source/mplayer/ffmpeg/libavformat/libavformat.a",
                    "source/mplayer/ffmpeg/libswscale/libswscale.a",
                    "source/mplayer/ffmpeg/libavutil/libavutil.a"):
            info = entry["binary_files"][rel]
            self.assertEqual(info["encoding"], "xz+b64", rel)
            self.assertTrue(
                (vendor / (rel + ".xz.b64")).is_file()
                or list((vendor / rel).parent.glob(
                    Path(rel).name + ".xz.b64.part*")), rel)

    def test_wiimc_materialize_engine_byte_for_byte(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools"))
        import vendor_materialize
        import verify_wiimc_engine
        with tempfile.TemporaryDirectory() as tmp:
            out = vendor_materialize.materialize(
                "WiiMC", Path(tmp) / "WiiMC", self.manifest)
            verify_wiimc_engine.check_engine(out)
            self.assertTrue(
                (out / "source/utils/ehcmodule.elf.o_BAK").is_file())
            self.assertEqual(list(out.rglob("*.dol")), [])

    def test_maizogamecube_vendored_overlay_and_kernel(self):
        entry = self.manifest["modules"]["MaizoGameCube"]
        self.assertEqual(entry["upstream"], "maizon/MaizoNintendont")
        self.assertEqual(entry["kernel_upstream"], "FIX94/Nintendont")
        self.assertEqual(
            entry["kernel_ref"],
            "c683db301c941a64e6fe5cef6ac079bd1a726074")
        vendor = ROOT / "vendor/MaizoGameCube"
        # Overlay (Maicon) + pinned kernel/loader, no ready DOL.
        self.assertTrue(
            (vendor / "overlay/src/maizo_v11_launch.c").is_file())
        self.assertTrue(
            (vendor / "overlay/tools/integrate_v11_final.py").is_file())
        self.assertTrue(
            (vendor / "upstream/loader/source/menu.c").is_file())
        self.assertTrue((vendor / "upstream/kernel/Makefile").is_file())
        self.assertEqual(list(vendor.rglob("*.dol")), [])
        # Pre-rendered icons replace the cairosvg step offline.
        icons = list((vendor / "overlay/assets/generated").glob("*.png*"))
        self.assertEqual(len(icons), 29)
        # Build recipe lives in build_all.py, package defaults to the
        # source-built DOL (no external --maizogamecube-dol required).
        build = (ROOT / "tools/build_all.py").read_text()
        self.assertIn("build_maizogamecube", build)
        self.assertIn('"MaizoGameCube"', build)
        package = (ROOT / "tools/package_all.py").read_text()
        self.assertIn("apps/MaizoGameCube/boot.dol", package)

    def test_maizogamecube_materialize_roundtrip(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools"))
        import vendor_materialize
        with tempfile.TemporaryDirectory() as tmp:
            out = vendor_materialize.materialize(
                "MaizoGameCube", Path(tmp) / "MaizoGameCube",
                self.manifest)
            self.assertTrue(
                (out / "upstream/loader/data/background.png").is_file())
            self.assertTrue(
                (out / "overlay/assets/generated/house.png").is_file())
            self.assertEqual(list(out.rglob("*.dol")), [])

    def test_controllers_and_wii_curl_vendored(self):
        controllers = list(
            (ROOT / "vendor/nintendont-controllers").glob("*.ini"))
        self.assertGreaterEqual(len(controllers), 30)
        packages = json.loads(
            (ROOT / "vendor/wii-curl/PACKAGES.json").read_text())
        self.assertEqual(len(packages), 3)
        for archive in packages:
            self.assertTrue(
                (ROOT / "vendor/wii-curl" / (archive + ".b64")).is_file())


if __name__ == "__main__":
    unittest.main()
