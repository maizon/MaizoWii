#!/usr/bin/env python3
"""Vendored-source contracts: modules live in the repo, nothing downloads."""
import json
from pathlib import Path
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

EXPECTED = {"usbloader_gx", "WiiSXRX", "WiiSX", "snes9xgx", "fceugx",
            "vbagx", "yawm", "libsmb2", "libwupc", "libwiidrc"}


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
