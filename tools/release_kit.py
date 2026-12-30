#!/usr/bin/env python3
"""Frente I: kit de release do MaizoWii (host, sem publicar nada).

Cobre LD-02 (licencas no pacote), LD-03 (fonte correspondente),
LD-04 (pinos commit/hash), LD-05 (ZIP reproduzivel), LD-06 (gate de
fallback), LD-08 (decisao WAD), LD-09 (versionamento unico), LD-10
(artefatos de release locais), LD-13 (checksum verificavel) e LD-14
(suporte/seguranca).  Publicar release, criar tag e mexer em workflow
continuam atos humanos/fora deste kit; `prepare_release` so gera os
arquivos locais e devolve published=False.

Uso:
  python3 tools/release_kit.py check          # registro + bloqueadores
  python3 tools/release_kit.py pins           # regenera release/PINS.json
  python3 tools/release_kit.py gate dist/     # gate RC (fallback/WAD/lic.)
  python3 tools/release_kit.py gate --stable dist/
  python3 tools/release_kit.py prepare dist/ release-out/
  python3 tools/release_kit.py verify-sums release-out/
  python3 tools/release_kit.py compare a.zip b.zip
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REPO_URL = "https://github.com/maizon/MaizoWii"
ADAPTABLE = frozenset({"usbloader_gx", "WiiSXRX", "WiiSX", "WiiMC",
                       "snes9xgx", "fceugx", "vbagx"})
# ZIP: timestamp fixo (1980-01-01, minimo do formato) salvo
# SOURCE_DATE_EPOCH explicito; nunca o mtime do disco (LD-05).
ZIP_EPOCH_FLOOR = 315532800  # 1980-01-01 UTC

GPL2_TEXT = "vendor/yawm/LICENSE"
GPL3_TEXT = "vendor/WiiMC/LICENSE"


def _c(cid, name, license_declared, license_files, upstream, pinned_ref,
       source_path, source_pointer, build, redistributed_as,
       vendor_name=None, stable_blocker=None, note=""):
    return {"id": cid, "name": name,
            "license_declared": license_declared,
            "license_files": list(license_files),
            "upstream": upstream, "pinned_ref": pinned_ref,
            "source_path": source_path,
            "source_pointer": source_pointer, "build": build,
            "redistributed_as": redistributed_as,
            "vendor_name": vendor_name,
            "stable_blocker": stable_blocker, "note": note}


# Registro canonico (LD-02/03/04).  Refs dos modulos vendor/ conferem
# com vendor/MANIFEST.json (teste); nao inventar licenca: onde o
# upstream nao declara, o campo diz isso e vira bloqueador de 1.0.
COMPONENTS = [
    _c("maizo", "MaizoWii frontend", "GPL-3.0-or-later",
       ["LICENSE", GPL3_TEXT], REPO_URL, None, "source",
       "source/ + include/ + integrations/ neste repo",
       "python3 tools/build_all.py --only frontend",
       "apps/maizo/boot.dol"),
    _c("usbloader_gx", "USB Loader GX", "GPL-3.0", [GPL3_TEXT],
       "https://github.com/wiidev/usbloadergx",
       "e25c4f3501ed957b7db73f79c51fdf00715ab2e2", "vendor/usbloader_gx",
       "vendor/usbloader_gx (upstream pinado) + patches HID em "
       "tools/patch_upstreams.py aplicados na compilacao",
       "python3 tools/build_all.py --only usbloader_gx",
       "apps/usbloader_gx/boot.dol", vendor_name="usbloader_gx"),
    _c("WiiSXRX", "WiiSXRX", "GPL-3.0 (LICENSE no tree)",
       ["vendor/WiiSXRX/LICENSE"], "https://github.com/niuus/WiiSXRX",
       "2244789a65fec2d2bf3e75bd2526e50dc6ee9845", "vendor/WiiSXRX",
       "vendor/WiiSXRX + tools/patch_upstreams.py",
       "python3 tools/build_all.py --only WiiSXRX",
       "apps/WiiSXRX/boot.dol", vendor_name="WiiSXRX"),
    _c("WiiSX", "WiiSX (pcsxgc)", "GPL-2.0",
       ["vendor/WiiSX/Docs/License.txt", GPL2_TEXT],
       "https://github.com/emukidid/pcsxgc",
       "322d8db0bcc9ae09f6b776b5930452360ea02863", "vendor/WiiSX",
       "vendor/WiiSX + tools/patch_upstreams.py",
       "python3 tools/build_all.py --only WiiSX",
       "apps/WiiSX/boot.dol", vendor_name="WiiSX"),
    _c("snes9xgx", "Snes9x GX", "GPL (versao nao declarada no MANIFEST)",
       [GPL2_TEXT, GPL3_TEXT], "https://github.com/dborth/snes9xgx",
       "b90c17a7e791002d2a191a05f7b830476cbb8734", "vendor/snes9xgx",
       "vendor/snes9xgx + tools/patch_upstreams.py; headers do fonte "
       "vendorizado sao a declaracao autoritativa",
       "python3 tools/build_all.py --only snes9xgx",
       "apps/snes9xgx/boot.dol", vendor_name="snes9xgx"),
    _c("fceugx", "FCE Ultra GX", "GPL (versao nao declarada no MANIFEST)",
       [GPL2_TEXT, GPL3_TEXT], "https://github.com/dborth/fceugx",
       "6d8d49dacf5a64877ad61fb742dbb0cff8026fdf", "vendor/fceugx",
       "vendor/fceugx + tools/patch_upstreams.py",
       "python3 tools/build_all.py --only fceugx",
       "apps/fceugx/boot.dol", vendor_name="fceugx"),
    _c("vbagx", "VBA GX", "GPL (versao nao declarada no MANIFEST)",
       [GPL2_TEXT, GPL3_TEXT], "https://github.com/dborth/vbagx",
       "d162dc62a53279776bda80c66bf18cb93f92b3b2", "vendor/vbagx",
       "vendor/vbagx + tools/patch_upstreams.py",
       "python3 tools/build_all.py --only vbagx",
       "apps/vbagx/boot.dol", vendor_name="vbagx"),
    _c("WiiMC", "WiiMC-SSLC (poda cirurgica)", "GPL-3.0",
       ["vendor/WiiMC/LICENSE"],
       "https://github.com/SuperrSonic/WiiMC-SSLC",
       "b1f212aeaa0638d654f949b9dc66d89df6d0be31", "vendor/WiiMC",
       "vendor/WiiMC (poda: GUI + .a do motor byte a byte); fonte "
       "completa FFmpeg/MPlayer no upstream pinado b1f212ae; "
       "patches em tools/patch_upstreams.py",
       "python3 tools/build_all.py --only WiiMC",
       "apps/WiiMC/boot.dol", vendor_name="WiiMC"),
    _c("MaizoGameCube", "MaizoGameCube (fork Nintendont)",
       "GPL-2.0 (kernel FIX94/Nintendont) + overlay Maizo",
       ["vendor/MaizoGameCube/upstream/multidol/COPYING", GPL2_TEXT],
       "https://github.com/maizon/MaizoNintendont",
       "35a6a0b9ba3fe0577098e92bcc9534bb5db615d6",
       "vendor/MaizoGameCube",
       "vendor/MaizoGameCube/overlay (@35a6a0b9) + upstream/ kernel "
       "FIX94/Nintendont (@c683db30, kernel_ref no MANIFEST) + "
       "tools/maizogamecube_base_patch.py",
       "python3 tools/build_all.py --only MaizoGameCube",
       "apps/MaizoGameCube/boot.dol", vendor_name="MaizoGameCube"),
    _c("maizo-installer", "YAWM ModMii Edition (Maizo Installer)",
       "GPL-2.0", ["vendor/yawm/LICENSE"],
       "https://github.com/modmii/YAWM-ModMii-Edition",
       "62205f9ab507cdceae94c77197b1b459f0276d39", "vendor/yawm",
       "vendor/yawm + tools/patch_yawm.py",
       "python3 tools/build_all.py --only yawm",
       "apps/maizo-installer/boot.dol", vendor_name="yawm"),
    _c("maizo-forwarder", "Forwarder HBC (DOL, nao WAD)",
       "MIT (OSC) + codigo Maizo", ["forwarder/LICENSE-OSC-MIT"],
       REPO_URL, None, "forwarder",
       "forwarder/ neste repo",
       "python3 tools/build_all.py --only forwarder",
       "apps/maizo-forwarder/boot.dol (opcional)"),
    _c("brainslug-hid", "Brainslug HID generico (maizo-hid.mod)",
       "MIT (Alex Chadwick) + modulo novo GPL-2.0-or-later",
       ["integrations/brainslug_hid/LICENSE-CHADDERZ.txt"],
       "https://github.com/Chadderz121/brainslug-wii", None,
       "integrations/brainslug_hid",
       "integrations/brainslug_hid (headers/simbolos vendorizados; "
       "ref upstream nao registrada)",
       "python3 tools/build_all.py --only brainslug",
       "brainslug/maizo-hid.mod (opcional)",
       stable_blocker="brainslug-hid: ref upstream dos headers/"
                      "simbolos vendorizados nao registrada (LD-04)"),
    _c("libsmb2", "libsmb2", "LGPL-2.1/BSD-2-Clause",
       ["vendor/libsmb2/COPYING", "vendor/libsmb2/LICENCE-LGPL-2.1.txt"],
       "https://github.com/dborth/libsmb2",
       "30b3f7b852f530082ad5675c65e7e0401d6db2d9", "vendor/libsmb2",
       "vendor/libsmb2", "linkado pelos modulos (build_all.py)",
       "linkado nos DOLs", vendor_name="libsmb2"),
    _c("libwupc", "libwupc", "SEM LICENCA DECLARADA no upstream", [],
       "https://github.com/FIX94/libwupc",
       "24145b35dbc2c1950f6f48079d577acc7efb0c4d", "vendor/libwupc",
       "vendor/libwupc", "linkado pelos modulos (build_all.py)",
       "linkado nos DOLs", vendor_name="libwupc",
       stable_blocker="libwupc: sem licenca declarada no upstream; "
                      "resolver direito de redistribuir ou remover "
                      "antes de 1.0 estavel (LD-02)"),
    _c("libwiidrc", "libwiidrc", "MIT", ["vendor/libwiidrc/LICENSE"],
       "https://github.com/FIX94/libwiidrc",
       "4e156201db17231ec6664d66e478151a859f8c5b", "vendor/libwiidrc",
       "vendor/libwiidrc", "linkado pelos modulos (build_all.py)",
       "linkado nos DOLs", vendor_name="libwiidrc"),
    _c("wii-curl", "curl (portlib wii-curl)", "curl (MIT-like)", [],
       "https://github.com/AndrewPiroli/wii-curl", "8.12.1-1",
       "vendor/wii-curl",
       "vendor/wii-curl/wii-curl-8.12.1-1-any.pkg.tar.gz.b64 "
       "(pacote binario pinado por SHA-256 em PACKAGES.json; fonte "
       "curl upstream na versao 8.12.1)",
       "extraido por tools/build_all.py (sem rede)",
       "linkado no frontend"),
    _c("wii-mbedtls", "mbedTLS (portlib)", "Apache-2.0", [],
       "https://github.com/AndrewPiroli/wii-curl", "3.6.2-2",
       "vendor/wii-curl",
       "vendor/wii-curl/wii-mbedtls-3.6.2-2-any.pkg.tar.gz.b64 "
       "(SHA-256 em PACKAGES.json; fonte mbedTLS 3.6.2)",
       "extraido por tools/build_all.py (sem rede)",
       "linkado no frontend"),
    _c("libwiisocket", "libwiisocket (portlib)", "ver pacote upstream",
       [], "https://github.com/AndrewPiroli/wii-curl", "0.1-1",
       "vendor/wii-curl",
       "vendor/wii-curl/libwiisocket-0.1-1-any.pkg.tar.gz.b64 "
       "(SHA-256 em PACKAGES.json)",
       "extraido por tools/build_all.py (sem rede)",
       "linkado no frontend"),
    _c("nintendont-controllers", "Perfis de controle Nintendont",
       "GPL-2.0", [GPL2_TEXT], "https://github.com/FIX94/Nintendont",
       "c683db30", "vendor/nintendont-controllers",
       "vendor/nintendont-controllers (controllerconfigs no ref do "
       "kernel pinado; hash de arvore em PINS.json)",
       "copiado pelo package_all.py", "controllers/*.ini"),
    _c("tabler-icons", "Tabler Icons", "MIT",
       ["assets/icons/tabler/LICENSE"],
       "https://github.com/tabler/tabler-icons", None,
       "assets/icons/tabler",
       "assets/icons/tabler (SVGs vendorizados, hash em PINS.json)",
       "embutido no build do frontend", "embutido no frontend"),
    _c("flat-gamepad-icons", "flat-gamepad-icons", "CC BY-SA 4.0",
       ["assets/icons/flat/LICENSE.md"],
       "https://github.com/RobTheFiveNine/flat-gamepad-icons", None,
       "assets/icons/flat",
       "assets/icons/flat (sprite vendorizado, hash em PINS.json)",
       "nao compilado no binario ainda (THIRD_PARTY.md)",
       "nao redistribuido no DOL ainda"),
    _c("lucide-icons", "Lucide Icons (overlay MaizoGameCube)", "ISC",
       ["vendor/MaizoGameCube/overlay/assets/icons/LICENSE-LUCIDE.txt"],
       "https://github.com/lucide-icons/lucide", None,
       "vendor/MaizoGameCube/overlay/assets/icons",
       "vendor/MaizoGameCube/overlay/assets/icons (SVG) + "
       "assets/generated (PNG pre-renderizado)",
       "python3 tools/build_all.py --only MaizoGameCube",
       "embutido no MaizoGameCube"),
    _c("kylebing-icons", "retro-game-console-icons (KyleBing)",
       "CC BY 4.0", [],
       "https://github.com/KyleBing/retro-game-console-icons",
       "b4facf0720a0bfaa8befc8234d714b29141f3b99",
       "tools/prepare_system_icons.py",
       "tools/prepare_system_icons.py (REV pinada; atribuicao "
       "gravada nos arquivos gerados)",
       "python3 tools/prepare_system_icons.py",
       "icones de sistema embutidos"),
    _c("liberation-font", "Liberation Sans", "SIL OFL 1.1",
       ["assets/fonts/LiberationFonts-COPYRIGHT.txt"],
       "https://github.com/liberationfonts/liberation-fonts", None,
       "assets/fonts",
       "assets/fonts + tools/generate_ui_font.c",
       "gerada no build do frontend", "embutido no frontend"),
    _c("font8x8", "font8x8 (Daniel Hepper)", "Public Domain", [],
       "https://github.com/dhepper/font8x8", None, "source/font8x8.h",
       "source/font8x8.h (aviso no cabecalho do arquivo)",
       "embutido no build do frontend", "embutido no frontend"),
    _c("gametdb-database", "Base de titulos GameTDB (snapshot)",
       "GameTDB (snapshot offline; capas NAO redistribuidas)", [],
       "https://www.gametdb.com", None, "data/wiitdb-en.txt",
       "data/wiitdb-en.txt (snapshot pinado por SHA-256 em "
       "PINS.json)",
       "copiado pelo package_all.py", "maizo/database/wiitdb-en.txt"),
    _c("mozilla-ca", "Mozilla CA bundle (via curl.se)", "MPL-2.0", [],
       "https://curl.se/docs/caextract.html", None, "data/cacert.pem",
       "data/cacert.pem (pinado por SHA-256 em PINS.json; embutido "
       "via source/ca_bundle.S)",
       "embutido no build do frontend", "embutido no frontend"),
]


# ---------------------------------------------------------------- versao
def read_version(root=ROOT):
    return (Path(root) / "VERSION").read_text(encoding="utf-8").strip()


def tag_name(version):
    return "v" + version


def zip_name(version):
    return "MaizoWii-%s-ALL-IN-ONE.zip" % version


def source_zip_name(version):
    return "MaizoWii-%s-fonte-correspondente.zip" % version


def is_stable(version):
    """1.0 estavel = >=1.0.0 sem sufixo pre-release (LD-09)."""
    if "-" in version:
        return False
    parts = [int(p) for p in version.split(".")]
    return parts >= [1, 0, 0]


# ------------------------------------------------------------------ WAD
def wad_decision():
    """LD-08: decisao registrada; WAD fora do pacote oficial."""
    return {
        "title_id": "MIZN",
        "file": "Maizo-Frontend-MIZN-SD-USB.wad",
        "included_in_official_package": False,
        "known_sha256": ("048df39a5b4bbb4ba77da8ea1fc6066061d77fcdf712"
                         "199e939aa38ed731e96c"),
        "ios": 58,
        "origin": "copia enviada pelo Maicon, inspecionada localmente; "
                  "binario NAO esta no repo e direito de "
                  "redistribuir nao esta documentado",
        "reason": "instalar na NAND e o ato mais arriscado do "
                  "projeto; sem origem/licenca documentadas e sem "
                  "teste em Wii fisico, o pacote oficial entrega "
                  "forwarder DOL (HBC), nunca WAD",
        "conditions_to_revisit": [
            "origem e direito de redistribuir documentados",
            "hash publicado e conferido (SHA256SUMS)",
            "teste em Wii fisico com backup NAND/BootMii/Priiloader",
            "decisao explicita do Maicon registrada em docs/",
        ],
    }


# -------------------------------------------------------------- registro
def validate_registry(root=ROOT):
    """(erros, bloqueadores_1_0). Erro = registro quebrado; bloqueador
    = fato honesto que impede 1.0 estavel mas nao um RC declarado."""
    root = Path(root)
    errors, blockers = [], []
    seen = set()
    for comp in COMPONENTS:
        if comp["id"] in seen:
            errors.append("id duplicado: " + comp["id"])
        seen.add(comp["id"])
        for field in ("license_declared", "upstream", "source_pointer",
                      "build", "redistributed_as"):
            if not comp[field]:
                errors.append("%s: campo vazio %s" % (comp["id"], field))
        for rel in comp["license_files"]:
            if not (root / rel).is_file():
                errors.append("%s: licenca ausente %s"
                              % (comp["id"], rel))
        if comp["source_path"] and not (root / comp["source_path"]).exists():
            errors.append("%s: fonte ausente %s"
                          % (comp["id"], comp["source_path"]))
        if comp["stable_blocker"]:
            blockers.append(comp["stable_blocker"])
    manifest = json.loads((root / "vendor/MANIFEST.json")
                          .read_text(encoding="utf-8"))["modules"]
    by_vendor = {c["vendor_name"]: c for c in COMPONENTS
                 if c["vendor_name"]}
    for name, entry in manifest.items():
        comp = by_vendor.get(name)
        if comp is None:
            errors.append("vendor sem registro: " + name)
        elif comp["pinned_ref"] != entry["ref"]:
            errors.append("%s: ref diverge do MANIFEST" % name)
        if not re.fullmatch(r"[0-9a-f]{40}", entry.get("ref", "")):
            errors.append("%s: ref nao e commit pinado" % name)
    return errors, blockers


# ------------------------------------------------------------------ pinos
def _file_sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def tree_sha256(path):
    """Hash deterministico de arquivo ou arvore: relpath + sha256 por
    arquivo, ordenado; mtime nao entra (LD-04/05)."""
    path = Path(path)
    h = hashlib.sha256()
    if path.is_file():
        h.update(path.name.encode() + b"\0"
                 + _file_sha256(path).encode() + b"\n")
        return h.hexdigest()
    for p in sorted((p for p in path.rglob("*") if p.is_file()),
                    key=lambda p: p.relative_to(path).as_posix()):
        rel = p.relative_to(path).as_posix()
        h.update(rel.encode() + b"\0" + _file_sha256(p).encode() + b"\n")
    return h.hexdigest()


def _tree_files(path):
    path = Path(path)
    if path.is_file():
        return 1
    return sum(1 for p in path.rglob("*") if p.is_file())


def generate_pins(root=ROOT):
    root = Path(root)
    packages = {}
    pkg_path = root / "vendor/wii-curl/PACKAGES.json"
    if pkg_path.is_file():
        packages = json.loads(pkg_path.read_text(encoding="utf-8"))
    pkg_by_id = {"wii-curl": "wii-curl-8.12.1-1-any.pkg.tar.gz",
                 "wii-mbedtls": "wii-mbedtls-3.6.2-2-any.pkg.tar.gz",
                 "libwiisocket": "libwiisocket-0.1-1-any.pkg.tar.gz"}
    pins = []
    for comp in COMPONENTS:
        pin = {"id": comp["id"], "upstream": comp["upstream"],
               "pinned_ref": comp["pinned_ref"],
               "license_declared": comp["license_declared"],
               "source_path": comp["source_path"]}
        if comp["source_path"]:
            target = root / comp["source_path"]
            pin["tree_sha256"] = tree_sha256(target)
            pin["files"] = _tree_files(target)
        if comp["id"] in pkg_by_id:
            entry = packages.get(pkg_by_id[comp["id"]], {})
            pin["package"] = pkg_by_id[comp["id"]]
            pin["package_sha256"] = entry.get("sha256")
        pins.append(pin)
    return {"version": read_version(root), "repo": REPO_URL,
            "tag": tag_name(read_version(root)), "components": pins}


# ------------------------------------------------- licencas + fonte (zip)
def write_license_bundle(out_dir, root=ROOT):
    """LD-02/03: maizo/licenses/ com textos, INDEX e SOURCE.md."""
    root, out_dir = Path(root), Path(out_dir)
    lic = out_dir / "maizo/licenses"
    lic.mkdir(parents=True, exist_ok=True)
    # Textos canonicos sempre presentes (binarios GPL redistribuidos).
    shutil.copyfile(root / GPL2_TEXT, lic / "GPL-2.0.txt")
    shutil.copyfile(root / GPL3_TEXT, lic / "GPL-3.0.txt")
    copied = {}
    for comp in COMPONENTS:
        names = []
        for rel in comp["license_files"]:
            if rel in (GPL2_TEXT, GPL3_TEXT):
                names.append("GPL-2.0.txt" if rel == GPL2_TEXT
                             else "GPL-3.0.txt")
                continue
            dest_name = "%s--%s" % (comp["id"], Path(rel).name)
            if dest_name not in copied:
                shutil.copyfile(root / rel, lic / dest_name)
                copied[dest_name] = rel
            names.append(dest_name)
        comp["_bundle_licenses"] = names
    shutil.copyfile(root / "THIRD_PARTY.md", lic / "THIRD_PARTY.md")
    version = read_version(root)
    index_lines = [
        "# Licencas dos componentes redistribuidos (LD-02)",
        "",
        "MaizoWii %s (%s). Cada binario/dado do pacote tem entrada "
        "abaixo; textos integrais nesta pasta. Fonte correspondente: "
        "SOURCE.md. Atribuicao detalhada: THIRD_PARTY.md." % (
            version, tag_name(version)),
        "",
        "| Componente | Licenca declarada | Texto(s) | Redistribuido como |",
        "|---|---|---|---|",
    ]
    source_lines = [
        "# Fonte correspondente (LD-03)",
        "",
        "Repositorio: %s  Tag da release: %s  Versao: %s" % (
            REPO_URL, tag_name(version), version),
        "",
        "Terceiro reconstrói cada modulo adaptado assim: clone na tag "
        "acima, instale devkitPPC (unico pre-requisito externo, nao "
        "redistribuido), rode o comando do componente. Patches Maizo "
        "sao aplicados na compilacao sobre a arvore vendorizada "
        "pinada (o tree em vendor/ e o upstream puro). Pinos e "
        "hashes: maizo/PINS.json e vendor/MANIFEST.json. Receita "
        "completa offline: docs/BUILD_OFFLINE.md no repo.",
        "",
    ]
    for comp in COMPONENTS:
        texts = ", ".join(comp["_bundle_licenses"]) or \
            "(sem texto: ver nota de bloqueador em SOURCE.md)"
        index_lines.append("| %s | %s | %s | %s |" % (
            comp["id"], comp["license_declared"], texts,
            comp["redistributed_as"]))
        source_lines += [
            "## %s — %s" % (comp["id"], comp["name"]),
            "- Upstream: %s" % comp["upstream"],
            "- Ref pinada: %s" % (comp["pinned_ref"]
                                  or "hash de arvore em PINS.json"),
            "- Licenca: %s" % comp["license_declared"],
            "- Fonte correspondente: %s" % comp["source_pointer"],
            "- Reconstruir: `%s`" % comp["build"],
        ]
        if comp["stable_blocker"]:
            source_lines.append("- BLOQUEADOR 1.0: %s"
                                % comp["stable_blocker"])
        source_lines.append("")
    (lic / "INDEX.md").write_text("\n".join(index_lines) + "\n",
                                  encoding="utf-8")
    (lic / "SOURCE.md").write_text("\n".join(source_lines) + "\n",
                                   encoding="utf-8")
    for comp in COMPONENTS:
        comp.pop("_bundle_licenses", None)
    files = {"maizo/licenses/" + p.name: _file_sha256(p)
             for p in sorted(lic.iterdir()) if p.is_file()}
    return {"index": "maizo/licenses/INDEX.md",
            "source": "maizo/licenses/SOURCE.md",
            "components": [c["id"] for c in COMPONENTS],
            "files_sha256": files}


# -------------------------------------------------------- zip reproduzivel
def _zip_datetime():
    epoch = int(os.environ.get("SOURCE_DATE_EPOCH", ZIP_EPOCH_FLOOR))
    epoch = max(epoch, ZIP_EPOCH_FLOOR)
    import time
    return time.gmtime(epoch)[:6]


def make_reproducible_zip(src_dir, out_zip):
    """LD-05: ordem ordenada, timestamp fixo, atributos fixos, sem
    extras dependentes da maquina. Mesmo conteudo => mesmo SHA-256."""
    src_dir, out_zip = Path(src_dir), Path(out_zip)
    out_zip.parent.mkdir(parents=True, exist_ok=True)
    files = sorted((p for p in src_dir.rglob("*") if p.is_file()),
                   key=lambda p: p.relative_to(src_dir).as_posix())
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED,
                         compresslevel=9) as z:
        for p in files:
            rel = p.relative_to(src_dir).as_posix()
            info = zipfile.ZipInfo(rel, date_time=_zip_datetime())
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            z.writestr(info, p.read_bytes())
    return out_zip


def compare_zips(a, b):
    def entries(path):
        with zipfile.ZipFile(path) as z:
            return {i.filename: hashlib.sha256(z.read(i.filename))
                    .hexdigest() for i in z.infolist()
                    if not i.is_dir()}
    ea, eb = entries(a), entries(b)
    return {"identical": ea == eb,
            "only_in_a": sorted(set(ea) - set(eb)),
            "only_in_b": sorted(set(eb) - set(ea)),
            "changed": sorted(k for k in set(ea) & set(eb)
                              if ea[k] != eb[k])}


# ------------------------------------------------------------- checksums
def write_sha256sums(directory, names, filename="SHA256SUMS.txt"):
    directory = Path(directory)
    lines = ["%s  %s" % (_file_sha256(directory / n), n)
             for n in sorted(names)]
    target = directory / filename
    target.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return target


def verify_sha256sums(directory, filename="SHA256SUMS.txt"):
    """Lista de arquivos divergentes/ausentes; [] = tudo confere."""
    directory = Path(directory)
    bad = []
    for line in (directory / filename).read_text(
            encoding="utf-8").splitlines():
        if not line.strip():
            continue
        digest, _, name = line.partition("  ")
        target = directory / name.strip()
        if not target.is_file() or _file_sha256(target) != digest:
            bad.append(name.strip())
    return bad


# ------------------------------------------------------------------- gate
def evaluate_gate(manifest, root=ROOT, stable=False):
    """LD-06/08/09: (ok, motivos). RC pode sair com bloqueadores de
    1.0 declarados; fallback/WAD/sem-licenca bloqueiam qualquer
    release; --stable exige ainda versao estavel e zero bloqueador."""
    root = Path(root)
    reasons = []
    version = manifest.get("version")
    if version != read_version(root):
        reasons.append("versao do manifesto (%r) diverge do VERSION "
                       "(%s)" % (version, read_version(root)))
    fallback = manifest.get("fallback_modules") or []
    if fallback:
        reasons.append("fallback sem HID adaptado bloqueia release: "
                       + ", ".join(fallback))
    installer = manifest.get("installer") or {}
    if installer and installer.get("hid_adapted") is not True:
        reasons.append("YAWM (maizo-installer) nao HID-adaptado "
                       "bloqueia release")
    if installer.get("channel_wad_included"):
        reasons.append("WAD de canal incluido viola a decisao LD-08 "
                       "(fora do pacote oficial)")
    decision = manifest.get("channel_wad") or {}
    if decision.get("included_in_official_package") is not False:
        reasons.append("decisao WAD (LD-08) ausente ou divergente no "
                       "manifesto")
    if not (manifest.get("licenses") or {}).get("index"):
        reasons.append("bundle de licencas (LD-02) nao declarado no "
                       "manifesto")
    errors, blockers = validate_registry(root)
    reasons += ["registro: " + e for e in errors]
    if stable:
        if version and not is_stable(version):
            reasons.append("versao %s e pre-release; 1.0 estavel "
                           "exige >=1.0.0 sem sufixo (LD-09)" % version)
        reasons += ["bloqueador 1.0: " + b for b in blockers]
    return (not reasons), reasons


# ------------------------------------------------------- notas + preparar
def release_notes(root=ROOT):
    root = Path(root)
    version = read_version(root)
    _, blockers = validate_registry(root)
    lines = ["# MaizoWii %s" % version, ""]
    if not is_stable(version):
        lines += ["**Pre-release: nao e 1.0 estavel.** Validacao "
                  "completa em Wii fisico pendente; nao trate como "
                  "release final.", ""]
    lines += [
        "## Artefatos",
        "- `%s` — pacote ALL-IN-ONE (extrair na raiz do SD/USB FAT32)"
        % zip_name(version),
        "- `SHA256SUMS.txt` — hashes SHA-256 (canal separado: pagina "
        "da release; confira antes de extrair)",
        "",
        "## Conferir o hash (LD-13)",
        "```sh",
        "sha256sum -c SHA256SUMS.txt",
        "# Windows PowerShell: Get-FileHash .\\%s -Algorithm SHA256"
        % zip_name(version),
        "```",
        "Se divergir, nao extraia: baixe de novo da pagina oficial "
        "da release (%s/releases)." % REPO_URL,
        "",
        "## Licencas e fonte",
        "Licencas de todos os componentes em `maizo/licenses/` "
        "dentro do ZIP; fonte correspondente na tag `%s` de %s "
        "(vendor/ pinado + patches aplicados na compilacao; ver "
        "maizo/licenses/SOURCE.md)." % (tag_name(version), REPO_URL),
        "",
        "## WAD de canal",
        "Nenhum WAD incluido (decisao LD-08): o pacote traz forwarder "
        "DOL para o Homebrew Channel; nada e instalado na NAND "
        "automaticamente.",
        "",
        "## Suporte",
        "Bugs/DSI: %s/issues com versao, modulo e "
        "`maizo/diagnostico.log` (ver SUPPORT.md)." % REPO_URL,
    ]
    if blockers:
        lines += ["", "## Bloqueadores conhecidos para 1.0 estavel"]
        lines += ["- " + b for b in blockers]
    return "\n".join(lines) + "\n"


def prepare_release(dist_dir, out_dir, root=ROOT):
    """LD-10/13 local: ZIP reproduzivel + notas + SHA256SUMS.
    Nao publica, nao cria tag, nao toca workflow."""
    root, dist_dir, out_dir = Path(root), Path(dist_dir), Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    version = read_version(root)
    archive = make_reproducible_zip(dist_dir, out_dir / zip_name(version))
    (out_dir / "RELEASE_NOTES.md").write_text(release_notes(root),
                                              encoding="utf-8")
    write_sha256sums(out_dir, [archive.name, "RELEASE_NOTES.md"])
    return {"published": False, "version": version,
            "tag": tag_name(version), "zip": str(archive),
            "zip_sha256": _file_sha256(archive),
            "notes": str(out_dir / "RELEASE_NOTES.md"),
            "sha256sums": str(out_dir / "SHA256SUMS.txt")}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="cmd", required=True)
    sub.add_parser("check")
    sub.add_parser("pins")
    gate = sub.add_parser("gate")
    gate.add_argument("dist")
    gate.add_argument("--stable", action="store_true")
    prep = sub.add_parser("prepare")
    prep.add_argument("dist")
    prep.add_argument("out")
    vs = sub.add_parser("verify-sums")
    vs.add_argument("directory")
    comp = sub.add_parser("compare")
    comp.add_argument("a")
    comp.add_argument("b")
    args = parser.parse_args(argv)
    if args.cmd == "check":
        errors, blockers = validate_registry(ROOT)
        for e in errors:
            print("ERRO:", e)
        for b in blockers:
            print("BLOQUEADOR 1.0:", b)
        print("versao:", read_version(ROOT),
              "| componentes:", len(COMPONENTS))
        return 1 if errors else 0
    if args.cmd == "pins":
        target = ROOT / "release/PINS.json"
        target.parent.mkdir(exist_ok=True)
        target.write_text(json.dumps(generate_pins(ROOT), indent=1,
                                     ensure_ascii=False) + "\n",
                          encoding="utf-8")
        print("pinos:", target)
        return 0
    if args.cmd == "gate":
        manifest = json.loads((Path(args.dist)
                               / "maizo/MODULE_MANIFEST.json")
                              .read_text(encoding="utf-8"))
        ok, reasons = evaluate_gate(manifest, ROOT, stable=args.stable)
        for r in reasons:
            print("GATE:", r)
        print("gate", "PASS" if ok else "BLOQUEADO",
              "(stable)" if args.stable else "(rc)")
        return 0 if ok else 1
    if args.cmd == "prepare":
        result = prepare_release(args.dist, args.out, ROOT)
        print(json.dumps(result, indent=1))
        print("nada publicado: publicar e ato humano na pagina de "
              "Releases com estes arquivos + SHA256SUMS")
        return 0
    if args.cmd == "verify-sums":
        bad = verify_sha256sums(args.directory)
        print("divergentes:", bad if bad else "nenhum")
        return 1 if bad else 0
    if args.cmd == "compare":
        diff = compare_zips(args.a, args.b)
        print(json.dumps(diff, indent=1))
        return 0 if diff["identical"] else 1
    return 2


if __name__ == "__main__":
    sys.exit(main())
