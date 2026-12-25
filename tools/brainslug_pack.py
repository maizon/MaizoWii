#!/usr/bin/env python3
"""Gera o layout SD do Brainslug + modulo HID generico do MaizoWii.

Layout gerado (raiz do SD/USB):
  brainslug/modules/maizo-hid.mod            (builds novas do Brainslug)
  brainslug/modules/<ID4>/maizo-hid.mod      (por jogo, se --game)
  brainslug/symbols/pad.xml + wpad.xml (PAD GC + WPAD emulado)
  bslug/modules/... e bslug/symbols/pad.xml  (Brainslug upstream usa bslug/)
  alternative_dols/<GAMEID6>.dol             (copia do boot.dol do
                                              Brainslug, se --brainslug-dol)

No USB Loader GX: ativar "Alternative DOL" por jogo apontando para
sd:/alternative_dols/<GAMEID>.dol. O Brainslug entao carrega os .mod
da raiz de modules/ e da subpasta prefixada pelo ID do jogo.

Nao baixa nada e nao inventa binario: sem --mod compilado, falha.
Guia: docs/HID_BRAINSLUG_JOGOS.md
"""
from __future__ import annotations
import argparse
import hashlib
import json
import re
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_SYMBOLS = ROOT / "integrations/brainslug_hid/symbols/pad.xml"
WPAD_SYMBOLS = ROOT / "integrations/brainslug_hid/symbols/wpad.xml"
GAME_ID = re.compile(r"^[A-Za-z0-9]{6}$")


def pack(out: Path, mod: Path, brainslug_dol: Path | None,
         games: list[str], symbols: Path = DEFAULT_SYMBOLS) -> dict:
    if not mod.is_file() or mod.stat().st_size == 0:
        raise ValueError(f"modulo .mod ausente ou vazio: {mod} "
                         "(compile integrations/brainslug_hid com devkitPPC)")
    if not symbols.is_file():
        raise ValueError(f"simbolos PAD ausentes: {symbols}")
    if not WPAD_SYMBOLS.is_file():
        raise ValueError(f"simbolos WPAD ausentes: {WPAD_SYMBOLS}")
    if brainslug_dol is not None and not brainslug_dol.is_file():
        raise ValueError(f"boot.dol do Brainslug ausente: {brainslug_dol}")
    ids = []
    for game in games:
        gid = game.strip().upper()
        if not GAME_ID.match(gid):
            raise ValueError(f"game ID invalido (esperado 6 caracteres): {game!r}")
        if gid not in ids:
            ids.append(gid)

    written = []
    def copy(src: Path, rel: str):
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dest)
        written.append(rel)

    for tree in ("brainslug", "bslug"):
        copy(mod, f"{tree}/modules/maizo-hid.mod")
        copy(symbols, f"{tree}/symbols/pad.xml")
        copy(WPAD_SYMBOLS, f"{tree}/symbols/wpad.xml")
        for gid in ids:
            copy(mod, f"{tree}/modules/{gid[:4]}/maizo-hid.mod")
    if brainslug_dol is not None:
        for gid in ids:
            copy(brainslug_dol, f"alternative_dols/{gid}.dol")

    manifest = {
        "module": "maizo-hid.mod",
        "module_sha256": hashlib.sha256(mod.read_bytes()).hexdigest(),
        "games": ids,
        "alternative_dols": bool(brainslug_dol and ids),
        "files": sorted(written),
        "tested_on_real_wii": False,
    }
    (out / "maizo").mkdir(parents=True, exist_ok=True)
    (out / "maizo/BRAINSLUG_HID_MANIFEST.json").write_text(
        json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
        encoding="utf-8")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, required=True,
                        help="raiz do SD/USB (pasta de destino)")
    parser.add_argument("--mod", type=Path,
                        default=ROOT / "integrations/brainslug_hid/bin/maizo-hid.mod",
                        help="maizo-hid.mod compilado")
    parser.add_argument("--brainslug-dol", type=Path,
                        help="boot.dol do Brainslug para alternative_dols/")
    parser.add_argument("--game", action="append", default=[],
                        metavar="GAMEID6",
                        help="game ID de 6 caracteres (repetivel)")
    args = parser.parse_args()
    manifest = pack(args.out, args.mod, args.brainslug_dol, args.game)
    print(f"PASS brainslug pack: {len(manifest['files'])} arquivos, "
          f"jogos={manifest['games'] or 'global'}")
    if not manifest["alternative_dols"]:
        print("AVISO: sem alternative_dols (passe --brainslug-dol e --game) "
              "o USB Loader GX nao chama o Brainslug por jogo.")


if __name__ == "__main__":
    main()
