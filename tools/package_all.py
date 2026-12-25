#!/usr/bin/env python3
"""Reproducible-ish Wii media bundle: official upstream releases pinned by tag.
The bundles are UNMODIFIED upstream binaries. HID support is module-dependent.
Fails closed if a release is missing/ambiguous; never ships a fake boot.dol.
"""
from __future__ import annotations
import argparse
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import tempfile
import time
import urllib.request
import zipfile

MAX_DL = 45 * 1024 * 1024
RELEASES = {
    "usbloader_gx": ("wiidev/usbloadergx", "v4.0-r1283", "usbloadergx_r1283.zip"),
    "WiiSXRX": ("niuus/WiiSXRX", "v3.3", "WiiSXRX-3.3-FS.zip"),
    "WiiSX": ("emukidid/pcsxgc", "Beta_4.2.2", "WiiSX-4.2.2.zip"),
    "snes9xgx": ("dborth/snes9xgx", "5.0.5", "Snes9xGX-5.0.5-Wii.zip"),
    "fceugx": ("dborth/fceugx", "4.0.4", "FCEUltraGX-4.0.4-Wii.zip"),
    "vbagx": ("dborth/vbagx", "3.0.5", "VisualBoyAdvanceGX-3.0.5-Wii.zip"),
    "WiiMC": ("SuperrSonic/WiiMC-SSLC", "v3.0.0-2024", "WiiMC-SS_3.0.0_2024_v1.7z"),
}
# GPL-2.0 licensed WAD manager: interactive, requires an actual user-created WAD.
# Never silently installs anything to NAND.
INSTALLER_RELEASE = ("modmii/YAWM-ModMii-Edition", "1.1", "yawmME.zip")
INSTALLER_LICENSE = ("https://raw.githubusercontent.com/modmii/"
                     "YAWM-ModMii-Edition/1.1/LICENSE")
NINTENDONT_REF = "c683db301c941a64e6fe5cef6ac079bd1a726074"
NINTENDONT_BASE = "https://raw.githubusercontent.com/FIX94/Nintendont/" + NINTENDONT_REF + "/"
NINTENDONT_PROFILE = "controllerconfigs/controller_Genreic_USB_Gamepad_PID=0079_VID=0006.ini"

def download(url: str, path: Path):
    last = None
    for attempt in range(3):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "MAIZO-Wii-Bundler/1.0"})
            with urllib.request.urlopen(req, timeout=90) as response:
                length = response.headers.get("Content-Length")
                if length and int(length) > MAX_DL:
                    raise ValueError("oversized download")
                with path.open("wb") as out:
                    total = 0
                    while True:
                        chunk = response.read(1024 * 1024)
                        if not chunk:
                            break
                        total += len(chunk)
                        if total > MAX_DL:
                            raise ValueError("download exceeds limit")
                        out.write(chunk)
            if path.stat().st_size == 0:
                raise ValueError("empty download")
            return {"bytes": path.stat().st_size, "sha256": hashlib.sha256(path.read_bytes()).hexdigest()}
        except (OSError, ValueError) as exc:
            last = exc
            path.unlink(missing_ok=True)
            if attempt < 2:
                time.sleep(3 + attempt * 4)
    raise RuntimeError("Unable to download " + url + ": " + str(last))

