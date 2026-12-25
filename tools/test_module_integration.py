#!/usr/bin/env python3
"""Module-integration honesty gates: adapted vs fallback must never lie.

Covers overlay_adapted (identical/cross-copied "adapted" DOLs, HID
summary sync), verify_bundle (LD-06 --require-adapted gate, Brainslug
claim vs packed files, WiiMC recovery copy, MaizoGameCube copies,
untracked installer) and launch.c resolution/record contracts.
No network, no Wii: synthetic valid DOLs only.
"""
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from overlay_adapted import overlay
from test_bundle import fake_dol

ROOT = Path(__file__).resolve().parents[1]
TOOLS = Path(__file__).resolve().parent
MODULES = ("maizo", "usbloader_gx", "MaizoGameCube", "WiiSXRX", "WiiSX",
           "snes9xgx", "fceugx", "vbagx", "WiiMC")


class ModuleIntegrationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.dist = self.root / "dist"
        self.patched = self.root / "patched"
        for name in MODULES:
            dest = self.dist / "apps" / name
            dest.mkdir(parents=True)
            (dest / "boot.dol").write_bytes(fake_dol() + name.encode())
        mgc = self.dist / "maizo/modules/maizogamecube/boot.dol"
        mgc.parent.mkdir(parents=True)
        mgc.write_bytes(fake_dol() + b"MaizoGameCube")
        for rel in ("apps/maizo/meta.xml", "controllers/0079_0006.ini",
                    "maizo/controllers/0079_0006.ini"):
            target = self.dist / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text("test", encoding="utf-8")
        manifest = {"upstream": {n: {"tag": "test"} for n in MODULES},
                    "hid": {"other_modules": "official upstream binaries staged",
                            "brainslug_generic_hid_in_games": "not included"}}
        manifest["upstream"]["MaizoGameCube"] = {
            "tag": "test", "default_gc_engine": True,
            "dol_sha256": hashlib.sha256(
                fake_dol() + b"MaizoGameCube").hexdigest(),
        }
        target = self.dist / "maizo/MODULE_MANIFEST.json"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(json.dumps(manifest), encoding="utf-8")

    def manifest(self):
        return json.loads(
            (self.dist / "maizo/MODULE_MANIFEST.json").read_text())

    def write_manifest(self, manifest):
        (self.dist / "maizo/MODULE_MANIFEST.json").write_text(
            json.dumps(manifest), encoding="utf-8")

    def verify(self, *extra):
        return subprocess.run(
            [sys.executable, str(TOOLS / "verify_bundle.py"),
             str(self.dist), *extra],
            capture_output=True, text=True, check=False)

    def stage_adapter(self, name, data):
        dest = self.patched / "apps" / name
        dest.mkdir(parents=True, exist_ok=True)
        (dest / "boot.dol").write_bytes(data)

    # --- overlay: fallback in disguise ---------------------------------
    def test_adapted_identical_to_official_is_rejected(self):
        official = (self.dist / "apps/snes9xgx/boot.dol").read_bytes()
        self.stage_adapter("snes9xgx", official)
        with self.assertRaisesRegex(ValueError, "identical to official"):
            overlay(self.patched, self.dist)
        # Nothing was replaced or relabeled.
        self.assertEqual(
            (self.dist / "apps/snes9xgx/boot.dol").read_bytes(), official)

    def test_adapted_cross_copy_between_modules_is_rejected(self):
        shared = fake_dol() + b"one-binary-two-modules"
        self.stage_adapter("fceugx", shared)
        self.stage_adapter("vbagx", shared)
        with self.assertRaisesRegex(ValueError, "share one binary"):
            overlay(self.patched, self.dist)

    def test_adapted_copy_of_frontend_is_rejected(self):
        self.stage_adapter("WiiSXRX", fake_dol() + b"maizo")
        with self.assertRaisesRegex(ValueError, "copy of the maizo DOL"):
            overlay(self.patched, self.dist)

    def test_yawm_identical_to_official_is_rejected(self):
        installer = self.dist / "apps/maizo-installer"
        installer.mkdir(parents=True)
        (installer / "boot.dol").write_bytes(fake_dol() + b"yawm")
        manifest = self.manifest()
        manifest["installer"] = {
            "source": "modmii/YAWM-ModMii-Edition", "auto_installs": False,
            "channel_wad_included": False,
            "dol_sha256": hashlib.sha256(fake_dol() + b"yawm").hexdigest(),
        }
        self.write_manifest(manifest)
        self.stage_adapter("maizo-installer", fake_dol() + b"yawm")
        with self.assertRaisesRegex(ValueError, "YAWM identical"):
            overlay(self.patched, self.dist)

    def test_hid_summary_follows_adapted_fallback_inventory(self):
        self.stage_adapter("snes9xgx", fake_dol() + b"adapted-snes")
        overlay(self.patched, self.dist)
        manifest = self.manifest()
        self.assertEqual(manifest["adapted_modules"], ["snes9xgx"])
        self.assertEqual(manifest["hid"]["adapted_modules"], ["snes9xgx"])
        self.assertEqual(manifest["hid"]["fallback_modules"],
                         manifest["fallback_modules"])
        self.assertIn("snes9xgx", manifest["hid"]["other_modules"])
        self.assertIn("official upstream fallback",
                      manifest["hid"]["other_modules"])
        self.assertEqual(self.verify().returncode, 0, self.verify().stderr)

    # --- verify: LD-06 gate and claim consistency ----------------------
    def test_require_adapted_gate_blocks_declared_fallback(self):
        overlay(self.patched, self.dist)  # everything fallback, declared
        self.assertEqual(self.verify().returncode, 0, self.verify().stderr)
        gated = self.verify("--require-adapted")
        self.assertNotEqual(gated.returncode, 0)
        self.assertIn("release gate: fallback modules", gated.stderr)

    def test_adapted_wiimc_without_recovery_copy_passes_vendor(self):
        # Vendor model: no official WiiMC DOL is downloaded, so no
        # recovery copy is required; a declared-but-missing one fails.
        self.stage_adapter("WiiMC", fake_dol() + b"adapted-wiimc")
        overlay(self.patched, self.dist)
        self.assertEqual(self.verify().returncode, 0, self.verify().stderr)
        manifest = self.manifest()
        del manifest["wiimc_official_sha256"]
        self.write_manifest(manifest)
        self.assertEqual(self.verify().returncode, 0, self.verify().stderr)
        manifest["wiimc_official_sha256"] = "0" * 64
        self.write_manifest(manifest)
        result = self.verify()
        self.assertNotEqual(result.returncode, 0)

    def test_maizogamecube_module_copy_must_match(self):
        overlay(self.patched, self.dist)
        copy = self.dist / "maizo/modules/maizogamecube/boot.dol"
        copy.write_bytes(fake_dol() + b"divergent")
        result = self.verify()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("MaizoGameCube copies diverge", result.stderr)

    def test_untracked_installer_dol_fails(self):
        overlay(self.patched, self.dist)
        installer = self.dist / "apps/maizo-installer"
        installer.mkdir(parents=True)
        (installer / "boot.dol").write_bytes(fake_dol() + b"yawm")
        result = self.verify()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("untracked YAWM installer", result.stderr)

    def test_brainslug_claim_without_packed_files_fails(self):
        overlay(self.patched, self.dist)
        manifest = self.manifest()
        manifest["hid"]["brainslug_generic_hid_in_games"] = \
            "included (NOT TESTED on real Wii)"
        self.write_manifest(manifest)
        result = self.verify()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("brainslug claimed but manifest missing", result.stderr)

    def test_brainslug_packed_files_are_hash_checked(self):
        import brainslug_pack
        mod = self.root / "maizo-hid.mod"
        mod.write_bytes(b"fake-mod-bytes")
        brainslug_pack.pack(self.dist, mod, None, [])
        overlay(self.patched, self.dist)
        manifest = self.manifest()
        manifest["hid"]["brainslug_generic_hid_in_games"] = \
            "included (NOT TESTED on real Wii)"
        self.write_manifest(manifest)
        self.assertEqual(self.verify().returncode, 0, self.verify().stderr)
        (self.dist / "bslug/modules/maizo-hid.mod").write_bytes(b"corrupt")
        result = self.verify()
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("brainslug .mod hash mismatch", result.stderr)

    # --- launch.c contracts --------------------------------------------
    def test_launch_resolution_and_record_contracts(self):
        launch = (ROOT / "source/launch.c").read_text()
        # Tier order preserved, game device preferred within a tier.
        self.assertIn("resolve_tiered", launch)
        self.assertIn("resolve_for(g)", launch)
        self.assertIn("resolve_ps1_wiisx_for(g)", launch)
        # Stale launch record on the other device is removed, like the
        # TV-standard file, so per-game config cannot leak across games.
        self.assertIn('"%s/maizo/maizo-launch.txt"', launch)
        # Honest engine identity in the record; legacy fallback named.
        self.assertIn("module_path=%s", launch)
        self.assertIn("gc_engine=%s", launch)
        self.assertIn('"legacy-nintendont"', launch)
        # Missing module error says where the DOL belongs.
        self.assertIn("instale apps/%s/boot.dol no SD ou USB", launch)
        self.assertIn("troque o nucleo PS1", launch)


if __name__ == "__main__":
    unittest.main()
