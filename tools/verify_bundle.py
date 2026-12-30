#!/usr/bin/env python3
"""Fail-closed audit for the ALL-IN-ONE package.

Default mode verifies integrity and reports fallback modules loudly:
a green run with fallbacks is NOT HID acceptance (LD-06/IN-15).
Release candidates must pass --require-adapted, which fails when any
adaptable module (or the YAWM installer) is an official fallback.
"""
import json
import hashlib
import os
from pathlib import Path
import sys

from package_all import valid_dol

def _annotate(exc_type, exc, tb):
    import re
    for ln in str(exc).splitlines()[-8:] or [exc_type.__name__]:
        clean = re.sub(r"[^A-Za-z0-9 _.:/-]", " ", ln)[:400]
        print(f"::error title=verify_bundle failure::{clean}",
              flush=True)
    sys.__excepthook__(exc_type, exc, tb)

sys.excepthook = _annotate

REQUIRE_ADAPTED = ("--require-adapted" in sys.argv[1:]
                   or os.environ.get("MAIZO_REQUIRE_ADAPTED") == "1")
# Frente I: --require-release = gate completo (fallback + licencas
# LD-02 + decisao WAD LD-08 + versao LD-09), via release_kit.
REQUIRE_RELEASE = "--require-release" in sys.argv[1:]

EXPECTED = ("maizo", "usbloader_gx", "MaizoGameCube", "WiiSXRX", "WiiSX",
            "snes9xgx", "fceugx", "vbagx", "WiiMC")
# --require-adapted is the LD-06 release gate: a release candidate must
# not ship any module as silent official fallback (no Maizo HID) nor a
# non-adapted YAWM installer. The default audit stays descriptive so
# ordinary all-in-one builds with declared fallbacks still verify.
args = [a for a in sys.argv[1:]
        if a not in ("--require-adapted", "--require-release")]
require_adapted = REQUIRE_ADAPTED
root = Path(args[0] if args else "dist")
assert root.is_dir(), root
for name in EXPECTED:
    dol = root / "apps" / name / "boot.dol"
    assert dol.is_file(), "MISSING " + str(dol)
    assert dol.stat().st_size >= 256, "EMPTY " + str(dol)
    assert valid_dol(dol.read_bytes()), "INVALID " + str(dol)
for mandatory in ("apps/maizo/meta.xml", "controllers/0079_0006.ini",
                  "maizo/controllers/0079_0006.ini", "maizo/MODULE_MANIFEST.json"):
    assert (root / mandatory).is_file(), mandatory
manifest = json.loads((root / "maizo/MODULE_MANIFEST.json").read_text())
assert all(manifest["upstream"].get(name) for name in EXPECTED if name != "maizo" and name != "MaizoGameCube")
hashes = manifest.get("final_dol_sha256")
assert isinstance(hashes, dict) and set(hashes) == set(EXPECTED), "missing/extra final DOL hashes"
for name in EXPECTED:
    actual = hashlib.sha256((root / "apps" / name / "boot.dol").read_bytes()).hexdigest()
    assert hashes[name] == actual, "DOL SHA-256 mismatch: " + name
# Prevent a successful bundle build from silently claiming HID coverage.
ADAPTABLE = {"usbloader_gx", "WiiSXRX", "WiiSX", "WiiMC", "snes9xgx", "fceugx", "vbagx"}
adapted = manifest.get("adapted_modules")
fallback = manifest.get("fallback_modules")
assert isinstance(adapted, list) and isinstance(fallback, list), "adapter inventory missing"
assert len(adapted) == len(set(adapted)) and len(fallback) == len(set(fallback)), "duplicate adapter inventory"
assert set(adapted).isdisjoint(fallback) and set(adapted) | set(fallback) == ADAPTABLE, "adapter inventory mismatch"
assert set(manifest.get("adapted_sha256", {})) == set(adapted), "adapted hash inventory mismatch"
for name in adapted:
    assert manifest["adapted_sha256"][name] == hashes[name], "adapted binary hash mismatch: " + name
for name in ADAPTABLE:
    provenance = manifest.get("module_input_provenance", {}).get(name, "")
    assert ("HID source adapter" in provenance) == (name in adapted), "adapter provenance mismatch: " + name
    if name in fallback:
        assert "official" in provenance, "fallback provenance must say official: " + name
