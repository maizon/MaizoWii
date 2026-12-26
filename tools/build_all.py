#!/usr/bin/env python3
"""Compile EVERYTHING from the source that lives in this repository.

Maicon's directive (2026-12-25): all modules live in the MaizoWii repo
and nothing is downloaded at build time -- no official DOLs, no cloned
upstreams, no release archives.  The only external prerequisite is the
devkitPPC toolchain itself (compiler + libogc), which is far too large
to vendor; install it once from devkitPro and everything else builds
offline from vendor/.

  python3 tools/build_all.py              # frontend + modules + package
  python3 tools/build_all.py --only frontend
  python3 tools/build_all.py --only snes9xgx,fceugx
  python3 tools/build_all.py --list

Outputs: boot.dol (frontend), build/modules/apps/<modulo>/boot.dol,
dist/ (ALL-IN-ONE via tools/package_all.py, when every module exists).
"""
from __future__ import annotations
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import vendor_materialize  # noqa: E402

BUILD = ROOT / "build"
MODULES_OUT = BUILD / "modules"

# Per-module build recipes (2026-12-25 standardization): each
# vendored module has its own Makefile structure and its own DOL
# name/path; the recipe declares both explicitly and every module
# lands uniformly at build/modules/apps/<module>/boot.dol.
# Nothing is cloned or downloaded: recipes run against vendor/.
MODULE_RECIPES = {
    "snes9xgx": {
        "commands": [["make", "-f", "Makefile.wii", "-j2"]],
        "dol": ["executables/snes9xgx-wii.dol", "boot.dol"],
        "deps": ["libsmb2"],
    },
    "fceugx": {
        "commands": [["make", "-f", "Makefile.wii", "-j2"]],
        "dol": ["executables/fceugx-wii.dol", "boot.dol"],
        "deps": ["libsmb2"],
    },
    "vbagx": {
        "commands": [["make", "-f", "Makefile.wii", "-j2"]],
        "dol": ["executables/vbagx-wii.dol", "boot.dol"],
        "deps": ["libsmb2"],
    },
    "usbloader_gx": {
        "commands": [["make", "release", "-j2"]],
        "dol": ["boot.dol"],
        "deps": [],
    },
    "WiiSXRX": {
        "commands": [["make", "-C", "Gamecube", "-f", "Makefile_Wii",
                      "-j2"]],
        "dol": ["Gamecube/WiiSXRX.dol", "boot.dol"],
        "deps": ["wiisxrx-libs"],
    },
    "WiiSX": {
        "commands": [["cmake", "-S", ".", "-B", "build_wii",
                      "-DCMAKE_BUILD_TYPE=None",
                      "-DWIISX_TARGET=NintendoWii",
                      "-DGPU_PLUGIN=Peops"],
                     ["cmake", "--build", "build_wii", "-j2"]],
        "dol": ["build_wii/WiiSX.dol", "boot.dol"],
        "deps": [],
    },
    # WiiMC/yawm/MaizoGameCube/brainslug have dedicated builders
    # below; their output path is the same uniform boot.dol.
}
MODULE_BUILD = {name: r["commands"]
                for name, r in MODULE_RECIPES.items()}
ALL_TARGETS = ["frontend", "forwarder", *MODULE_BUILD, "WiiMC", "yawm",
               "MaizoGameCube", "brainslug", "package"]


def run(cmd, cwd=ROOT, env=None):
    print("+", " ".join(cmd), f"(em {cwd})", flush=True)
    result = subprocess.run(cmd, cwd=cwd, env=env,
                            stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True,
                            errors="replace")
    sys.stdout.write(result.stdout)
    sys.stdout.flush()
    if result.returncode != 0:
        # Surface error lines as GitHub annotations: job logs need
        # admin rights, annotations are readable. Keep the payload
        # strictly alphanumeric-ish; richer text gets rejected.
        import re as _re
        lines = [ln for ln in result.stdout.splitlines()
                 if _re.search(r"error|Error|undefined|No such|"
                               r"cannot|failed", ln)]
        if not lines:
            lines = result.stdout.splitlines()[-10:]
        for ln in lines[-8:]:
            clean = _re.sub(r"[^A-Za-z0-9 _.:/-]", " ", ln)[:400]
            print(f"::error title=build_all failure::{clean}",
                  flush=True)
        raise SystemExit(
            f"ERRO: comando falhou ({result.returncode}): "
            f"{' '.join(cmd)}\nVeja a saida acima; nada foi baixado "
            "como reserva.")
    return result


