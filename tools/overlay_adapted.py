#!/usr/bin/env python3
"""Replace official modules with successfully built HID-adapted modules.

Never copy a missing/corrupt build. A failed adapter automatically retains the
official upstream DOL and marks fallback in the install manifest.
"""
from __future__ import annotations
import hashlib
import json
from pathlib import Path
import shutil
import sys
from package_all import valid_dol

MODULES=("usbloader_gx","WiiSXRX","WiiSX","WiiMC","snes9xgx","fceugx","vbagx")

def overlay(adapter_root: Path, dist: Path) -> dict[str,str]:
    manifest_path=dist/"maizo/MODULE_MANIFEST.json"
    manifest=json.loads(manifest_path.read_text(encoding="utf-8"))
    # Source-built package (2026-12-25 directive): package_all.py only
    # stages DOLs compiled from vendored source and downloads nothing,
    # so there is no official fallback left to overlay.  Verify the
    # staged hashes against the manifest and finish honestly.
    if (set(MODULES) <= set(manifest.get("adapted_modules", []))
            and not manifest.get("fallback_modules")):
        status={}
        for module in MODULES:
            dol=dist/"apps"/module/"boot.dol"
            if dol.is_symlink() or not dol.is_file() \
                    or not valid_dol(dol.read_bytes()):
                raise ValueError("Missing or invalid source-built "
                                 "module: "+module)
            digest=hashlib.sha256(dol.read_bytes()).hexdigest()
            declared=manifest.get("upstream",{}).get(module,{}) \
                .get("dol_sha256")
            if declared and declared != digest:
                raise ValueError("Source-built module hash mismatch: "
                                 +module)
            status[module]="compiled from vendored source vendor/" \
                +module+" with MAIZO HID patches (hardware tests pending)"
        manifest["adapted_sha256"]={
            m: hashlib.sha256((dist/"apps"/m/"boot.dol")
                              .read_bytes()).hexdigest()
            for m in MODULES}
        manifest["final_dol_sha256"]={
            name: hashlib.sha256((dist/"apps"/name/"boot.dol")
                                 .read_bytes()).hexdigest()
            for name in ("maizo","usbloader_gx","MaizoGameCube",
                         "WiiSXRX","WiiSX","snes9xgx","fceugx","vbagx",
                         "WiiMC")
            if (dist/"apps"/name/"boot.dol").is_file()}
        manifest["module_input_provenance"]=status
        hid=manifest.setdefault("hid",{})
        hid["adapted_modules"]=manifest["adapted_modules"]
        hid["fallback_modules"]=[]
        hid["other_modules"]=("all modules compiled from vendored "
                              "source; no downloaded DOL, no fallback")
        manifest_path.write_text(
            json.dumps(manifest,ensure_ascii=False,indent=2)+"\n",
            encoding="utf-8")
        (dist/"HID-COMPATIBILITY.txt").write_text(
            "MAIZO: todos os modulos compilados da fonte vendorizada "
            "(vendor/) com patches HID; nenhum DOL baixado.\n"
            +"\n".join(f"{k}: {v}" for k,v in status.items())+"\n",
            encoding="utf-8")
        return status
    # Rebuild provenance from this invocation, never trust a prior manifest.
    # Otherwise a second packaging pass can claim an official fallback as HID.
    previous_adapted = manifest.get("adapted_sha256", {})
    # An in-place rerun may contain an adapted DOL from a previous pass.
    # If its source disappears, do not relabel that binary as official.
    # A clean package_all.py staging pass is required to restore fallback.
    for module in MODULES:
        previous_hash = previous_adapted.get(module)
        candidate = dist / "apps" / module / "boot.dol"
        source = adapter_root / "apps" / module / "boot.dol"
        if previous_hash and not source.is_file() and candidate.is_file():
            current_hash = hashlib.sha256(candidate.read_bytes()).hexdigest()
            if current_hash == previous_hash:
                raise ValueError("Cannot relabel adapted DOL as official fallback: " + module +
                                 "; rebuild clean dist before overlay")
    # Validate every input before touching dist: a corrupt later adapter must
    # never leave an earlier module replaced with a stale manifest.
    prepared = {}
    for module in MODULES:
        source = adapter_root / "apps" / module / "boot.dol"
        destination = dist / "apps" / module / "boot.dol"
        if destination.is_symlink() or not destination.is_file():
            raise ValueError("Missing or unsafe staged module: " + module)
        if not source.exists() and not source.is_symlink():
            continue
        if source.is_symlink() or not source.is_file():
            raise ValueError("Unsafe adapted binary: " + str(source))
        contents = source.read_bytes()
        if len(contents) > 12 * 1024 * 1024 or not valid_dol(contents):
            raise ValueError("Invalid adapted module: " + module)
        # An "adapted" DOL byte-identical to the staged official binary
        # is a fallback in disguise (e.g. CI staging the upstream DOL
        # into patched/): a source-patched rebuild cannot be identical.
        if contents == destination.read_bytes():
            raise ValueError("Adapted module identical to official fallback: "
                             + module + "; refusing to claim HID adaptation")
        prepared[module] = contents
    # Cross-copy guard: two different modules (or the frontend /
    # MaizoGameCube) can never legitimately share one binary. A staging
    # mistake that copies e.g. the FCE Ultra GX DOL over VBA GX would
    # otherwise pass valid_dol and be advertised as adapted VBA GX.
    seen_hashes = {}
    for module, contents in prepared.items():
        digest = hashlib.sha256(contents).hexdigest()
        if digest in seen_hashes:
            raise ValueError("Adapted modules share one binary: "
                             + seen_hashes[digest] + " and " + module)
        seen_hashes[digest] = module
    for core in ("maizo", "MaizoGameCube"):
        core_dol = dist / "apps" / core / "boot.dol"
        if core_dol.is_file():
            digest = hashlib.sha256(core_dol.read_bytes()).hexdigest()
            if digest in seen_hashes:
                raise ValueError("Adapted module " + seen_hashes[digest]
                                 + " is a copy of the " + core + " DOL")
    # Installer candidates must pass the same preflight before ANY DOL is
    # changed. An in-place rerun without its source cannot relabel a previous
    # HID build as the official YAWM binary.
    installer = manifest.get("installer")
    manager_prepared = None
    manager_dst = dist / "apps/maizo-installer/boot.dol"
    manager_src = adapter_root / "apps/maizo-installer/boot.dol"
    if installer:
        if manager_dst.is_symlink() or not manager_dst.is_file():
            raise ValueError("Missing or unsafe staged YAWM installer")
        if manager_src.exists() or manager_src.is_symlink():
            if manager_src.is_symlink() or not manager_src.is_file():
                raise ValueError("Unsafe adapted YAWM installer")
            manager_prepared = manager_src.read_bytes()
            if len(manager_prepared)>12*1024*1024 or not valid_dol(manager_prepared):
                raise ValueError("Invalid adapted YAWM installer DOL")
            if manager_prepared == manager_dst.read_bytes():
                raise ValueError("Adapted YAWM identical to official fallback; "
                                 "refusing to claim HID adaptation")
        elif installer.get("hid_adapted") and (
            hashlib.sha256(manager_dst.read_bytes()).hexdigest()
                == installer.get("dol_sha256")
        ):
            raise ValueError("Cannot relabel adapted YAWM as official fallback; "
                             "rebuild clean dist")
    # Always preserve the officially working WiiMC as WiiMC-official,
    # even when the adapted build is unavailable (fallback). The
    # frontend's "original/browser" mode resolves exactly that path;
    # creating it only on adapted success made the stable path vanish
    # precisely in fallback packages, where apps/WiiMC is official.
    wiimc_destination = dist / "apps/WiiMC/boot.dol"
    official = dist / "apps/WiiMC-official/boot.dol"
    if "wiimc_official_sha256" not in manifest:
        current = wiimc_destination.read_bytes()
        current_hash = hashlib.sha256(current).hexdigest()
        if previous_adapted.get("WiiMC") == current_hash:
            raise ValueError("Cannot preserve adapted WiiMC as official; "
                             "rebuild clean dist before overlay")
        if not valid_dol(current):
            raise ValueError("Cannot preserve invalid official WiiMC")
        official.parent.mkdir(parents=True, exist_ok=True)
        official.write_bytes(current)
        manifest["wiimc_official_sha256"] = current_hash
    elif (not official.is_file() or hashlib.sha256(official.read_bytes()).hexdigest()
          != manifest["wiimc_official_sha256"]):
        raise ValueError("WiiMC official recovery copy missing or modified")
    manifest["adapted_sha256"] = {}
    status = {}
    for module in MODULES:
        destination = dist / "apps" / module / "boot.dol"
        if module not in prepared:
            status[module] = "official (HID adapter binary unavailable)"
            continue
        contents = prepared[module]
        tmp = destination.with_suffix(".patched")
        tmp.write_bytes(contents)
        tmp.replace(destination)
        status[module] = "maizo HID source adapter (hardware tests still pending)"
        manifest["adapted_sha256"][module] = hashlib.sha256(contents).hexdigest()
    if installer:
        if manager_prepared is None:
            installer["hid_adapted"] = False
            status["maizo-installer"] = "official YAWM, USB HID not adapted"
        else:
            tmp = manager_dst.with_suffix(".patched")
            tmp.write_bytes(manager_prepared)
            tmp.replace(manager_dst)
            installer["hid_adapted"] = True
            installer["dol_sha256"] = hashlib.sha256(manager_prepared).hexdigest()
            status["maizo-installer"] = "HID source adapted, NOT Wii hardware validated"
    status["MaizoGameCube"]="Maizo fork of Nintendont kernel; own HID driver / controller.ini"
    # Record the final on-disk executable for every module, including fallbacks.
    # This is intentionally calculated AFTER overlays so the manifest cannot
    # describe a superseded upstream binary.
    all_modules=("maizo", "usbloader_gx", "MaizoGameCube", "WiiSXRX", "WiiSX",
                 "snes9xgx", "fceugx", "vbagx", "WiiMC")
    manifest["final_dol_sha256"]={name: hashlib.sha256(
        (dist/"apps"/name/"boot.dol").read_bytes()).hexdigest()
        for name in all_modules}
    manifest["module_input_provenance"]=status
    manifest["adapted_modules"]=sorted(name for name in MODULES if name in manifest.get("adapted_sha256", {}))
    manifest["fallback_modules"]=sorted(name for name in MODULES if name not in manifest.get("adapted_sha256", {}))
    # Keep the human-readable HID summary in sync with the inventory:
    # package_all.py writes it before any overlay, so without this the
    # manifest kept claiming "official unmodified binary" for modules
    # that were in fact replaced by HID-adapted builds (and vice versa).
    hid = manifest.setdefault("hid", {})
    hid["adapted_modules"] = manifest["adapted_modules"]
    hid["fallback_modules"] = manifest["fallback_modules"]
    hid["other_modules"] = (
        "HID-adapted (hardware validation pending): "
        + (", ".join(manifest["adapted_modules"]) or "none")
        + "; official upstream fallback without Maizo HID: "
        + (", ".join(manifest["fallback_modules"]) or "none"))
    manifest_path.write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8")
    (dist / "HID-COMPATIBILITY.txt").write_text(
        "MAIZO: MaizoGameCube/Nintendont profiles and standard HID report descriptor parser;\n" +
        "unsupported IOS/device protocols are not automatically emulated.\n" +
        "\n".join(f"{k}: {v}" for k, v in status.items()) +
        "\nHID support with unsupported USB protocols "
        "(0810:0001, XInput) is NOT guaranteed.\n",
        encoding="utf-8")
    return status

if __name__=="__main__":
    root=Path(sys.argv[1] if len(sys.argv)>1 else "patched")
    dist=Path(sys.argv[2] if len(sys.argv)>2 else "dist")
    for name,summary in overlay(root,dist).items():
        print(f"{name}: {summary}")
