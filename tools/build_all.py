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

# Same build commands the CI adapted-modules matrix uses, now against
# the vendored trees instead of a fresh clone.
MODULE_BUILD = {
    "snes9xgx": [["make", "-f", "Makefile.wii", "-j2"]],
    "fceugx": [["make", "-f", "Makefile.wii", "-j2"]],
    "vbagx": [["make", "-f", "Makefile.wii", "-j2"]],
    "usbloader_gx": [["make", "release", "-j2"]],
    "WiiSXRX": [["make", "-C", "Gamecube", "-f", "Makefile_Wii", "-j2"]],
    "WiiSX": [["cmake", "-S", ".", "-B", "build_wii",
               "-DCMAKE_BUILD_TYPE=None", "-DWIISX_TARGET=NintendoWii",
               "-DGPU_PLUGIN=Peops"],
              ["cmake", "--build", "build_wii", "-j2"]],
    # WiiMC: source integration pending (docs/BUILD_OFFLINE.md).  When
    # vendor/WiiMC lands, its build is the pinned GUI rebuild from CI.
}
MODULE_DOL_CANDIDATES = {
    "WiiSX": ["build_wii/WiiSX.dol", "boot.dol"],
}
ALL_TARGETS = ["frontend", "forwarder", *MODULE_BUILD, "yawm",
               "brainslug", "package"]


def run(cmd, cwd=ROOT, env=None):
    print("+", " ".join(cmd), f"(em {cwd})", flush=True)
    result = subprocess.run(cmd, cwd=cwd, env=env)
    if result.returncode != 0:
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
    if name in ("snes9xgx", "fceugx", "vbagx"):
        install_libsmb2(env)
    if name == "WiiSXRX":
        install_wiisxrx_libs(env)
    src = materialize(name)
    run([sys.executable, str(ROOT / "tools/patch_upstreams.py"),
         name, str(src)], env=env)
    for cmd in MODULE_BUILD[name]:
        run(cmd, cwd=src, env=env)
    candidates = MODULE_DOL_CANDIDATES.get(name, ["boot.dol"])
    dol = next((src / c for c in candidates if (src / c).is_file()), None)
    if dol is None:
        found = [str(p.relative_to(src)) for p in src.rglob("*.dol")]
        raise SystemExit(f"ERRO: {name} compilou mas nenhum DOL esperado "
                         f"({candidates}); encontrados: {found}")
    dest = MODULES_OUT / "apps" / name
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(dol, dest / "boot.dol")
    print(f"OK {name} -> {dest / 'boot.dol'}")


def build_yawm(env):
    src = materialize("yawm")
    run([sys.executable, str(ROOT / "tools/patch_yawm.py"), str(src)],
        env=env)
    run(["make", "-j2"], cwd=src, env=env)
    dest = MODULES_OUT / "apps/maizo-installer"
    dest.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src / "boot.dol", dest / "boot.dol")
    print(f"OK yawm -> {dest / 'boot.dol'}")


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
                        help="boot.dol do MaizoGameCube compilado da "
                             "fonte do loader")
    args = parser.parse_args(argv)
    if args.list:
        print("\n".join(ALL_TARGETS))
        return 0
    targets = (args.only.split(",") if args.only else ALL_TARGETS)
    unknown = [t for t in targets if t not in ALL_TARGETS]
    if unknown:
        raise SystemExit(f"ERRO: alvos desconhecidos: {unknown}. "
                         f"Validos: {ALL_TARGETS}")
    env = toolchain_env()
    for target in targets:
        if target == "frontend":
            build_frontend(env)
        elif target == "forwarder":
            build_forwarder(env)
        elif target in MODULE_BUILD:
            build_module(target, env)
        elif target == "yawm":
            build_yawm(env)
        elif target == "brainslug":
            build_brainslug(env)
        elif target == "package":
            package(env, args.maizogamecube_dol)
    print("PASS build_all:", ", ".join(targets))
    return 0


if __name__ == "__main__":
    sys.exit(main())