def toolchain_env() -> dict:
    env = dict(os.environ)
    devkitpro = Path(env.get("DEVKITPRO", "/opt/devkitpro"))
    devkitppc = Path(env.get("DEVKITPPC", devkitpro / "devkitPPC"))
    if not (devkitppc / "bin").is_dir():
        raise SystemExit(
            "ERRO: toolchain devkitPPC nao encontrada em "
            f"{devkitppc}.\nEla e o unico pre-requisito externo (grande "
            "demais para morar no repo): instale o devkitPro uma vez "
            "(https://devkitpro.org/wiki/Getting_Started) ou defina "
            "DEVKITPRO/DEVKITPPC. Todo o resto compila offline da "
            "fonte vendorizada.")
    env["DEVKITPRO"] = str(devkitpro)
    env["DEVKITPPC"] = str(devkitppc)
    env["PATH"] = str(devkitppc / "bin") + os.pathsep + env.get("PATH", "")
    return env


def install_wii_curl(env):
    """Frontend HTTPS libs from vendored portlib packages (offline)."""
    devkitpro = Path(env["DEVKITPRO"])
    if (devkitpro / "portlibs/wii/lib/libcurl.a").is_file():
        return
    packages = json.loads(
        (ROOT / "vendor/wii-curl/PACKAGES.json").read_text())
    for archive, info in packages.items():
        encoded = ROOT / "vendor/wii-curl" / (archive + ".b64")
        data = base64.b64decode(encoded.read_bytes())
        if hashlib.sha256(data).hexdigest() != info["sha256"]:
            raise SystemExit(f"ERRO: vendor/wii-curl/{archive} corrompido "
                             "(SHA-256 nao bate).")
        tmp = BUILD / archive
        tmp.parent.mkdir(parents=True, exist_ok=True)
        tmp.write_bytes(data)
        with tarfile.open(tmp) as tar:
            for member in tar.getmembers():
                if member.name.startswith("opt/devkitpro/"):
                    member.name = member.name[len("opt/devkitpro/"):]
                    tar.extract(member, devkitpro)
        tmp.unlink()
    print("wii-curl/mbedtls/libwiisocket instalados de vendor/wii-curl")


def materialize(module: str) -> Path:
    manifest = vendor_materialize.load_manifest()
    out = BUILD / "vendor" / module
    vendor_materialize.materialize(module, out, manifest)
    return out


def build_frontend(env):
    install_wii_curl(env)
    run(["make", "-j2"], env=env)


def build_forwarder(env):
    run(["make", "-C", "forwarder", "-j2"], env=env)


def install_libsmb2(env):
    src = materialize("libsmb2")
    run(["make", "-f", "Makefile.platform", "wii_install"], cwd=src,
        env=env)


def install_wiisxrx_libs(env):
    devkitpro = Path(env["DEVKITPRO"])
    for module in ("libwupc", "libwiidrc"):
        src = materialize(module)
        if module != "libwupc" and (src / "Makefile").is_file():
            (src / "lib").mkdir(parents=True, exist_ok=True)
            run(["make", "-j2"], cwd=src, env=env)
        for root in (devkitpro / "portlibs/wii",
                     devkitpro / "portlibs/ppc"):
            (root / "include").mkdir(parents=True, exist_ok=True)
            (root / "lib").mkdir(parents=True, exist_ok=True)
            if (src / "include").is_dir():
                shutil.copytree(src / "include", root / "include",
                                dirs_exist_ok=True)
            for lib in (src / "lib").glob("*.a"):
                shutil.copy2(lib, root / "lib" / lib.name)


def build_module(name: str, env):
    print(f"::notice title=build_all start::{name}", flush=True)
    recipe = MODULE_RECIPES[name]
    for dep in recipe["deps"]:
        if dep == "libsmb2":
            install_libsmb2(env)
        elif dep == "wiisxrx-libs":
            install_wiisxrx_libs(env)
    src = materialize(name)
    run([sys.executable, str(ROOT / "tools/patch_upstreams.py"),
         name, str(src)], env=env)
    for cmd in recipe["commands"]:
        run(cmd, cwd=src, env=env)
    candidates = recipe["dol"]
    dol = next((src / c for c in candidates if (src / c).is_file()),
               None)
    if dol is None:
        found = [str(p.relative_to(src)) for p in src.rglob("*.dol")]
        raise SystemExit(f"ERRO: {name} compilou mas nenhum DOL "
                         f"esperado ({candidates}); "
                         f"encontrados: {found}")
    dest = MODULES_OUT / "apps" / name
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(dol, dest / "boot.dol")
    print(f"OK {name} -> {dest / 'boot.dol'}")