# The readable HID summary must agree with the inventory it summarizes.
hid = manifest.get("hid", {})
if "adapted_modules" in hid or "fallback_modules" in hid:
    assert hid.get("adapted_modules") == adapted, "hid adapted summary mismatch"
    assert hid.get("fallback_modules") == fallback, "hid fallback summary mismatch"
if require_adapted:
    assert not fallback, "release blocked: release gate: fallback modules without Maizo HID: " + ", ".join(fallback)
# MaizoGameCube is the permanent default GC engine: both installed
# copies must exist, be identical, and match the declared provenance.
mgc_copy = root / "maizo/modules/maizogamecube/boot.dol"
assert mgc_copy.is_file() and valid_dol(mgc_copy.read_bytes()), "missing maizo/modules MaizoGameCube copy"
assert hashlib.sha256(mgc_copy.read_bytes()).hexdigest() == hashes["MaizoGameCube"], "MaizoGameCube copies diverge"
mgc_upstream = manifest["upstream"].get("MaizoGameCube", {})
assert mgc_upstream.get("default_gc_engine") is True, "MaizoGameCube not declared default GC engine"
assert mgc_upstream.get("dol_sha256") == hashes["MaizoGameCube"], "MaizoGameCube provenance hash mismatch"
# Brainslug HID-in-games: the claim, its manifest and the packed files
# must agree. Previously verify_bundle never looked at any of it, so a
# bundle could advertise Brainslug HID with the .mod missing/corrupt.
bslug_manifest_path = root / "maizo/BRAINSLUG_HID_MANIFEST.json"
bslug_claim = str(hid.get("brainslug_generic_hid_in_games", ""))
if bslug_claim.startswith("included") or bslug_manifest_path.is_file():
    assert bslug_claim.startswith("included"), "brainslug manifest without inclusion claim"
    assert bslug_manifest_path.is_file(), "brainslug claimed but manifest missing"
    bslug = json.loads(bslug_manifest_path.read_text())
    assert bslug.get("tested_on_real_wii") is False, "unverified brainslug hardware claim"
    for rel in bslug.get("files", []):
        assert (root / rel).is_file(), "brainslug file missing: " + rel
    for rel in bslug.get("files", []):
        if rel.endswith("maizo-hid.mod"):
            digest = hashlib.sha256((root / rel).read_bytes()).hexdigest()
            assert digest == bslug.get("module_sha256"), "brainslug .mod hash mismatch: " + rel
    if bslug.get("alternative_dols"):
        for gid in bslug.get("games", []):
            alt = root / "alternative_dols" / (gid + ".dol")
            assert alt.is_file() and valid_dol(alt.read_bytes()), "brainslug alternative DOL missing/invalid: " + gid
# Vendor model (2026-12-25): no official WiiMC DOL is downloaded, so
# there is no official recovery copy in the package. If a manifest
# ever declares one again, it must exist and match its hash.
backup = manifest.get("wiimc_official_sha256")
if backup:
    original = root / "apps/WiiMC-official/boot.dol"
    assert original.is_file() and valid_dol(original.read_bytes()), "Missing WiiMC original"
    assert hashlib.sha256(original.read_bytes()).hexdigest() == backup, "WiiMC recovery hash mismatch"
    if "WiiMC" not in adapted:
        assert backup == hashes["WiiMC"], "fallback WiiMC differs from official copy"
# Additional HBC DOL and GPL-licensed manager are independent of the
# eight core modules. Verify their provenance whenever the final manifest
# declares them; do not treat a naked DOL as an installable channel WAD.
fw = manifest.get("forwarder")
if fw:
    assert fw["path"] == "apps/maizo-forwarder/boot.dol", "forwarder path mismatch"
    fwd = root / fw["path"]
    assert valid_dol(fwd.read_bytes()), "INVALID forwarder DOL"
    assert hashlib.sha256(fwd.read_bytes()).hexdigest() == fw["sha256"], "forwarder hash mismatch"
    assert (root / "apps/maizo-forwarder/meta.xml").is_file(), "forwarder meta missing"