def safe_extract(source: Path, destination: Path):
    """Extract release without path traversal; avoid symlinks and giant payloads."""
    if source.suffix.lower() == ".zip":
        with zipfile.ZipFile(source) as archive:
            members = archive.infolist()
            total = 0
            seen = {}
            # Validate every member before writing anything. ZIP's extractall
            # normalizes names differently on different host platforms.
            for member in members:
                p = PurePosixPath(member.filename.replace("\\", "/"))
                raw_parts = member.filename.replace("\\", "/").rstrip("/").split("/")
                # PurePosixPath silently drops dot/empty components. Reject
                # ambiguous names before normalization or collision checks.
                if any(part in ("", ".", "..") for part in raw_parts):
                    raise ValueError("ambiguous ZIP member path")
                parts = p.parts
                if (not parts or p.is_absolute() or ".." in parts
                        or chr(0) in member.filename
                        or (len(parts[0]) >= 2 and parts[0][0].isalpha()
                            and parts[0][1] == ":")):
                    raise ValueError("unsafe ZIP member")
                # FAT32 cannot safely represent trailing dots/spaces, DOS device
                # names or characters forbidden by Windows-compatible tools.
                # Reject them before writing any archive member.
                for component in parts:
                    base = component.split(".")[0].upper()
                    if (component in (".", "") or component.rstrip(" .") != component
                            or any(ch in component for ch in '<>:"|?*')
                            or any(ord(ch) < 32 for ch in component)
                            or base in {"CON", "PRN", "AUX", "NUL"}
                            or (len(base) == 4 and base[:3] in ("COM", "LPT")
                                and base[3] in "123456789")):
                        raise ValueError("ZIP name incompatible with FAT32")
                key = "/".join(parts).casefold()
                # A file cannot also be a parent directory. Detect conflicts
                # before extraction so order cannot affect the result.
                kind = "dir" if member.is_dir() else "file"
                if key in seen:
                    raise ValueError("duplicate ZIP member")
                for index in range(1, len(parts)):
                    parent = "/".join(parts[:index]).casefold()
                    if seen.get(parent) == "file":
                        raise ValueError("ZIP parent is a file")
                if kind == "file" and any(existing.startswith(key + "/") for existing in seen):
                    raise ValueError("ZIP file shadows directory")
                seen[key] = kind
                mode = (member.external_attr >> 16) & 0o170000
                if member.create_system == 3 and mode not in (0, 0o100000, 0o040000):
                    raise ValueError("unsupported ZIP file type")
                if member.file_size > 0 and member.compress_size == 0:
                    raise ValueError("invalid ZIP compression size")
                total += member.file_size
                if total > 160 * 1024 * 1024:
                    raise ValueError("ZIP content exceeds limit")
            destination.mkdir(parents=True, exist_ok=True)
            for member in members:
                p = PurePosixPath(member.filename.replace("\\", "/"))
                target = destination.joinpath(*p.parts)
                if member.is_dir():
                    target.mkdir(parents=True, exist_ok=True)
                else:
                    target.parent.mkdir(parents=True, exist_ok=True)
                    with archive.open(member) as src, target.open("xb") as dst:
                        shutil.copyfileobj(src, dst)
    elif source.suffix.lower() == ".7z":
        subprocess.run(["7z", "x", "-y", str(source), "-o" + str(destination)], check=True,
                       stdout=subprocess.DEVNULL, timeout=120)
        for p in destination.rglob("*"):
            if p.is_symlink() or not p.resolve().is_relative_to(destination.resolve()):
                raise ValueError("unsafe 7z member")
    else:
        raise ValueError("unknown release archive")

def valid_dol(data: bytes):
    """Conform to MAIZO bootstub MEM2 overlap, BSS and entrypoint rules."""
    if len(data) < 0x100 or len(data) > 12 * 1024 * 1024:
        return False
    import struct
    w = struct.unpack_from(">57I", data, 0)
    offsets, addresses, sizes = w[:18], w[18:36], w[36:54]
    bss, bss_size, entry = w[54], w[55], w[56]
    if not (0x80003F00 <= entry < 0x94000000):
        return False
    reserved = ((0x92000000, 12 * 1024 * 1024),
                (0x93000000, 0x20000),
                (0x93200000, 0x10000))
    def legal_range(addr, length):
        if not (0x80003F00 <= addr < 0x94000000 and
                length <= 0x94000000 - addr):
            return False
        return not any(addr < base + span and base < addr + length
                       for base, span in reserved)
    entry_in_text, sections = False, 0
    for i, (off, addr, length) in enumerate(zip(offsets, addresses, sizes)):
        if not length:
            continue
        sections += 1
        if off < 0x100 or off >= len(data) or length > len(data) - off:
            return False
        if not legal_range(addr, length):
            return False
        if i < 7 and addr <= entry < addr + length:
            entry_in_text = True
    if bss_size and not legal_range(bss, bss_size):
        return False
    return sections > 0 and entry_in_text


def choose_dol(src: Path, name: str):
    candidates = [p for p in src.rglob("*") if p.is_file() and p.suffix.lower() == ".dol"]
    # Prefer the Wii Homebrew Channel boot.dol, not a channel forwarder.
    def score(p: Path):
        parts = [x.lower() for x in p.relative_to(src).parts]
        joined = "/".join(parts)
        expected = name.lower()
        banned = any(x in joined for x in ("gamecube", "wiiu", "channel-installer", "forwarder", "fwd"))
        return (-int(banned), int("apps" in parts), int(expected in joined),
                int(p.name.lower() == "boot.dol"), -len(parts))
    candidates.sort(key=score, reverse=True)
    if not candidates:
        raise ValueError(name + ": archive has no DOL")
    safe_candidates = [p for p in candidates if score(p)[0] == 0]
    if not safe_candidates:
        raise ValueError(name + ": only forwarder/GameCube/WiiU DOL found")
    # A release may contain an invalid preview/placeholder alongside a valid
    # Wii executable. Validate all eligible candidates before failing.
    for chosen in safe_candidates:
        if valid_dol(chosen.read_bytes()):
            return chosen
    raise ValueError(name + ": no valid Wii DOL among " +
                     str(len(safe_candidates)) + " candidates")

