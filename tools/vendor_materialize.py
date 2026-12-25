#!/usr/bin/env python3
"""Materialize vendored upstream source trees for an offline build.

Every module that ships in the ALL-IN-ONE package lives as SOURCE inside
this repository under vendor/<module>/ (directive from Maicon, 2026-12-25:
"todos morem na minha repo", no downloaded DOLs).  Text files are stored
verbatim.  Binary files (fonts, images, prebuilt .a archives that upstream
itself ships) cannot travel through the GitHub snapshot push used by this
project (UTF-8 only), so they are stored base64-encoded as <name>.b64 and
decoded here, with SHA-256 verification against vendor/MANIFEST.json.

Usage:
  python3 tools/vendor_materialize.py --list
  python3 tools/vendor_materialize.py WiiMC --out build/vendor/WiiMC
  python3 tools/vendor_materialize.py --all --out build/vendor
"""
from __future__ import annotations
import argparse
import base64
import hashlib
import json
import lzma
from pathlib import Path
import shutil
import sys

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor"
MANIFEST = VENDOR / "MANIFEST.json"


def load_manifest() -> dict:
    if not MANIFEST.is_file():
        raise SystemExit("ERRO: vendor/MANIFEST.json nao existe. "
                         "A fonte vendorizada nao esta neste clone.")
    return json.loads(MANIFEST.read_text(encoding="utf-8"))


def materialize(module: str, out: Path, manifest: dict) -> Path:
    entry = manifest["modules"].get(module)
    if entry is None:
        known = ", ".join(sorted(manifest["modules"]))
        raise SystemExit(f"ERRO: modulo '{module}' nao esta vendorizado. "
                         f"Vendorizados: {known}")
    src = VENDOR / entry["path"]
    if not src.is_dir():
        raise SystemExit(f"ERRO: vendor/{entry['path']} nao existe neste "
                         "clone; a fonte do modulo nao esta integrada.")
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    binaries = entry.get("binary_files", {})
    seen_binaries = set()
    for path in sorted(src.rglob("*")):
        if path.is_dir() or path.is_symlink():
            continue
        rel = path.relative_to(src)
        if rel.name == "VENDOR_PROVENANCE.md":
            continue
        if path.suffix == ".b64":
            # <name>.b64 or <name>.xz.b64 (large archives, xz first)
            packed = base64.b64decode(path.read_bytes())
            if rel.name.endswith(".xz.b64"):
                original = Path(rel.as_posix()[:-len(".xz.b64")])
                data = lzma.decompress(packed)
            else:
                original = rel.with_suffix("")
                data = packed
            key = original.as_posix()
            expected = binaries.get(key, {}).get("sha256")
            digest = hashlib.sha256(data).hexdigest()
            if expected and digest != expected:
                raise SystemExit(
                    f"ERRO: {module}/{key} decodificado nao bate com o "
                    f"SHA-256 do manifesto ({digest} != {expected}). "
                    "Arquivo vendorizado corrompido; nao compilar.")
            seen_binaries.add(key)
            target = out / original
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        else:
            target = out / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(path, target)
    # Files identical across modules (e.g. the GX trio CJK fonts) are
    # stored once under vendor/shared/ and copied into each tree here.
    for rel, info in entry.get("shared_files", {}).items():
        shared = VENDOR / info["shared_path"]
        if not shared.is_file():
            raise SystemExit(f"ERRO: {module}/{rel}: arquivo compartilhado "
                             f"vendor/{info['shared_path']} ausente.")
        data = base64.b64decode(shared.read_bytes())
        if hashlib.sha256(data).hexdigest() != info["sha256"]:
            raise SystemExit(f"ERRO: {module}/{rel}: SHA-256 do arquivo "
                             "compartilhado nao bate com o manifesto.")
        target = out / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
    # Large encoded payloads are split into <name>.xz.b64.partNN by
    # vendor_import.py (push-channel size limit); concatenate in order.
    for key in sorted(set(binaries) - seen_binaries):
        for suffix in (".xz.b64", ".b64"):
            parts = sorted((src / key).parent.glob(
                Path(key).name + suffix + ".part*"))
            if not parts:
                continue
            packed = base64.b64decode(
                b"".join(part.read_bytes() for part in parts))
            data = (lzma.decompress(packed)
                    if suffix == ".xz.b64" else packed)
            expected = binaries[key].get("sha256")
            if expected and hashlib.sha256(data).hexdigest() != expected:
                raise SystemExit(
                    f"ERRO: {module}/{key} (partes) nao bate com o "
                    "SHA-256 do manifesto. Arquivo vendorizado "
                    "corrompido; nao compilar.")
            target = out / key
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
            seen_binaries.add(key)
            break
    missing = set(binaries) - seen_binaries
    if missing:
        raise SystemExit(
            f"ERRO: {module}: arquivos binarios do manifesto ausentes em "
            f"vendor/: {', '.join(sorted(missing))}")
    return out


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module", nargs="?", help="modulo vendorizado")
    parser.add_argument("--all", action="store_true",
                        help="materializar todos os modulos")
    parser.add_argument("--list", action="store_true",
                        help="listar modulos vendorizados e sair")
    parser.add_argument("--out", type=Path, default=ROOT / "build/vendor",
                        help="diretorio de saida (padrao build/vendor)")
    args = parser.parse_args(argv)
    manifest = load_manifest()
    if args.list:
        for name, entry in sorted(manifest["modules"].items()):
            print(f"{name}: {entry['upstream']} @ {entry['ref'][:12]} "
                  f"({entry['license']}, {entry['files']} arquivos, "
                  f"{entry['bytes'] / 1048576:.1f} MiB de fonte)")
        return 0
    if args.all:
        for name in sorted(manifest["modules"]):
            materialize(name, args.out / name, manifest)
            print(f"OK {name} -> {args.out / name}")
        return 0
    if not args.module:
        parser.error("informe um modulo, --all ou --list")
    materialize(args.module, args.out, manifest)
    print(f"OK {args.module} -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
