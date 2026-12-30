#!/usr/bin/env python3
"""Frente I (LD-02/03/04/05/06/08/09/10/13/14): licencas no pacote,
fonte correspondente, pinos por hash, reprodutibilidade, gate de
fallback, decisao WAD, versionamento, release/checksum/suporte.

Host only: nada aqui publica release, toca workflow ou prova Wii real.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import release_kit as rk  # noqa: E402
from test_bundle import fake_dol  # noqa: E402

HEX40 = re.compile(r"^[0-9a-f]{40}$")
HEX64 = re.compile(r"^[0-9a-f]{64}$")


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class VersionCoherenceTests(unittest.TestCase):
    """LD-09: uma versao so (VERSION = meta = forwarder = changelog)."""

    def test_single_version_everywhere(self):
        version = rk.read_version(ROOT)
        self.assertRegex(version, r"^\d+\.\d+\.\d+(-[0-9A-Za-z.]+)?$")
        self.assertEqual((ROOT / "VERSION").read_text().strip(), version)
        for rel in ("apps/maizo/meta.xml", "forwarder/meta.xml"):
            m = re.search(r"<version>([^<]+)</version>", read(rel))
            self.assertIsNotNone(m, rel)
            self.assertEqual(m.group(1), version, rel)
        self.assertIn("## %s" % version, read("CHANGELOG.md"))
        self.assertIn(version, read("README.md"))

    def test_tag_and_zip_names_derive_from_version(self):
        v = rk.read_version(ROOT)
        self.assertEqual(rk.tag_name(v), "v" + v)
        self.assertEqual(rk.zip_name(v), "MaizoWii-%s-ALL-IN-ONE.zip" % v)
        self.assertEqual(rk.source_zip_name(v),
                         "MaizoWii-%s-fonte-correspondente.zip" % v)

    def test_prerelease_is_not_stable(self):
        self.assertFalse(rk.is_stable("1.0.0-rc1"))
        self.assertTrue(rk.is_stable("1.0.0"))
        self.assertFalse(rk.is_stable("0.9.0"))


class RegistryTests(unittest.TestCase):
    """LD-02/03/04: registro cobre vendor/ + binarios + dados."""

    def test_every_vendor_module_registered_with_pinned_ref(self):
        manifest = json.loads(read("vendor/MANIFEST.json"))["modules"]
        comps = {}
        for c in rk.COMPONENTS:
            comps[c["id"]] = c
            if c.get("vendor_name"):
                comps[c["vendor_name"]] = c
        for name, entry in manifest.items():
            self.assertIn(name, comps, name)
            self.assertEqual(comps[name]["pinned_ref"], entry["ref"], name)
            self.assertRegex(entry["ref"], HEX40, name)
            self.assertTrue((ROOT / comps[name]["source_path"]).exists(),
                            name)

    def test_every_redistributed_binary_has_license_and_source(self):
        ids = {c["id"] for c in rk.COMPONENTS}
        for required in ("maizo", "usbloader_gx", "WiiSXRX", "WiiSX",
                         "snes9xgx", "fceugx", "vbagx", "WiiMC",
                         "MaizoGameCube", "maizo-installer",
                         "maizo-forwarder", "brainslug-hid",
                         "libsmb2", "libwupc", "libwiidrc",
                         "wii-curl", "wii-mbedtls", "libwiisocket",
                         "nintendont-controllers", "tabler-icons",
                         "flat-gamepad-icons", "lucide-icons",
                         "kylebing-icons", "liberation-font",
                         "font8x8", "gametdb-database", "mozilla-ca"):
            self.assertIn(required, ids)
        for comp in rk.COMPONENTS:
            self.assertTrue(comp["license_declared"], comp["id"])
            self.assertTrue(comp["upstream"], comp["id"])
            self.assertTrue(comp["source_pointer"], comp["id"])
            self.assertTrue(comp["build"], comp["id"])
            for rel in comp["license_files"]:
                self.assertTrue((ROOT / rel).is_file(),
                                "%s: %s" % (comp["id"], rel))

    def test_registry_validation_clean_but_blockers_honest(self):
        errors, blockers = rk.validate_registry(ROOT)
        self.assertEqual(errors, [])
        text = "\n".join(blockers)
        # Sem licenca declarada no upstream e ref nao pinada sao
        # bloqueadores de 1.0 estavel, nunca escondidos.
        self.assertIn("libwupc", text)
        self.assertIn("brainslug-hid", text)

    def test_kylebing_pin_matches_prepare_script(self):
        rev = re.search(r'REV = "([0-9a-f]{40})"',
                        read("tools/prepare_system_icons.py")).group(1)
        comp = {c["id"]: c for c in rk.COMPONENTS}["kylebing-icons"]
        self.assertEqual(comp["pinned_ref"], rev)


class PinsTests(unittest.TestCase):
    """LD-04: pinos com hash de arvore/arquivo, verificaveis."""

    def test_tree_hash_deterministic_and_sensitive(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "b.txt").write_text("b")
            (root / "a").mkdir()
            (root / "a/c.txt").write_text("c")
            h1 = rk.tree_sha256(root)
            os.utime(root / "b.txt", (0, 0))
            self.assertEqual(h1, rk.tree_sha256(root))
            (root / "b.txt").write_text("B")
            self.assertNotEqual(h1, rk.tree_sha256(root))

    def test_pins_cover_components_with_hashes(self):
        pins = rk.generate_pins(ROOT)
        self.assertEqual(pins["version"], rk.read_version(ROOT))
        by_id = {p["id"]: p for p in pins["components"]}
        for comp in rk.COMPONENTS:
            pin = by_id[comp["id"]]
            self.assertEqual(pin["pinned_ref"], comp["pinned_ref"])
            if comp["source_path"]:
                self.assertRegex(pin["tree_sha256"], HEX64, comp["id"])
                self.assertGreater(pin["files"], 0, comp["id"])
        # wii-curl: hash do pacote confere com vendor/wii-curl/PACKAGES.json
        pkgs = json.loads(read("vendor/wii-curl/PACKAGES.json"))
        self.assertEqual(by_id["wii-curl"]["package_sha256"],
                         pkgs["wii-curl-8.12.1-1-any.pkg.tar.gz"]["sha256"])

    def test_committed_pins_file_matches_repo(self):
        committed = json.loads(read("release/PINS.json"))
        fresh = rk.generate_pins(ROOT)
        self.assertEqual(committed, fresh,
                         "rode: python3 tools/release_kit.py pins")


class LicenseBundleTests(unittest.TestCase):
    """LD-02/03: bundle de licencas + fonte correspondente no pacote."""

    def test_bundle_written_complete(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            index = rk.write_license_bundle(out, ROOT)
            lic = out / "maizo/licenses"
            self.assertTrue((lic / "INDEX.md").is_file())
            self.assertTrue((lic / "SOURCE.md").is_file())
            self.assertTrue((lic / "THIRD_PARTY.md").is_file())
            names = {p.name for p in lic.iterdir()}
            for needed in ("GPL-2.0.txt", "GPL-3.0.txt"):
                self.assertIn(needed, names)
            index_text = (lic / "INDEX.md").read_text(encoding="utf-8")
            source_text = (lic / "SOURCE.md").read_text(encoding="utf-8")
            for comp in rk.COMPONENTS:
                self.assertIn(comp["id"], index_text)
                self.assertIn(comp["id"], source_text)
                self.assertIn(comp["source_pointer"], source_text)
            self.assertIn("build_all.py", source_text)
            self.assertIn(rk.tag_name(rk.read_version(ROOT)), source_text)
            self.assertEqual(set(index["components"]),
                             {c["id"] for c in rk.COMPONENTS})
            # Nenhum arquivo de licenca vazio/placeholder.
            for p in lic.iterdir():
                self.assertGreater(p.stat().st_size, 100, p.name)


class ReproducibleZipTests(unittest.TestCase):
    """LD-05/13: ZIP reproduzivel + SHA256SUMS verificavel."""

    def _tree(self, root, mtime):
        (root / "apps/maizo").mkdir(parents=True)
        (root / "apps/maizo/boot.dol").write_bytes(fake_dol())
        (root / "README.txt").write_text("oi\n")
        for p in root.rglob("*"):
            os.utime(p, (mtime, mtime))

    def test_same_content_same_zip_hash_despite_mtimes(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            a, b = tmp / "a", tmp / "b"
            self._tree(a, 1000000)
            self._tree(b, 1700000000)
            za, zb = tmp / "a.zip", tmp / "b.zip"
            rk.make_reproducible_zip(a, za)
            rk.make_reproducible_zip(b, zb)
            self.assertEqual(hashlib.sha256(za.read_bytes()).hexdigest(),
                             hashlib.sha256(zb.read_bytes()).hexdigest())
            with zipfile.ZipFile(za) as z:
                self.assertEqual(z.namelist(), sorted(z.namelist()))

    def test_compare_zips_explains_difference(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            a, b = tmp / "a", tmp / "b"
            self._tree(a, 1000000)
            self._tree(b, 1000000)
            (b / "README.txt").write_text("mudou\n")
            (b / "extra.txt").write_text("x")
            za, zb = tmp / "a.zip", tmp / "b.zip"
            rk.make_reproducible_zip(a, za)
            rk.make_reproducible_zip(b, zb)
            diff = rk.compare_zips(za, zb)
            self.assertFalse(diff["identical"])
            self.assertEqual(diff["only_in_b"], ["extra.txt"])
            self.assertEqual(diff["changed"], ["README.txt"])
            self.assertTrue(rk.compare_zips(za, za)["identical"])

    def test_sha256sums_roundtrip_and_tamper(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "x.zip").write_bytes(b"payload")
            sums = rk.write_sha256sums(tmp, ["x.zip"])
            self.assertRegex(sums.read_text(), r"^[0-9a-f]{64}  x\.zip\n$")
            self.assertEqual(rk.verify_sha256sums(tmp), [])
            (tmp / "x.zip").write_bytes(b"adulterado")
            self.assertEqual(rk.verify_sha256sums(tmp), ["x.zip"])


class GateTests(unittest.TestCase):
    """LD-06/08/09: gate de fallback, WAD e 1.0 estavel."""

    def _manifest(self, **over):
        m = {"version": rk.read_version(ROOT),
             "adapted_modules": sorted(rk.ADAPTABLE),
             "fallback_modules": [],
             "installer": {"hid_adapted": True,
                           "channel_wad_included": False},
             "channel_wad": rk.wad_decision(),
             "licenses": {"index": "maizo/licenses/INDEX.md"}}
        m.update(over)
        return m

    def test_clean_rc_passes_release_gate_not_stable(self):
        ok, reasons = rk.evaluate_gate(self._manifest(), ROOT,
                                       stable=False)
        self.assertTrue(ok, reasons)
        ok, reasons = rk.evaluate_gate(self._manifest(), ROOT, stable=True)
        self.assertFalse(ok)
        text = "\n".join(reasons)
        self.assertIn("pre-release", text)
        self.assertIn("libwupc", text)

    def test_fallback_blocks_any_release(self):
        m = self._manifest(fallback_modules=["WiiMC"])
        ok, reasons = rk.evaluate_gate(m, ROOT, stable=False)
        self.assertFalse(ok)
        self.assertIn("WiiMC", "\n".join(reasons))

    def test_installer_fallback_and_wad_block(self):
        m = self._manifest(installer={"hid_adapted": False,
                                      "channel_wad_included": True})
        ok, reasons = rk.evaluate_gate(m, ROOT, stable=False)
        self.assertFalse(ok)
        text = "\n".join(reasons)
        self.assertIn("YAWM", text)
        self.assertIn("WAD", text)

    def test_missing_licenses_or_version_block(self):
        m = self._manifest()
        del m["licenses"]
        ok, _ = rk.evaluate_gate(m, ROOT, stable=False)
        self.assertFalse(ok)
        m = self._manifest(version="9.9.9")
        ok, reasons = rk.evaluate_gate(m, ROOT, stable=False)
        self.assertFalse(ok)
        self.assertIn("versao", "\n".join(reasons).lower())

    def test_wad_decision_documented_and_excluded(self):
        d = rk.wad_decision()
        self.assertFalse(d["included_in_official_package"])
        self.assertEqual(d["title_id"], "MIZN")
        self.assertRegex(d["known_sha256"], HEX64)
        self.assertTrue(d["conditions_to_revisit"])
        doc = read("docs/RELEASE_LICENCAS_SUPORTE.md")
        for needle in ("MIZN", "fora do pacote oficial", "LD-08"):
            self.assertIn(needle, doc)


class ReleaseArtifactsTests(unittest.TestCase):
    """LD-10/13: notas + checksums gerados sem publicar nada."""

    def test_release_notes_honest(self):
        notes = rk.release_notes(ROOT)
        v = rk.read_version(ROOT)
        self.assertIn(v, notes)
        self.assertIn("SHA256SUMS", notes)
        self.assertIn("sha256sum -c", notes)
        self.assertIn("WAD", notes)
        if not rk.is_stable(v):
            self.assertIn("pre-release", notes.lower())
            self.assertIn("nao e 1.0 estavel", notes.lower()
                          .replace("ã", "a").replace("é", "e"))

    def test_prepare_release_dir_local_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            dist = tmp / "dist"
            (dist / "apps/maizo").mkdir(parents=True)
            (dist / "apps/maizo/boot.dol").write_bytes(fake_dol())
            out = tmp / "release-out"
            result = rk.prepare_release(dist, out, ROOT)
            names = {p.name for p in out.iterdir()}
            self.assertIn(rk.zip_name(rk.read_version(ROOT)), names)
            self.assertIn("SHA256SUMS.txt", names)
            self.assertIn("RELEASE_NOTES.md", names)
            self.assertEqual(rk.verify_sha256sums(out), [])
            self.assertEqual(result["published"], False)


class SupportDocsTests(unittest.TestCase):
    """LD-14: suporte/seguranca linkados do README e no pacote."""

    def test_support_and_security_exist_and_linked(self):
        for rel in ("SUPPORT.md", "SECURITY.md"):
            text = read(rel)
            self.assertIn("github.com/maizon/MaizoWii/issues", text, rel)
            self.assertIn("diagnostico.log", text, rel)
        readme = read("README.md")
        self.assertIn("SUPPORT.md", readme)
        self.assertIn("SECURITY.md", readme)
        support = read("SUPPORT.md")
        for needle in ("dsi", "versao", "fim de vida"):
            self.assertIn(needle, support.lower()
                          .replace("ã", "a").replace("é", "e"))


class PackageIntegrationTests(unittest.TestCase):
    """package_all embute licencas/versao/suporte; verify confere."""

    def test_package_all_embeds_release_kit(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            modules = tmp / "modules"
            for name in ("usbloader_gx", "WiiSXRX", "WiiSX", "snes9xgx",
                         "fceugx", "vbagx", "WiiMC", "MaizoGameCube"):
                d = modules / "apps" / name
                d.mkdir(parents=True)
                (d / "boot.dol").write_bytes(fake_dol() + name.encode())
            inst = modules / "apps/maizo-installer"
            inst.mkdir(parents=True)
            (inst / "boot.dol").write_bytes(fake_dol() + b"yawm")
            frontend = tmp / "boot.dol"
            frontend.write_bytes(fake_dol() + b"frontend")
            out = tmp / "dist"
            env = dict(os.environ, PYTHONPATH=str(ROOT / "tools"))
            r = subprocess.run(
                [sys.executable, str(ROOT / "tools/package_all.py"),
                 "--frontend", str(frontend), "--modules-dir",
                 str(modules), "--out", str(out)],
                capture_output=True, text=True, env=env, cwd=ROOT)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            for rel in ("maizo/licenses/INDEX.md",
                        "maizo/licenses/SOURCE.md",
                        "maizo/licenses/GPL-2.0.txt",
                        "maizo/licenses/GPL-3.0.txt",
                        "maizo/SUPPORT.md", "maizo/VERSION",
                        "maizo/PINS.json"):
                self.assertTrue((out / rel).is_file(), rel)
            manifest = json.loads(
                (out / "maizo/MODULE_MANIFEST.json").read_text())
            self.assertEqual(manifest["version"], rk.read_version(ROOT))
            self.assertFalse(
                manifest["channel_wad"]["included_in_official_package"])
            self.assertEqual(manifest["licenses"]["index"],
                             "maizo/licenses/INDEX.md")
            ok, reasons = rk.evaluate_gate(manifest, ROOT, stable=False)
            self.assertTrue(ok, reasons)
            v = subprocess.run(
                [sys.executable, str(ROOT / "tools/verify_bundle.py"),
                 "--require-release", str(out)],
                capture_output=True, text=True, env=env, cwd=ROOT)
            self.assertEqual(v.returncode, 0, v.stdout + v.stderr)
            # Adulterar uma licenca quebra o verify de release.
            (out / "maizo/licenses/GPL-2.0.txt").write_text("x")
            v = subprocess.run(
                [sys.executable, str(ROOT / "tools/verify_bundle.py"),
                 "--require-release", str(out)],
                capture_output=True, text=True, env=env, cwd=ROOT)
            self.assertNotEqual(v.returncode, 0)


if __name__ == "__main__":
    unittest.main()
