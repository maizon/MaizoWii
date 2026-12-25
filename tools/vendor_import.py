#!/usr/bin/env python3
"""Maintainer tool: import a pinned upstream checkout into vendor/.

The MaizoWii repository carries the SOURCE of every bundled module
(Maicon, 2026-12-25: "todos morem na minha repo"; no downloaded DOLs).
Text files are copied verbatim; binary files are stored base64-encoded
(<name>.b64) because this project's GitHub push channel is UTF-8 only.
tools/vendor_materialize.py reverses the encoding with SHA-256 checks
against vendor/MANIFEST.json, which this tool maintains.

This tool is for the maintainer updating a pin; building never runs it
and never touches the network.

Example:
  git clone https://github.com/dborth/snes9xgx /tmp/snes9xgx
  git -C /tmp/snes9xgx checkout <ref>
  python3 tools/vendor_import.py snes9xgx /tmp/snes9xgx \
      --upstream dborth/snes9xgx --ref <ref> --license GPL-3.0
"""
from __future__ import annotations
import argparse
import base64
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor"
MANIFEST = VENDOR / "MANIFEST.json"

# Files that are never source: VCS metadata, IDE state, build outputs and
# ready-made executables.  In particular a vendored tree must not smuggle
# a prebuilt DOL/ELF in as "source" (no-downloaded-DOL directive).
PRUNE_SUFFIXES = {".ncb", ".aps", ".opt", ".suo", ".user", ".sdf",
                  ".dol", ".o", ".pyc"}
# ehcmodule.elf is not a ready-made app: it is the IOS USB module blob
# upstream embeds into the binary at build time, with no source in the
# tree.  It stays (base64) as a documented binary-only input.
KEEP_ELF = {"ehcmodule.elf"}
PRUNE_NAMES = {".DS_Store", "Thumbs.db", ".gitignore", ".gitattributes",
               ".gitmodules"}
PRUNE_DIRS = {".git", ".github", "__pycache__", ".vs"}
# Windows host tools shipped inside some upstream trees; the Wii build
# never uses them and they are large opaque binaries.
PRUNE_PATHS = {"gettext-bin"}


def tracked_files(checkout: Path) -> list[Path]:
    out = subprocess.check_output(
        ["git", "-C", str(checkout), "ls-files", "-z"])
    return [Path(p.decode()) for p in out.split(b"\0") if p]


def is_text(data: bytes) -> bool:
    try:
        data.decode("utf-8")
        return True
    except UnicodeDecodeError:
        return False


def import_module(module: str, checkout: Path, upstream: str, ref: str,
                  license_name: str, shared: dict[str, str]) -> dict:
    dest = VENDOR / module
    if dest.exists():
        shutil.rmtree(dest)
    dest.mkdir(parents=True)
    binaries: dict[str, dict] = {}
    shared_files: dict[str, dict] = {}
    files = 0
    total = 0
    pruned: list[str] = []
    for rel in tracked_files(checkout):
        if (any(part in PRUNE_DIRS or part in PRUNE_PATHS
                for part in rel.parts)
                or rel.name in PRUNE_NAMES
                or rel.suffix.lower() in PRUNE_SUFFIXES
                or (rel.suffix.lower() == ".elf"
                    and rel.name not in KEEP_ELF)):
            pruned.append(rel.as_posix())
            continue
        source = checkout / rel
        if source.is_symlink() or not source.is_file():
            pruned.append(rel.as_posix() + " (symlink/ausente)")
            continue
        data = source.read_bytes()
        files += 1
        total += len(data)
        if rel.as_posix() in shared:
            shared_files[rel.as_posix()] = {
                "shared_path": shared[rel.as_posix()],
                "sha256": hashlib.sha256(data).hexdigest(),
                "bytes": len(data),
            }
            continue
        if is_text(data):
            target = dest / rel
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(data)
        else:
            target = dest / (rel.as_posix() + ".b64")
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(base64.encodebytes(data))
            binaries[rel.as_posix()] = {
                "sha256": hashlib.sha256(data).hexdigest(),
                "bytes": len(data),
            }
    (dest / "VENDOR_PROVENANCE.md").write_text(
        f"# {module} — fonte vendorizada\n\n"
        f"- Upstream: https://github.com/{upstream}\n"
        f"- Ref pinada: `{ref}`\n"
        f"- Licenca: {license_name} (texto no proprio tree, quando o "
        "upstream o inclui; ver THIRD_PARTY.md)\n"
        "- Arquivos de texto: copia fiel do upstream.\n"
        "- Arquivos binarios: guardados como `<nome>.b64` (base64) porque "
        "o canal de push deste projeto so aceita UTF-8; "
        "`tools/vendor_materialize.py` decodifica e confere o SHA-256 "
        "contra `vendor/MANIFEST.json`.\n"
        "- Adaptacoes MAIZO (HID etc.) NAO sao aplicadas aqui: sao "
        "aplicadas na hora de compilar por `tools/patch_upstreams.py` / "
        "`tools/patch_yawm.py` sobre a copia materializada.\n"
        f"- Arquivos podados na importacao (metadados de IDE/VCS, "
        f"executaveis prontos, ferramentas Windows): {len(pruned)}\n",
        encoding="utf-8")
    return {
        "path": module,
        "upstream": upstream,
        "ref": ref,
        "license": license_name,
        "files": files,
        "bytes": total,
        "binary_files": binaries,
        "shared_files": shared_files,
        "pruned": pruned,
    }


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module")
    parser.add_argument("checkout", type=Path)
    parser.add_argument("--upstream", required=True)
    parser.add_argument("--ref", required=True)
    parser.add_argument("--license", required=True)
    parser.add_argument("--shared", action="append", default=[],
                        metavar="RELPATH=SHARED_B64_PATH",
                        help="arquivo identico guardado uma vez em "
                             "vendor/shared (repetivel)")
    args = parser.parse_args(argv)
    shared = dict(item.split("=", 1) for item in args.shared)
    manifest = {"modules": {}}
    if MANIFEST.is_file():
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    entry = import_module(args.module, args.checkout, args.upstream,
                          args.ref, args.license, shared)
    manifest["modules"][args.module] = entry
    MANIFEST.write_text(json.dumps(manifest, indent=1, ensure_ascii=False)
                        + "\n", encoding="utf-8")
    print(f"{args.module}: {entry['files']} arquivos, "
          f"{entry['bytes'] / 1048576:.1f} MiB, "
          f"{len(entry['binary_files'])} binarios .b64, "
          f"{len(entry['shared_files'])} compartilhados, "
          f"{len(entry['pruned'])} podados")
    return 0


if __name__ == "__main__":
    sys.exit(main())
