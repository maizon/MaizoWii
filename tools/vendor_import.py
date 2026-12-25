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
import io
import json
import lzma
import re
import zipfile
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
            # Large binary inputs (WiiMC engine archives) are xz-compressed
            # before base64: ~4x smaller in the repo and in push batches.
            # vendor_materialize.py reverses it and checks the SHA-256 of
            # the ORIGINAL bytes recorded here.
            if len(data) > 512 * 1024:
                packed = lzma.compress(
                    data, preset=9 | lzma.PRESET_EXTREME)
                target = dest / (rel.as_posix() + ".xz.b64")
                encoding = "xz+b64"
            else:
                packed = data
                target = dest / (rel.as_posix() + ".b64")
                encoding = "b64"
            target.parent.mkdir(parents=True, exist_ok=True)
            encoded = base64.encodebytes(packed)
            if len(encoded) > 3_500_000:
                # Push channel rejects large snapshots (HTTP 413):
                # split the encoded payload into numbered parts that
                # vendor_materialize.py concatenates in order.
                for index in range(0, len(encoded), 3_500_000):
                    part = target.with_name(
                        target.name + f".part{index // 3_500_000 + 1:02d}")
                    part.write_bytes(encoded[index:index + 3_500_000])
            else:
                target.write_bytes(encoded)
            binaries[rel.as_posix()] = {
                "sha256": hashlib.sha256(data).hexdigest(),
                "bytes": len(data),
                "encoding": encoding,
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


# --- WiiMC surgical prune (Maicon approved processing the tree,
# 2026-12-25: "Aprovo processar o WiiMC e vendorizar a poda") ----------
# The pinned WiiMC-SSLC tree is 7,590 files / ~124 MiB.  What the
# adapted build actually uses is far smaller: the GUI source, the
# MPlayer headers the GUI includes, the five ORIGINAL codec archives
# (byte-for-byte, verified by tools/verify_wiimc_engine.py -- the
# MPlayer/FFmpeg .c sources are not recompiled, a modern rebuild broke
# playback on real hardware), and the ABI-paired historical
# portlibs/libogc subset the GUI links against.  Everything else
# (FFmpeg/MPlayer sources, DOCS, tests, WADs, sample media, SDL and
# wiirrlicht, GameCube libs, host tools) is pruned and documented in
# the provenance file.  Corresponding source for the pruned parts
# remains at the pinned upstream ref recorded in the manifest.
WIIMC_ENGINE = [
    "source/mplayer/libmplayerwii.a",
    "source/mplayer/ffmpeg/libavformat/libavformat.a",
    "source/mplayer/ffmpeg/libavcodec/libavcodec.a",
    "source/mplayer/ffmpeg/libswscale/libswscale.a",
    "source/mplayer/ffmpeg/libavutil/libavutil.a",
]
WIIMC_LIBOGC_LIBS = {
    "libogc.a", "libwiiuse.a", "libbte.a", "libfat.a", "libtinysmb.a",
    "libntfs.a", "libext2fs.a", "libdi.a", "libiso9660.a",
    "libaesnd.a", "libasnd.a", "libmad.a",
}
WIIMC_PORTLIBS = {
    "libjpeg.a", "libpng.a", "libz.a", "libiconv.a", "libcharset.a",
    "libfreetype.a", "libmxml.a", "libexif.a", "libfribidi.a",
    "libvorbisidec.a",
}


def _wiimc_header_closure(checkout: Path) -> list[Path]:
    """MPlayer headers transitively included by the GUI sources."""
    gui = [p for p in (checkout / "source").rglob("*")
           if p.is_file() and "mplayer" not in p.relative_to(checkout).parts
           and p.suffix in (".c", ".cpp", ".h")]
    seen, stack = set(), list(gui)
    while stack:
        cur = stack.pop()
        if cur in seen:
            continue
        seen.add(cur)
        text = cur.read_bytes().decode("latin-1", errors="ignore")
        for inc in re.findall(r'#include\s*[<"]([^>"]+)[>"]', text):
            for base in (cur.parent, checkout / "source",
                         checkout / "source/mplayer"):
                cand = (base / inc)
                if cand.is_file():
                    if cand.resolve() not in seen:
                        stack.append(cand.resolve())
                    break
    return sorted(p.relative_to(checkout) for p in seen
                  if "mplayer" in p.relative_to(checkout).parts)


def stage_wiimc_prune(checkout: Path, stage: Path) -> list[str]:
    """Copy only the build inputs of WiiMC into `stage`; return notes."""
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    kept = []

    def keep(rel: Path):
        src = checkout / rel
        dst = stage / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        kept.append(rel.as_posix())

    for rel in ("LICENSE", "README.md", "Makefile",
                "build/wiimc.spec", "build/wiimc.ld"):
        keep(Path(rel))
    for path in sorted((checkout / "apps/WiiMC").iterdir()):
        if path.is_file():
            keep(path.relative_to(checkout))
    # GUI source tree (everything under source/ except mplayer/).
    for path in sorted((checkout / "source").rglob("*")):
        if path.is_file() and "mplayer" not in \
                path.relative_to(checkout).parts:
            keep(path.relative_to(checkout))
    # MPlayer headers the GUI includes + the original codec archives.
    for rel in _wiimc_header_closure(checkout):
        keep(rel)
    for rel in WIIMC_ENGINE:
        keep(Path(rel))
    # Files tools/patch_upstreams.py patch_wiimc() rewrites.  The
    # MPlayer/FFmpeg ones are not recompiled (original archives are
    # retained), but the adapter must apply cleanly on the pruned
    # tree exactly as on the full upstream tree.
    for rel in (
            "source/mplayer/Makefile", "source/mplayer/config.mak",
            "source/mplayer/mplayer.c", "source/mplayer/mp_msg.c",
            "source/mplayer/libass/ass_parse.c",
            "source/mplayer/libass/ass_render.c",
            "source/mplayer/libass/ass_font.c",
            "source/mplayer/stream/realrtsp/rmff.c",
            "source/mplayer/stream/cache2.c",
            "source/mplayer/ffmpeg/libavformat/network.h",
            "source/mplayer/ffmpeg/libavutil/ppc/paired.h",
            "source/mplayer/ffmpeg/libavcodec/binkdsp.c",
            "source/mplayer/ffmpeg/libavcodec/h264pred.c",
            "source/mplayer/ffmpeg/libavcodec/fft.c",
            "source/mplayer/ffmpeg/libavcodec/rdft.c",
            "source/mplayer/ffmpeg/libavcodec/vc1dsp.c",
            "source/mplayer/libmpcodecs/vf_scale.c",
            "source/mplayer/libmpcodecs/vf_screenshot.c",
            "source/mplayer/sub/spudec.c",
            "source/mplayer/sub/sub.c",
            "source/mplayer/libdvdnav/dvdnav_internal.h",
            "source/mplayer/loader/qtx/qtxsdk/components.h",
            "source/mplayer/libmpdemux/demux_film.c",
            "source/mplayer/osdep/gx_supp.c",
            "source/mplayer/osdep/ave-rvl.c"):
        keep(Path(rel))
    keep(Path("source/mplayer/LICENSE"))
    keep(Path("source/mplayer/Copyright"))
    # ABI-paired historical deps, pruned from the upstream zip:
    # headers + only the Wii libraries the GUI links.
    outer = zipfile.ZipFile(
        checkout / "other/WiiMC_portlibs_libogc.zip")
    notes = []
    for inner_name, libdir, wanted in (
            ("libogc.zip", "libogc/lib/wii/", WIIMC_LIBOGC_LIBS),
            ("portlibs.zip", "portlibs/ppc/lib/", WIIMC_PORTLIBS)):
        inner = zipfile.ZipFile(io.BytesIO(outer.read(inner_name)))
        for info in inner.infolist():
            name = info.filename
            if name.endswith("/"):
                continue
            is_header = "/include/" in name and \
                "/include/SDL/" not in name and \
                "/include/wiirrlicht/" not in name
            is_lib = name.startswith(libdir) and \
                Path(name).name in wanted
            if not (is_header or is_lib):
                continue
            dst = stage / "deps" / name
            dst.parent.mkdir(parents=True, exist_ok=True)
            dst.write_bytes(inner.read(name))
            kept.append("deps/" + name)
        notes.append(f"{inner_name}: headers + {len(wanted)} libs")
    return notes


# --- MaizoGameCube (Maicon approved processing it, 2026-12-25:
# "Aprovo processar o MaizoGameCube e vendorizar no MaizoWii") --------
# The MaizoGameCube source is two trees: Maicon's overlay
# (maizon/MaizoNintendont: src/ + tools/ integrate scripts + assets,
# applied over the loader at build time) and the pinned upstream
# kernel/loader it patches (FIX94/Nintendont @ c683db3, GPL-2.0).
# Both live under vendor/MaizoGameCube/{overlay,upstream}/ so
# tools/build_all.py compiles the whole engine offline.  The Lucide
# and pad-prompt PNGs the overlay rasterizes with cairosvg in its CI
# are pre-rendered once by the maintainer into overlay/assets/
# generated/ (SVG sources stay in overlay/assets/icons/), so the
# offline build needs no cairosvg.  Pruned: overlay .github (its
# inline base-UI step lives in tools/maizogamecube_base_patch.py),
# upstream controllerconfigs (already vendored as
# vendor/nintendont-controllers), the ready-made loader.dol and
# HID_Test.dol, and the prebuilt bin2h host binaries (main.c source
# kept; build_all.py compiles it with the host cc).
MGC_KERNEL_REF = "c683db301c941a64e6fe5cef6ac079bd1a726074"
MGC_UPSTREAM_KEEP = (
    "Makefile", "Build.sh", "README.md", "NEWS.md",
    "loader", "kernel", "kernelboot", "resetstub", "codehandler",
    "multidol", "fatfs", "common", "nintendont",
)
MGC_UPSTREAM_DROP = {
    "loader/loader.dol", "kernel/bin2h/bin2h", "kernel/bin2h/bin2h.exe",
}


def stage_maizogamecube(overlay: Path, upstream: Path, icons: Path,
                        stage: Path) -> list[str]:
    """Copy overlay + pinned kernel + generated icons into `stage`."""
    if stage.exists():
        shutil.rmtree(stage)
    stage.mkdir(parents=True)
    notes = []
    for rel in tracked_files(overlay):
        if rel.parts[0] == ".github":
            continue
        dst = stage / "overlay" / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(overlay / rel, dst)
    generated = stage / "overlay/assets/generated"
    generated.mkdir(parents=True, exist_ok=True)
    icon_count = 0
    for png in sorted(icons.glob("*.png")):
        shutil.copy2(png, generated / png.name)
        icon_count += 1
    if icon_count != 29:
        raise SystemExit(
            f"ERRO: esperados 29 icones PNG gerados, achei {icon_count} "
            f"em {icons} (generate_assets_v07.py + "
            "generate_pad_icons_v08.py do overlay).")
    notes.append(f"overlay maizon/MaizoNintendont + {icon_count} icones "
                 "PNG pre-renderizados (cairosvg, uma vez)")
    for rel in tracked_files(upstream):
        if rel.parts[0] not in MGC_UPSTREAM_KEEP:
            continue
        if rel.as_posix() in MGC_UPSTREAM_DROP:
            continue
        dst = stage / "upstream" / rel
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(upstream / rel, dst)
    notes.append(f"kernel/loader FIX94/Nintendont @ {MGC_KERNEL_REF[:12]} "
                 "podado (sem controllerconfigs, sem DOL pronto, "
                 "sem bin2h precompilado)")
    return notes


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("module")
    parser.add_argument("checkout", type=Path)
    parser.add_argument("--upstream", required=True)
    parser.add_argument("--ref", required=True)
    parser.add_argument("--license", required=True)
    parser.add_argument("--wiimc-prune", action="store_true",
                        help="poda cirurgica do WiiMC (GUI + headers + "
                             "arquivos .a originais + deps historicas "
                             "podadas) em vez da arvore inteira")
    parser.add_argument("--mgc-upstream", type=Path, default=None,
                        help="checkout FIX94/Nintendont pinado "
                             "(MaizoGameCube: kernel/loader upstream)")
    parser.add_argument("--mgc-icons", type=Path, default=None,
                        help="diretorio com os 29 PNGs gerados pelos "
                             "scripts do overlay (cairosvg, mantenedor)")
    parser.add_argument("--shared", action="append", default=[],
                        metavar="RELPATH=SHARED_B64_PATH",
                        help="arquivo identico guardado uma vez em "
                             "vendor/shared (repetivel)")
    args = parser.parse_args(argv)
    shared = dict(item.split("=", 1) for item in args.shared)
    manifest = {"modules": {}}
    if MANIFEST.is_file():
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    checkout = args.checkout
    prune_notes = []
    if args.mgc_upstream is not None:
        if args.mgc_icons is None:
            parser.error("--mgc-upstream exige --mgc-icons")
        import tempfile
        stage = Path(tempfile.mkdtemp(prefix="mgc-stage-"))
        prune_notes = stage_maizogamecube(
            checkout, args.mgc_upstream, args.mgc_icons, stage)
        subprocess.check_call(["git", "init", "-q", str(stage)])
        subprocess.check_call(["git", "-C", str(stage), "add", "-A"])
        checkout = stage
    if args.wiimc_prune:
        import tempfile
        stage = Path(tempfile.mkdtemp(prefix="wiimc-prune-"))
        prune_notes = stage_wiimc_prune(checkout, stage)
        # import_module enumerates via git ls-files; stage is not a
        # checkout, so give it a throwaway index of exactly the prune.
        subprocess.check_call(["git", "init", "-q", str(stage)])
        subprocess.check_call(["git", "-C", str(stage), "add", "-A"])
        checkout = stage
    entry = import_module(args.module, checkout, args.upstream,
                          args.ref, args.license, shared)
    if prune_notes and args.mgc_upstream is not None:
        entry["kernel_upstream"] = "FIX94/Nintendont"
        entry["kernel_ref"] = MGC_KERNEL_REF
        entry["prune"] = (
            "MaizoGameCube aprovado pelo Maicon em 2026-12-25 "
            "(\"Aprovo processar o MaizoGameCube e vendorizar no "
            "MaizoWii\"): overlay do Maicon + kernel/loader upstream "
            "pinado (" + "; ".join(prune_notes) + "). O passo inline "
            "de UI base do workflow do overlay vive em "
            "tools/maizogamecube_base_patch.py; a receita completa de "
            "build offline esta em tools/build_all.py "
            "(build_maizogamecube).")
        prov = VENDOR / args.module / "VENDOR_PROVENANCE.md"
        prov.write_text(prov.read_text(encoding="utf-8")
                        + "\n" + entry["prune"] + "\n"
                        + f"- Kernel upstream: FIX94/Nintendont @ "
                          f"`{MGC_KERNEL_REF}` (GPL-2.0), em upstream/.\n"
                        + "- Overlay: maizon/MaizoNintendont @ "
                          f"`{args.ref}`, em overlay/.\n",
                        encoding="utf-8")
    elif prune_notes:
        entry["prune"] = (
            "Poda cirurgica aprovada pelo Maicon em 2026-12-25: GUI + "
            "headers do MPlayer incluidos pela GUI + 5 arquivos .a "
            "originais do motor (byte a byte) + deps historicas "
            "portlibs/libogc podadas (" + "; ".join(prune_notes) +
            "). Fontes FFmpeg/MPlayer, DOCS, testes, WADs, midia de "
            "exemplo, SDL/wiirrlicht e libs de GameCube fora da poda; "
            "fonte correspondente completa no upstream pinado.")
        prov = VENDOR / args.module / "VENDOR_PROVENANCE.md"
        prov.write_text(prov.read_text(encoding="utf-8")
                        + "\n" + entry["prune"] + "\n",
                        encoding="utf-8")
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