def build_wiimc(env):
    """WiiMC adaptado da poda vendorizada (vendor/WiiMC).

    GUI/input recompilados com HID contra os arquivos .a ORIGINAIS do
    motor (byte a byte; tools/verify_wiimc_engine.py confere antes e
    depois) e as deps historicas ABI-pareadas podadas em deps/ --
    libogc moderno + motor antigo deu tela preta no Wii real.  As deps
    ficam num prefixo privado da arvore materializada (variaveis de
    make LIBOGC_INC/LIBOGC_LIB/PORTLIBS), sem tocar na toolchain.
    """
    src = materialize("WiiMC")
    run([sys.executable, str(ROOT / "tools/verify_wiimc_engine.py"),
         str(src)], env=env)
    run([sys.executable, str(ROOT / "tools/patch_upstreams.py"),
         "WiiMC", str(src)], env=env)
    # EHC object: upstream carries only the compiled backup.
    ehc_bak = src / "source/utils/ehcmodule.elf.o_BAK"
    if not ehc_bak.is_file():
        raise SystemExit("ERRO: WiiMC sem ehcmodule.elf.o_BAK na poda "
                         "vendorizada; nao fabricar modulo USB.")
    shutil.copy2(ehc_bak, src / "source/utils/ehcmodule.elf.o")
    deps = src / "deps"
    # 2010 libogc header vs modern newlib nanosleep (same fix as CI).
    ogcsys = deps / "libogc/include/ogcsys.h"
    text = ogcsys.read_text(encoding="latin-1")
    obsolete = "int nanosleep(struct timespec *tb);"
    if text.count(obsolete) == 1:
        ogcsys.write_text(text.replace(
            obsolete, "/* libc provides POSIX nanosleep() */"),
            encoding="latin-1")
    # ft2build.h expects <freetype/config/ftheader.h>; the historical
    # portlibs install it under freetype2/freetype/.
    freetype_link = deps / "portlibs/ppc/include/freetype"
    if not freetype_link.exists():
        freetype_link.symlink_to("freetype2/freetype")
    for dol in (src / "wiimc.dol", src / "wiimc.elf",
                src / "build/wiimc.dol", src / "build/wiimc.elf"):
        dol.unlink(missing_ok=True)
    run(["make", "-j2",
         f"LIBOGC_INC={deps}/libogc/include",
         f"LIBOGC_LIB={deps}/libogc/lib/wii",
         f"PORTLIBS={deps}/portlibs/ppc"], cwd=src, env=env)
    run([sys.executable, str(ROOT / "tools/verify_wiimc_engine.py"),
         str(src)], env=env)
    dol = next((c for c in (src / "wiimc.dol", src / "build/wiimc.dol")
                if c.is_file()), None)
    if dol is None:
        raise SystemExit("ERRO: WiiMC compilou mas wiimc.dol nao foi "
                         "gerado; nada foi baixado como reserva.")
    dest = MODULES_OUT / "apps/WiiMC"
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(dol, dest / "boot.dol")
    for asset in ("meta.xml", "icon.png"):
        asset_src = src / "apps/WiiMC" / asset
        if asset_src.is_file():
            shutil.copy2(asset_src, dest / asset)
    print(f"OK WiiMC -> {dest / 'boot.dol'}")


def build_yawm(env):
    src = materialize("yawm")
    run([sys.executable, str(ROOT / "tools/patch_yawm.py"), str(src)],
        env=env)
    try:
        run(["make", "-j2"], cwd=src, env=env)
    except SystemExit:
        for mp in sorted(src.rglob("*.map")):
            lines = [ln for ln in mp.read_text(errors="replace")
                     .splitlines()
                     if any(k in ln for k in
                            (".sdata", ".sbss", "maizo_sda",
                             "__ppc_excpt", "s_firstThread"))]
            esc = ("\n".join(lines[-30:]).encode("ascii", "replace")
                   .decode().replace("%", "%25").replace("\n", "%0A"))
            print(f"::error title=yawm map {mp.name}::{esc}")
        raise
    dest = MODULES_OUT / "apps/maizo-installer"
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src / "boot.dol", dest / "boot.dol")
    print(f"OK yawm -> {dest / 'boot.dol'}")


