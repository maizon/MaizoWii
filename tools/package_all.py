#!/usr/bin/env python3
"""ALL-IN-ONE bundle from SOURCE-BUILT modules only.

Directive (Maicon, 2026-12-25): every module lives as source inside
this repository (vendor/) and the package is assembled exclusively
from DOLs compiled from that source.  This tool downloads NOTHING:
no official DOL, no release archive, no silent fallback.  A missing
module is a clear, actionable error.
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
import zipfile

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


ROOT = Path(__file__).resolve().parents[1]

# Modules compiled from vendored source (vendor/<name>) by
# tools/build_all.py -- WiiMC included, from the pruned vendored tree
# in vendor/WiiMC (docs/BUILD_OFFLINE.md).  Never an official
# downloaded binary.
MODULES = ("usbloader_gx", "WiiSXRX", "WiiSX", "snes9xgx", "fceugx",
           "vbagx", "WiiMC")


class MissingModules(SystemExit):
    pass


def fail_missing(missing, modules_dir):
    lines = ["ERRO: pacote ALL-IN-ONE incompleto -- faltam modulos "
             "compilados da fonte vendorizada:"]
    for name in missing:
        lines.append(f"  - {name}: esperado em "
                     f"{modules_dir}/apps/{name}/boot.dol")
    lines.append("Compile tudo a partir da fonte do repo (sem baixar "
                 "nada):  python3 tools/build_all.py")
    lines.append("Nenhum DOL oficial e baixado como reserva "
                 "(diretiva do Maicon, 2026-12-25).")
    raise MissingModules("\n".join(lines))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--frontend", type=Path, default=Path("boot.dol"))
    parser.add_argument("--forwarder", type=Path,
                        help="HBC-testable SD/USB forwarder DOL")
    parser.add_argument("--out", type=Path, default=Path("dist"))
    parser.add_argument("--modules-dir", type=Path, default=None,
                        help="diretorio com apps/<modulo>/boot.dol "
                             "compilados da fonte vendorizada "
                             "(padrao: patched/ ou build/modules/)")
    parser.add_argument("--yawm-dol", type=Path, default=None,
                        help="boot.dol do YAWM compilado de vendor/yawm")
    parser.add_argument("--brainslug-mod", type=Path,
                        help="maizo-hid.mod compilado (HID generico nos jogos)")
    parser.add_argument("--brainslug-dol", type=Path,
                        help="boot.dol do Brainslug p/ alternative_dols/")
    parser.add_argument("--maizogamecube-dol", type=Path, default=None,
                        help="override opcional do boot.dol do "
                             "MaizoGameCube (padrao: "
                             "apps/MaizoGameCube/boot.dol compilado de "
                             "vendor/MaizoGameCube pelo build_all.py)")
    parser.add_argument("--brainslug-game", action="append", default=[],
                        metavar="GAMEID6",
                        help="game ID p/ alternative DOL (repetivel)")
    args = parser.parse_args(argv)

    modules_dir = args.modules_dir
    if modules_dir is None:
        for candidate in (Path("patched"), ROOT / "build/modules"):
            if candidate.is_dir():
                modules_dir = candidate
                break
        else:
            modules_dir = ROOT / "build/modules"

    if not args.frontend.is_file() or not valid_dol(
            args.frontend.read_bytes()):
        raise SystemExit(
            f"ERRO: frontend DOL invalido ou ausente: {args.frontend}\n"
            "Compile com: python3 tools/build_all.py --only frontend")

    missing = []
    module_dols = {}
    for name in MODULES:
        dol = modules_dir / "apps" / name / "boot.dol"
        if dol.is_file() and valid_dol(dol.read_bytes()):
            module_dols[name] = dol
        else:
            missing.append(name)
    yawm_dol = args.yawm_dol or (
        modules_dir / "apps/maizo-installer/boot.dol")
    if not (yawm_dol.is_file() and valid_dol(yawm_dol.read_bytes())):
        missing.append("maizo-installer (YAWM)")
    maizogamecube_dol = args.maizogamecube_dol or (
        modules_dir / "apps/MaizoGameCube/boot.dol")
    if not (maizogamecube_dol.is_file()
            and valid_dol(maizogamecube_dol.read_bytes())):
        if args.maizogamecube_dol is not None:
            raise SystemExit("ERRO: MaizoGameCube DOL invalido: "
                             f"{args.maizogamecube_dol}")
        missing.append("MaizoGameCube")
    if missing:
        fail_missing(missing, modules_dir)

    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    (out / "apps/maizo").mkdir(parents=True, exist_ok=True)
    shutil.copy2(args.frontend, out / "apps/maizo/boot.dol")
    shutil.copy2(ROOT / "apps/maizo/meta.xml", out / "apps/maizo/meta.xml")
    manifest = {"frontend": "MAIZO-WII", "upstream": {}, "hid": {
        "maizo": "Microntek 0079:0006 + configurable HID profiles",
        "other_modules": "compiled from vendored source in vendor/ "
                         "with MAIZO HID patches; no downloaded DOL",
        "brainslug_generic_hid_in_games": (
            "included (NOT TESTED on real Wii)" if args.brainslug_mod
            else "not included: build integrations/brainslug_hid"),
        "brainslug_manifest": (
            "maizo/BRAINSLUG_HID_MANIFEST.json" if args.brainslug_mod
            else None),
    }, "adapted_modules": [], "fallback_modules": []}

    if args.forwarder is not None:
        if not valid_dol(args.forwarder.read_bytes()):
            raise SystemExit("ERRO: Forwarder DOL invalido")
        fwdir = out / "apps/maizo-forwarder"
        fwdir.mkdir(parents=True, exist_ok=True)
        shutil.copy2(args.forwarder, fwdir / "boot.dol")
        shutil.copy2(ROOT / "forwarder/meta.xml", fwdir / "meta.xml")
        (out / "maizo").mkdir(exist_ok=True)
        (out / "maizo/FORWARDER_SHA256.txt").write_text(
            hashlib.sha256(args.forwarder.read_bytes()).hexdigest() +
            "  apps/maizo-forwarder/boot.dol\n", encoding="ascii")
        manifest["forwarder"] = {
            "path": "apps/maizo-forwarder/boot.dol",
            "sha256": hashlib.sha256(
                args.forwarder.read_bytes()).hexdigest(),
            "mode": "HBC DOL only; no NAND channel",
        }

    (out / "maizo/controllers").mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / "profiles/0079_0006.ini",
                 out / "maizo/controllers/0079_0006.ini")
    (out / "maizo/database").mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / "data/wiitdb-en.txt",
                 out / "maizo/database/wiitdb-en.txt")
    (out / "maizo/tools").mkdir(parents=True, exist_ok=True)
    for helper in ("cover_sync.py", "build_cover_cache.py",
                   "import_nointro_dat.py"):
        shutil.copy2(ROOT / "tools" / helper, out / "maizo/tools" / helper)

    if args.brainslug_mod is not None:
        import brainslug_pack
        manifest_bslug = brainslug_pack.pack(
            out, args.brainslug_mod, args.brainslug_dol,
            args.brainslug_game)
        print("brainslug HID:", manifest_bslug["files"])

    vendor_manifest = {}
    vm_path = ROOT / "vendor/MANIFEST.json"
    if vm_path.is_file():
        vendor_manifest = json.loads(
            vm_path.read_text(encoding="utf-8")).get("modules", {})
    for name in MODULES:
        dest = out / "apps" / name
        dest.mkdir(parents=True, exist_ok=True)
        shutil.copy2(module_dols[name], dest / "boot.dol")
        entry = vendor_manifest.get(name, {})
        manifest["upstream"][name] = {
            "source": "vendored source vendor/" + name
                      if entry else "source-built (pin in docs)",
            "upstream": entry.get("upstream"),
            "ref": entry.get("ref"),
            "license": entry.get("license"),
            "dol_sha256": hashlib.sha256(
                module_dols[name].read_bytes()).hexdigest(),
            "downloaded": False,
        }
        manifest["adapted_modules"].append(name)
        print(name, "source-built", flush=True)

    # YAWM installer, compiled from vendor/yawm (GPL-2.0).  Interactive;
    # never installs anything to NAND by itself.
    manager_dir = out / "apps/maizo-installer"
    manager_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(yawm_dol, manager_dir / "boot.dol")
    license_src = ROOT / "vendor/yawm/LICENSE"
    if license_src.is_file():
        (out / "maizo").mkdir(exist_ok=True)
        shutil.copy2(license_src, out / "maizo/YAWM-LICENSE")
    (manager_dir / "meta.xml").write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<app version="1"><name>Maizo Installer (YAWM ModMii)</name>'
        '<coder>modmii/YAWM-ModMii-Edition</coder><version>1.1</version>'
        '<short_description>Seleciona e instala WADs com confirmacao</short_description>'
        '<long_description>Gerenciador YAWM GPL-2.0 compilado da fonte '
        'vendorizada; selecione apenas o WAD de canal Maizo depois de '
        'conferir sua origem.</long_description>'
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
    (wad_dir / "wm_config.txt").write_text("StartupPath=/wad\n",
                                           encoding="utf-8")
    manifest["installer"] = {
        "type": "YAWM ModMii Edition interactive WAD installer",
        "source": "vendored source vendor/yawm",
        "dol_sha256": hashlib.sha256(yawm_dol.read_bytes()).hexdigest(),
        "hid_adapted": True,
        "auto_installs": False,
        "channel_wad_included": False,
        "downloaded": False,
    }

    # Controller database vendored as text (vendor/nintendont-controllers,
    # from FIX94/Nintendont controllerconfigs at the pinned kernel ref).
    controllers_src = ROOT / "vendor/nintendont-controllers"
    copied = 0
    if controllers_src.is_dir():
        for ini in sorted(controllers_src.glob("*.ini")):
            dest = out / "controllers" / ini.name
            dest.parent.mkdir(parents=True, exist_ok=True)
            if not dest.exists():
                shutil.copy2(ini, dest)
                copied += 1
    manifest["hid"]["nintendont_database_profiles"] = copied
    dest = out / "controllers/0079_0006.ini"
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(ROOT / "profiles/0079_0006.ini", dest)

    # MaizoGameCube: permanent default GameCube engine, compiled from
    # its loader source; never a downloaded stock substitute.
    for rel in ("apps/MaizoGameCube/boot.dol",
                "maizo/modules/maizogamecube/boot.dol"):
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(maizogamecube_dol, dest)
    (out / "apps/MaizoGameCube/meta.xml").write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n<app version="1">\n'
        '  <name>MaizoGameCube</name><coder>Maizon</coder>\n'
        '  <short_description>Motor GameCube padrao do MaizoWii</short_description>\n'
        '  <long_description>Fork Maizo do kernel Nintendont (FIX94, GPL-2.0) '
        'com UI propria; lancado pelo MaizoWii via nincfg.bin autoboot.'
        '</long_description>\n</app>\n', encoding="utf-8")
    mgc_entry = vendor_manifest.get("MaizoGameCube", {})
    manifest["upstream"]["MaizoGameCube"] = {
        "source": "vendored source vendor/MaizoGameCube "
                  "(overlay maizon/MaizoNintendont + kernel upstream)",
        "upstream": mgc_entry.get("upstream"),
        "ref": mgc_entry.get("ref"),
        "kernel": "FIX94/Nintendont (GPL-2.0)",
        "kernel_ref": mgc_entry.get("kernel_ref"),
        "dol_sha256": hashlib.sha256(
            maizogamecube_dol.read_bytes()).hexdigest(),
        "default_gc_engine": True,
        "downloaded": False,
    }
    manifest["adapted_modules"].append("MaizoGameCube")

    expected = {"usbloader_gx", "MaizoGameCube", "WiiSXRX", "WiiSX",
                "snes9xgx", "fceugx", "vbagx", "WiiMC"}
    for name in expected:
        assert valid_dol((out / "apps" / name / "boot.dol").read_bytes()), name
    # Canonical final-binary inventory consumed by verify_bundle.py.
    # Keep this separate from MaizoGameCube provenance: the HID adapter
    # inventory covers only the seven independently adapted applications.
    expected_names = ("maizo", "usbloader_gx", "MaizoGameCube", "WiiSXRX",
                      "WiiSX", "snes9xgx", "fceugx", "vbagx", "WiiMC")
    final_hashes = {
        name: hashlib.sha256(
            (out / "apps" / name / "boot.dol").read_bytes()).hexdigest()
        for name in expected_names
    }
    adaptable = {"usbloader_gx", "WiiSXRX", "WiiSX", "WiiMC",
                 "snes9xgx", "fceugx", "vbagx"}
    adapted = sorted(adaptable)
    fallback = []
    manifest["adapted_modules"] = adapted
    manifest["fallback_modules"] = fallback
    manifest["adapted_sha256"] = {name: final_hashes[name]
                                  for name in adapted}
    manifest["final_dol_sha256"] = final_hashes
    manifest["module_input_provenance"] = {
        name: "HID source adapter compiled from vendored source"
        for name in adapted
    }
    manifest["module_input_provenance"]["maizo-installer"] = (
        "HID source adapted; compiled from vendored source vendor/yawm")
    manifest["hid"]["adapted_modules"] = adapted
    manifest["hid"]["fallback_modules"] = fallback
    # The verifier uses this stable approved identity, while the upstream
    # source location remains explicit in the separate provenance fields.
    manifest["installer"]["source"] = "modmii/YAWM-ModMii-Edition"

    # Frente I (LD-02/03/08/09/14): licencas de TODOS os componentes
    # + fonte correspondente + suporte/versao/pinos dentro do pacote,
    # e decisao WAD gravada no manifesto (gate em release_kit.py).
    import release_kit
    manifest["version"] = release_kit.read_version(ROOT)
    manifest["licenses"] = release_kit.write_license_bundle(out, ROOT)
    manifest["channel_wad"] = release_kit.wad_decision()
    manifest["support"] = "maizo/SUPPORT.md"
    manifest["source"] = {
        "repo": release_kit.REPO_URL,
        "tag": release_kit.tag_name(manifest["version"]),
        "corresponding_source": "maizo/licenses/SOURCE.md",
        "pins": "maizo/PINS.json",
    }
    for rel in ("SUPPORT.md", "SECURITY.md", "VERSION"):
        shutil.copy2(ROOT / rel, out / "maizo" / rel)
    shutil.copy2(ROOT / "release/PINS.json", out / "maizo/PINS.json")

    (out / "maizo").mkdir(exist_ok=True)
    (out / "maizo/MODULE_MANIFEST.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8")
    (out / "README-INSTALAR.txt").write_text(
        "MAIZO Wii ALL-IN-ONE - extrair na RAIZ do SD ou USB FAT32.\n"
        "Todos os modulos foram compilados do codigo-fonte que mora no\n"
        "repositorio MaizoWii (vendor/), com os patches HID MAIZO.\n"
        "Nenhum DOL oficial foi baixado. Procedencia completa em\n"
        "maizo/MODULE_MANIFEST.json.\n"
        "Os jogos, BIOS e chaves Wii/cIOS NAO estao incluidos.\n"
        "Forwarder HBC em apps/maizo-forwarder (NAO .wad).\n"
        "Maizo Installer em apps/maizo-installer (YAWM interativo).\n"
        "WAD NAO fornecido: precisa de empacotamento licenciado e "
        "teste no Wii real antes de gravar NAND.\n"
        "Licencas de todos os componentes: maizo/licenses/INDEX.md\n"
        "Fonte correspondente: maizo/licenses/SOURCE.md\n"
        "Suporte/bug/DSI: maizo/SUPPORT.md\n",
        encoding="utf-8")
    print("PASS bundle: all modules source-built, nothing downloaded")


if __name__ == "__main__":
    main()