def copy_module(src: Path, dst: Path, name: str):
    chosen = choose_dol(src, name)
    dst.mkdir(parents=True, exist_ok=True)
    # Keep icon/meta and adjacent runtime files if present.
    if chosen.name.lower() == "boot.dol":
        for entry in chosen.parent.iterdir():
            if entry.is_file() and entry.suffix.lower() in (".dol", ".xml", ".png", ".cfg", ".txt"):
                shutil.copy2(entry, dst / entry.name)
    shutil.copy2(chosen, dst / "boot.dol")
    return {"from": str(chosen.relative_to(src)), "bytes": (dst / "boot.dol").stat().st_size}

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--frontend", type=Path, default=Path("boot.dol"))
    parser.add_argument("--forwarder", type=Path,
                        help="HBC-testable SD/USB forwarder DOL from CI")
    parser.add_argument("--out", type=Path, default=Path("dist"))
    parser.add_argument("--brainslug-mod", type=Path,
                        help="maizo-hid.mod compilado (HID generico nos jogos)")
    parser.add_argument("--brainslug-dol", type=Path,
                        help="boot.dol do Brainslug p/ alternative_dols/")
    parser.add_argument("--maizogamecube-dol", type=Path,
                        help="boot.dol do MaizoGameCube (repo maizon/MaizoNintendont, "
                             "artefato de CI); motor GameCube padrao permanente")
    parser.add_argument("--brainslug-game", action="append", default=[],
                        metavar="GAMEID6",
                        help="game ID p/ alternative DOL (repetivel)")
    args = parser.parse_args()
    assert valid_dol(args.frontend.read_bytes()), "Frontend DOL is invalid"
    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    (out / "apps/maizo").mkdir(parents=True, exist_ok=True)
    shutil.copy2(args.frontend, out / "apps/maizo/boot.dol")
    shutil.copy2("apps/maizo/meta.xml", out / "apps/maizo/meta.xml")
    if args.forwarder is not None:
        if not valid_dol(args.forwarder.read_bytes()):
            raise ValueError("Forwarder DOL failed validation")
        fwdir = out / "apps/maizo-forwarder"
        fwdir.mkdir(parents=True, exist_ok=True)
        shutil.copy2(args.forwarder, fwdir / "boot.dol")
        shutil.copy2("forwarder/meta.xml", fwdir / "meta.xml")
        # Testable as an HBC app, but NOT a NAND channel or .wad file.
        (out / "maizo").mkdir(exist_ok=True)
        (out / "maizo/FORWARDER_SHA256.txt").write_text(
            hashlib.sha256(args.forwarder.read_bytes()).hexdigest() +
            "  apps/maizo-forwarder/boot.dol\n", encoding="ascii")
    (out / "maizo/controllers").mkdir(parents=True, exist_ok=True)
    shutil.copy2("profiles/0079_0006.ini", out / "maizo/controllers/0079_0006.ini")
    (out / "maizo/database").mkdir(parents=True, exist_ok=True)
    shutil.copy2("data/wiitdb-en.txt", out / "maizo/database/wiitdb-en.txt")
    (out / "maizo/tools").mkdir(parents=True, exist_ok=True)
    for helper in ("cover_sync.py", "build_cover_cache.py", "import_nointro_dat.py"):
        shutil.copy2(Path("tools") / helper, out / "maizo/tools" / helper)

    if args.brainslug_mod is not None:
        import brainslug_pack
        manifest_bslug = brainslug_pack.pack(
            out, args.brainslug_mod, args.brainslug_dol,
            args.brainslug_game)
        print("brainslug HID:", manifest_bslug["files"])
    manifest = {"frontend": "MAIZO-WII", "upstream": {}, "hid": {
        "maizo": "Microntek 0079:0006 + configurable HID profiles",
        # Pre-overlay state; overlay_adapted.py rewrites this summary
        # from the final adapted/fallback inventory.
        "other_modules": "official upstream binaries staged; "
                         "overlay_adapted.py declares adapted vs fallback",
        "brainslug_generic_hid_in_games": (
            "included (NOT TESTED on real Wii)" if args.brainslug_mod
            else "not included: build integrations/brainslug_hid"),
        "brainslug_manifest": (
            "maizo/BRAINSLUG_HID_MANIFEST.json" if args.brainslug_mod
            else None),
    }}
    with tempfile.TemporaryDirectory() as temp:
        tmp = Path(temp)
        for name, (owner, tag, asset) in RELEASES.items():
            url = f"https://github.com/{owner}/releases/download/{tag}/{asset}"
            downloaded = tmp / asset
            checksum = download(url, downloaded)
            unpacked = tmp / ("unpacked-" + name)
            unpacked.mkdir()
            safe_extract(downloaded, unpacked)
            details = copy_module(unpacked, out / "apps" / name, name)
            manifest["upstream"][name] = {"source": owner, "tag": tag,
                                           "archive": checksum, "binary": details}
            print(name, details, flush=True)
            # Preserve accessory files where the archive has conventional root folders.
            for d in unpacked.rglob("*"):
                if d.is_dir() and d.name.lower() == name.lower() and d.parent.name.lower() != "apps":
                    # Do not overwrite an HBC app or copy ROMs.
                    if len(d.relative_to(unpacked).parts) <= 2:
                        for f in d.rglob("*"):
                            if not f.is_file() or f.suffix.lower() not in (".cfg", ".xml", ".txt", ".png", ".ini"):
                                continue
                            rel = f.relative_to(d)
                            target = out / name / rel
                            target.parent.mkdir(parents=True, exist_ok=True)
                            shutil.copy2(f, target)
        # Include the real, GPL-licensed YAWM manager as an interactive
        # Maizo installer entrypoint. It does not bypass installer confirmations.
        # No fake, unsigned or third-party channel WAD is supplied.
        manager, version, archive = INSTALLER_RELEASE
        manager_zip = tmp / archive
        manager_checksum = download(
            f"https://github.com/{manager}/releases/download/{version}/{archive}",
            manager_zip)
        manager_files = tmp / "yawm-manager"
        manager_files.mkdir()
        safe_extract(manager_zip, manager_files)
        manager_dir = out / "apps/maizo-installer"
        manager_dir.mkdir(parents=True, exist_ok=True)
        manager_dol = choose_dol(manager_files, "yawmME")
        shutil.copy2(manager_dol, manager_dir / "boot.dol")
        # Keep upstream source attribution and license text in package.
        license_dest = out / "maizo/YAWM-LICENSE"
        license_dest.parent.mkdir(parents=True, exist_ok=True)
        download(INSTALLER_LICENSE, license_dest)
        (manager_dir / "meta.xml").write_text(
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            '<app version="1"><name>Maizo Installer (YAWM ModMii)</name>'
            '<coder>modmii/YAWM-ModMii-Edition</coder><version>1.1</version>'
            '<short_description>Seleciona e instala WADs com confirmacao</short_description>'
            '<long_description>Gerenciador YAWM GPL-2.0; selecione apenas '
            'o WAD de canal Maizo depois de conferir sua origem.</long_description>'
            '</app>\n', encoding="utf-8")
        wad_dir = out / "wad"
        wad_dir.mkdir(exist_ok=True)
        (wad_dir / "LEIA-ANTES-DE-INSTALAR.txt").write_text(
            "Nenhum WAD de canal foi incluido: requer banner e empacotamento "
            "licenciados e validacao especifica.\n"
            "O app Maizo Installer executa YAWM ModMii Edition interativo; "
            "NUNCA instala automaticamente.\n"
            "Instalar WAD na NAND pode causar brick. Antes: backup NAND, "
            "BootMii/Priiloader e conferir title ID.\n"
            "O DOL forwarder presente em apps/maizo-forwarder NAO e um WAD.\n",
            encoding="utf-8")
        (wad_dir / "wm_config.txt").write_text("StartupPath=/wad\n", encoding="utf-8")
        manifest["installer"] = {
            "type": "YAWM ModMii Edition interactive WAD installer",
            "source": manager, "version": version,
            "archive": manager_checksum,
            "dol_sha256": hashlib.sha256((manager_dir / "boot.dol").read_bytes()).hexdigest(),
            "auto_installs": False,
            "channel_wad_included": False,
        }
        if args.forwarder is not None:
            manifest["forwarder"] = {
                "path": "apps/maizo-forwarder/boot.dol",
                "sha256": hashlib.sha256(args.forwarder.read_bytes()).hexdigest(),
                "mode": "HBC DOL only; no NAND channel",
            }
        # Bundle the Nintendont community controller database used by the
        # MaizoGameCube HID driver (same kernel/controller.ini format).
        controller_zip = tmp / "nin-controllers.zip"
        manifest["upstream"]["nintendont:controllers.zip"] = download(
            NINTENDONT_BASE + "controllerconfigs/controllers.zip", controller_zip)
        controller_src = tmp / "nintendont-profiles"
        controller_src.mkdir()
        safe_extract(controller_zip, controller_src)
        import re
        copied = 0
        for ini in controller_src.rglob("*.ini"):
            if not re.fullmatch(r"[A-Fa-f0-9]{4}_[A-Fa-f0-9]{4}\.ini", ini.name):
                continue
            dest = out / "controllers" / ini.name.upper().replace(".INI", ".ini")
            dest.parent.mkdir(parents=True, exist_ok=True)
            if not dest.exists():
                shutil.copy2(ini, dest)
                copied += 1
        manifest["hid"]["nintendont_database_profiles"] = copied
        # MaizoGameCube (maizon/MaizoNintendont) is the PERMANENT default
        # GameCube engine; the stock Nintendont loader.dol is no longer
        # bundled. Its DOL comes from that repo's CI artifact (private
        # repo: no public download), supplied via --maizogamecube-dol.
        # Fail closed: never ship a fake or stock substitute silently.
        if args.maizogamecube_dol is None:
            raise ValueError(
                "MaizoGameCube DOL missing: pass --maizogamecube-dol with "
                "the boot.dol built by maizon/MaizoNintendont CI")
        if not valid_dol(args.maizogamecube_dol.read_bytes()):
            raise ValueError("MaizoGameCube DOL failed validation")
        for rel in ("apps/MaizoGameCube/boot.dol",
                    "maizo/modules/maizogamecube/boot.dol"):
            dest = out / rel
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(args.maizogamecube_dol, dest)
        (out / "apps/MaizoGameCube/meta.xml").write_text(
            '<?xml version="1.0" encoding="UTF-8"?>\n<app version="1">\n'
            '  <name>MaizoGameCube</name><coder>Maizon</coder>\n'
            '  <short_description>Motor GameCube padrao do MaizoWii</short_description>\n'
            '  <long_description>Fork Maizo do kernel Nintendont (FIX94, GPL-2.0) '
            'com UI propria; lancado pelo MaizoWii via nincfg.bin autoboot.'
            '</long_description>\n</app>\n', encoding="utf-8")
        manifest["upstream"]["MaizoGameCube"] = {
            "source": "maizon/MaizoNintendont (CI artifact, private repo)",
            "kernel": "FIX94/Nintendont " + NINTENDONT_REF + " (GPL-2.0)",
            "dol_sha256": hashlib.sha256(
                args.maizogamecube_dol.read_bytes()).hexdigest(),
            "default_gc_engine": True,
        }
        dest = out / "controllers/0079_0006.ini"
        dest.parent.mkdir(parents=True, exist_ok=True)
        manifest["upstream"]["nintendont:" + NINTENDONT_PROFILE] = download(
            NINTENDONT_BASE + NINTENDONT_PROFILE, dest)
        # Make launcher module paths an explicit invariant.
        expected = {"usbloader_gx", "MaizoGameCube", "WiiSXRX", "WiiSX", "snes9xgx", "fceugx", "vbagx", "WiiMC"}
        for name in expected:
            assert valid_dol((out / "apps" / name / "boot.dol").read_bytes()), name
        (out / "maizo").mkdir(exist_ok=True)
        (out / "maizo/MODULE_MANIFEST.json").write_text(
            json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
        (out / "README-INSTALAR.txt").write_text(
            "MAIZO Wii ALL-IN-ONE - extrair na RAIZ do SD ou USB FAT32.\n"
            "Modulos: versoes adaptadas com HID quando presentes no pacote;\n"
            "sem adaptacao, o DOL oficial do upstream e usado (fallback).\n"
            "O que vale para ESTE pacote esta em maizo/MODULE_MANIFEST.json\n"
            "(adapted_modules x fallback_modules) e HID-COMPATIBILITY.txt.\n"
            "Os jogos, BIOS e chaves Wii/cIOS NAO estao incluidos.\n"
            "Nem todos os gamepads compativeis com MAIZO funcionam dentro dos emuladores.\n"
            "Consulte docs do repositorio para limitacoes e testes.\n"
            "Forwarder HBC em apps/maizo-forwarder (NAO .wad).\n"
            "Maizo Installer em apps/maizo-installer (YAWM interativo).\n"
            "WAD NAO fornecido: precisa de empacotamento licenciado e "
            "teste no Wii real antes de gravar NAND.\n",
            encoding="utf-8")
        print("PASS bundle: all seven external module executables validated")

if __name__ == "__main__":
    main()