# Overlay recipe, in the exact order of maizon/MaizoNintendont's CI
# (maizo-build.yml @ 35a6a0b), tests interleaved where the workflow
# runs them.  Differences, all offline: the base UI step is
# tools/maizogamecube_base_patch.py, the cairosvg icon rasterization
# is replaced by the pre-rendered PNGs vendored in
# overlay/assets/generated/, and "make forced" runs with the local
# toolchain instead of the historical docker image (devkitppc
# 20210619 in that CI; kernel also needs devkitARM).
MGC_OVERLAY_STEPS = [
    ["tools/generate_assets.py", "source/loader/data"],
    ["tools/enhance_ui.py", "source/loader/source/menu.c"],
    ["tools/integrate_v05.py", "source"],
    ["tools/integrate_v06.py", "source"],
    ["tools/fix_controls_v061.py", "source"],
    # icons: vendored PNGs copied by build_maizogamecube()
    ["tools/integrate_v07.py", "source"],
    ["tools/integrate_v07_cheats.py", "source"],
    ["tools/test_cheat_txt_runtime.py"],
    ["tools/test_offline_cheat_import.py"],
    ["tools/integrate_v07_return.py", "source"],
    ["tools/test_return_v07.py", "source"],
    ["tools/test_return_dol_header.py"],
    ["tools/test_select_exit_runtime.py"],
    ["tools/integrate_v07_session.py", "source"],
    ["tools/test_session_v07.py", "source"],
    ["tools/integrate_v08_hid.py", "source"],
    ["tools/test_hid_v08.py", "source"],
    ["tools/integrate_v08_visual.py", "source"],
    ["tools/test_visual_v08.py", "source"],
    ["tools/integrate_v08_icons.py", "source"],
    ["tools/test_icons_v08.py", "source"],
    ["tools/integrate_v08_padprofile.py", "source"],
    ["tools/test_padprofile_v08.py", "source"],
    ["tools/integrate_v08_art.py", "source"],
    ["tools/test_art_v08.py", "source"],
    ["tools/integrate_v09_visual.py", "source"],
    ["tools/test_visual_v09.py", "source"],
    ["tools/test_v09_runtime.py"],
    ["tools/integrate_v10_aurora.py", "source"],
    ["tools/test_v10_runtime.py"],
    ["tools/integrate_v11.py", "source"],
    ["tools/integrate_v11_controls.py", "source"],
    ["tools/integrate_v11_cheats.py", "source"],
    ["tools/integrate_v11_media.py", "source"],
    ["tools/integrate_v11_photo.py", "source"],
    ["tools/integrate_v11_settings.py", "source"],
    ["tools/integrate_v11_modules.py", "source"],
    ["tools/integrate_v11_final.py", "source"],
    ["tools/test_v11_final.py"],
    ["tools/test_v11_runtime.py"],
    ["tools/test_v11_media.py"],
    ["tools/integrate_x360.py", "source"],
    ["tools/test_x360.py"],
]


def build_maizogamecube(env):
    """MaizoGameCube da fonte vendorizada (vendor/MaizoGameCube).

    Overlay do Maicon (maizon/MaizoNintendont) aplicado sobre o
    kernel/loader FIX94/Nintendont pinado, tudo offline; nenhum DOL
    externo e nenhum download.  Pre-requisitos de toolchain:
    devkitPPC (loader) + devkitARM (kernel).
    """
    devkitpro = Path(env["DEVKITPRO"])
    devkitarm = Path(env.get("DEVKITARM", devkitpro / "devkitARM"))
    if not (devkitarm / "bin").is_dir():
        raise SystemExit(
            "ERRO: devkitARM nao encontrado em "
            f"{devkitarm} (o kernel do MaizoGameCube compila para "
            "ARM). Instale o devkitPro completo uma vez ou defina "
            "DEVKITARM; a fonte em si mora em vendor/MaizoGameCube e "
            "nada e baixado.")
    env = dict(env, DEVKITARM=str(devkitarm))
    tree = materialize("MaizoGameCube")
    overlay = tree / "overlay"
    # The overlay tools expect the workflow layout: overlay repo root
    # as cwd, upstream tree in ./source.
    source = overlay / "source"
    if source.exists():
        shutil.rmtree(source)
    shutil.copytree(tree / "upstream", source)
    # Base UI patch (extracted from the overlay repo's workflow).
    run([sys.executable, str(ROOT / "tools/maizogamecube_base_patch.py"),
         str(source)], cwd=overlay, env=env)
    # Pre-rendered Lucide/pad icons (cairosvg step of the overlay CI).
    data = source / "loader/data"
    data.mkdir(parents=True, exist_ok=True)
    for png in sorted((overlay / "assets/generated").glob("*.png")):
        shutil.copy2(png, data / png.name)
    # v0.5 implementation header the integrate step expects in place.
    shutil.copy2(overlay / "src/maizo_v05_impl.h",
                 source / "loader/include/maizo_v05_impl.h")
    for step in MGC_OVERLAY_STEPS:
        run([sys.executable, str(overlay / step[0]), *step[1:]],
            cwd=overlay, env=env)
    run([sys.executable, "-m", "unittest", "discover", "-s",
         str(overlay / "tools"), "-p", "test_select_power.py"],
        cwd=overlay, env=env)
    # bin2h host tool from its vendored source (prebuilt pruned).
    bin2h = source / "kernel/bin2h/bin2h"
    run(["cc", "-O2", "-o", str(bin2h),
         str(source / "kernel/bin2h/main.c")], cwd=overlay, env=env)
    # Upstream "forced" depends on clean and all as sibling prerequisites.
    # Running "make forced -j2" races clean against compilation and can
    # leave a truncated/invalid boot.dol (black screen on Dolphin/Wii).
    # Preserve parallelism only after the clean phase has fully completed.
    run(["make", "clean"], cwd=source, env=env)
    run(["make", "-j2", "all"], cwd=source, env=env)
    dol = source / "nintendont/boot.dol"
    if not dol.is_file():
        raise SystemExit("ERRO: MaizoGameCube compilou mas "
                         "source/nintendont/boot.dol nao foi gerado; "
                         "nada foi baixado como reserva.")
    dest = MODULES_OUT / "apps/MaizoGameCube"
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(dol, dest / "boot.dol")
    print(f"OK MaizoGameCube -> {dest / 'boot.dol'}")


