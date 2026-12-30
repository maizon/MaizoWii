#!/usr/bin/env python3
"""ES-03: validate docs/REGISTRO_CRASHES.md.

Every known DSI/crash gets an entry with an owner and a state; an
open crash without an explicit decision fails the check. Usage:
  crash_registry.py [docs/REGISTRO_CRASHES.md]
"""
from pathlib import Path
import re, sys

REQUIRED = ("modulo", "stack", "elf", "addr2line", "estado", "dono", "decisao")
STATES = {"corrigido", "nao-reproduz", "aberto-com-decisao"}


def parse(text: str):
    entries = []
    for chunk in re.split(r"(?m)^## ", text)[1:]:
        lines = chunk.splitlines()
        entry = {"id": lines[0].strip()}
        for line in lines[1:]:
            m = re.match(r"- ([a-z0-9]+):\s*(.*)$", line.strip())
            if m:
                entry[m.group(1)] = m.group(2).strip()
        entries.append(entry)
    return entries


def validate(text: str):
    problems = []
    entries = parse(text)
    if not entries:
        problems.append("registro vazio")
    for e in entries:
        for field in REQUIRED:
            if not e.get(field) or e[field] == "-":
                problems.append(f"{e['id']}: campo '{field}' vazio")
        if e.get("estado") not in STATES:
            problems.append(
                f"{e['id']}: estado '{e.get('estado')}' invalido "
                f"(use {sorted(STATES)}; aberto sem decisao nao passa)")
        if e.get("stack") and not re.search(r"\b[0-9a-fA-F]{8}\b", e["stack"]):
            problems.append(f"{e['id']}: stack sem endereco hex de 8 digitos")
        if e.get("estado") == "corrigido" and "resolv" not in e.get("addr2line", ""):
            problems.append(f"{e['id']}: corrigido exige addr2line resolvido")
    return entries, problems


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    path = Path(argv[0]) if argv else \
        Path(__file__).resolve().parents[1] / "docs/REGISTRO_CRASHES.md"
    entries, problems = validate(path.read_text(encoding="utf-8"))
    for p in problems:
        print("ERRO:", p, file=sys.stderr)
    if problems:
        return 1
    print(f"{path}: {len(entries)} crash(es) registrado(s), todos com "
          f"dono, estado e decisao/resolucao")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