manager = manifest.get("installer")
if manager:
    assert manager["source"] == "modmii/YAWM-ModMii-Edition", "unapproved installer"
    assert manager["auto_installs"] is False, "unsafe automatic NAND install"
    assert isinstance(manager["channel_wad_included"], bool), "invalid WAD inventory"
    if manager["channel_wad_included"]:
        channel = manifest.get("channel")
        assert isinstance(channel, dict), "channel provenance missing"
        assert channel.get("title_id") == "MIZN", "wrong channel title ID"
        assert channel.get("ios") == 58, "unexpected channel IOS"
        assert channel.get("real_wii_verified") is False, "unverified Wii claim"
        rel = channel.get("path")
        assert rel == "wad/Maizo-Frontend-MIZN-SD-USB.wad"
        wad = root / rel
        assert wad.is_file() and wad.stat().st_size >= 1024, "missing channel WAD"
        digest=hashlib.sha256(wad.read_bytes()).hexdigest()
        assert digest == channel.get("sha256"), "channel WAD SHA mismatch"
        assert digest == "048df39a5b4bbb4ba77da8ea1fc6066061d77fcdf712199e939aa38ed731e96c", "unapproved MIZN WAD"
    else:
        assert not list((root / "wad").glob("*.wad")), "untracked WAD in bundle"
    exe = root / "apps/maizo-installer/boot.dol"
    assert valid_dol(exe.read_bytes()), "INVALID installer manager DOL"
    assert hashlib.sha256(exe.read_bytes()).hexdigest() == manager["dol_sha256"], "installer hash mismatch"
    assert (root / "maizo/YAWM-LICENSE").is_file(), "installer GPL license missing"
    assert (root / "wad/LEIA-ANTES-DE-INSTALAR.txt").is_file(), "installer warning missing"
    assert (root / "wad/wm_config.txt").is_file(), "manager configuration missing"
    if "hid_adapted" in manager:
        assert isinstance(manager["hid_adapted"], bool), "installer HID status must be boolean"
        status = manifest.get("module_input_provenance", {}).get("maizo-installer", "")
        assert status, "installer HID status missing"
        if manager["hid_adapted"]:
            assert "HID source adapted" in status, "installer provenance mismatch"
        else:
            assert "official YAWM" in status, "installer fallback provenance mismatch"

# An installer/forwarder DOL on disk without manifest provenance is an
# unverified binary in the bundle, even if every declared item is fine.
if (root / "apps/maizo-installer/boot.dol").is_file():
    assert manager, "untracked YAWM installer DOL in bundle"
if (root / "apps/maizo-forwarder/boot.dol").is_file():
    assert fw, "untracked forwarder DOL in bundle"
if require_adapted:
    assert manager and manager.get("hid_adapted") is True, \
        "release gate: YAWM installer is not HID-adapted"

# Licencas/fonte (LD-02/03): se o manifesto declara o bundle, cada
# arquivo tem de existir e conferir o SHA-256 declarado.
licenses = manifest.get("licenses")
if licenses:
    for rel, digest in (licenses.get("files_sha256") or {}).items():
        target = root / rel
        assert target.is_file(), "license file missing: " + rel
        assert hashlib.sha256(target.read_bytes()).hexdigest() == digest, \
            "license file hash mismatch: " + rel
    assert (root / licenses["index"]).is_file(), "license index missing"
    assert (root / licenses["source"]).is_file(), "source pointer missing"
if REQUIRE_RELEASE:
    import release_kit
    ok, reasons = release_kit.evaluate_gate(manifest, release_kit.ROOT)
    assert ok, "release gate: " + "; ".join(reasons)
    assert licenses, "release gate: license bundle missing"
    for rel in ("maizo/SUPPORT.md", "maizo/VERSION", "maizo/PINS.json"):
        assert (root / rel).is_file(), "release file missing: " + rel
    assert (root / "maizo/VERSION").read_text().strip() == \
        manifest["version"], "packaged VERSION diverges from manifest"

files = list(root.rglob("*"))
assert not any(f.is_symlink() for f in files)
# Honest fallback reporting / release gate (LD-06). CI green with a
# fallback module must never read as HID acceptance.
installer_fallback = bool(manager) and not manager.get("hid_adapted")
if fallback or installer_fallback:
    names = list(fallback) + (["maizo-installer"] if installer_fallback else [])
    print("WARNING: official fallback (sem HID adaptado): " + ", ".join(names))
    assert not REQUIRE_ADAPTED, (
        "release blocked: fallback modules not HID-adapted: " + ", ".join(names))
print("PASS: all nine application executables and controller profiles present")