def build_brainslug(env):
    src = ROOT / "integrations/brainslug_hid"
    run(["make", "-j2"], cwd=src, env=env)


def package(env, maizogamecube_dol):
    cmd = [sys.executable, str(ROOT / "tools/package_all.py"),
           "--frontend", str(ROOT / "boot.dol"),
           "--modules-dir", str(MODULES_OUT),
           "--out", str(ROOT / "dist")]
    if (ROOT / "forwarder/boot.dol").is_file():
        cmd += ["--forwarder", str(ROOT / "forwarder/boot.dol")]
    if maizogamecube_dol:
        cmd += ["--maizogamecube-dol", str(maizogamecube_dol)]
    run(cmd, env=env)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--only", default=None,
                        help="alvos separados por virgula: "
                             + ",".join(ALL_TARGETS))
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--maizogamecube-dol", type=Path, default=None,
                        help="override opcional: boot.dol do "
                             "MaizoGameCube ja compilado (padrao: "
                             "compilar de vendor/MaizoGameCube)")
    args = parser.parse_args(argv)
    if args.list:
        print("\n".join(ALL_TARGETS))
        return 0
    targets = (args.only.split(",") if args.only else ALL_TARGETS)
    unknown = [t for t in targets if t not in ALL_TARGETS]
    if unknown:
        raise SystemExit(f"ERRO: alvos desconhecidos: {unknown}. "
                         f"Validos: {ALL_TARGETS}")
    # Packaging already-built DOLs needs no toolchain (CI all-in-one
    # job runs on a plain runner with downloaded artifacts).
    env = (dict(os.environ) if set(targets) == {"package"}
           else toolchain_env())
    for target in targets:
        if target == "frontend":
            build_frontend(env)
        elif target == "forwarder":
            build_forwarder(env)
        elif target in MODULE_BUILD:
            build_module(target, env)
        elif target == "WiiMC":
            build_wiimc(env)
        elif target == "yawm":
            build_yawm(env)
        elif target == "MaizoGameCube":
            build_maizogamecube(env)
        elif target == "brainslug":
            build_brainslug(env)
        elif target == "package":
            package(env, args.maizogamecube_dol)
    print("PASS build_all:", ", ".join(targets))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except SystemExit as exc:
        import re as _re
        for ln in str(exc).splitlines()[-8:]:
            clean = _re.sub(r"[^A-Za-z0-9 _.:/-]", " ", ln)[:400]
            print(f"::error title=build_all failure::{clean}",
                  flush=True)
        raise
    except BaseException:
        import traceback
        tb = traceback.format_exc()
        sys.stderr.write(tb)
        import re as _re
        for ln in tb.splitlines()[-8:]:
            clean = _re.sub(r"[^A-Za-z0-9 _.:/-]", " ", ln)[:400]
            print(f"::error title=build_all exception::{clean}",
                  flush=True)
        sys.exit(1)
