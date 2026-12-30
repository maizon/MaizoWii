#!/usr/bin/env python3
"""PF-08: DOL size / MEM1 / MEM2 / launch-cost budget table.

Parses the big-endian DOL header exactly like the production
validator (source/hostile_guard.c mz_dol_parse): section file ranges
against the real file size, load ranges against MEM1
(0x80000000..0x81800000) and MEM2 (0x90000000..0x94000000), entry
inside a text section. Emits the release-artifact table (Markdown
or JSON) and exits non-zero when a module is invalid or over a
declared budget, so CI/release packaging can gate on it.

Launch time: --measure-read times reading+hashing the file ON THE
HOST. That is a relative size proxy only, never a Wii launch time;
the column is labelled host_read_ms so nobody mistakes it.
"""
import argparse, hashlib, json, struct, sys, time
from pathlib import Path

MEM1 = (0x80000000, 0x81800000)
MEM2 = (0x90000000, 0x94000000)
MAX_DOL = 12 * 1024 * 1024  # same cap launch.c enforces


def parse_dol(data: bytes, file_size: int) -> dict:
    row = {"ok": False, "error": "", "entry": 0, "sections": 0,
           "text_bytes": 0, "data_bytes": 0, "bss_bytes": 0,
           "mem1_bytes": 0, "mem2_bytes": 0}
    if file_size == 0:
        row["error"] = "empty"; return row
    if file_size < 0x100 or len(data) < 0x100:
        row["error"] = "truncated header"; return row
    if file_size > MAX_DOL:
        row["error"] = "over 12 MiB launch cap"; return row
    be = lambda off: struct.unpack_from(">I", data, off)[0]
    row["entry"] = be(0xE0)
    if not (0x80003F00 <= row["entry"] < MEM2[1]):
        row["error"] = "entry out of range"; return row
    entry_in_text = False
    for i in range(18):
        text, idx = i < 7, i if i < 7 else i - 7
        off = be((0x00 if text else 0x1C) + idx * 4)
        addr = be((0x48 if text else 0x64) + idx * 4)
        size = be((0x90 if text else 0xAC) + idx * 4)
        if not size:
            continue
        if off < 0x100 or off + size > file_size:
            row["error"] = "section past EOF"; return row
        if addr < 0x80003F00 or not (
                MEM1[0] <= addr and addr + size <= MEM1[1] or
                MEM2[0] <= addr and addr + size <= MEM2[1]):
            row["error"] = "section outside MEM1/MEM2"; return row
        row["sections"] += 1
        row["text_bytes" if text else "data_bytes"] += size
        row["mem2_bytes" if addr >= MEM2[0] else "mem1_bytes"] += size
        if text and addr <= row["entry"] < addr + size:
            entry_in_text = True
    bss_addr, bss_size = be(0xD8), be(0xDC)
    if bss_size:
        if bss_addr < 0x80003F00 or not (
                MEM1[0] <= bss_addr and bss_addr + bss_size <= MEM1[1] or
                MEM2[0] <= bss_addr and bss_addr + bss_size <= MEM2[1]):
            row["error"] = "bss outside MEM1/MEM2"; return row
        row["bss_bytes"] = bss_size
        row["mem2_bytes" if bss_addr >= MEM2[0] else "mem1_bytes"] += bss_size
    if not row["sections"] or not entry_in_text:
        row["error"] = "entry outside text"; return row
    row["ok"] = True
    return row


def inspect(path: Path, measure_read: bool) -> dict:
    data = path.read_bytes()
    start = time.perf_counter()
    digest = hashlib.sha256(data).hexdigest()
    host_ms = (time.perf_counter() - start) * 1000.0
    row = {"name": path.name, "path": str(path), "size": len(data),
           "sha256": digest}
    if path.suffix.lower() == ".dol":
        row.update(parse_dol(data[:0x100], len(data)))
    else:
        row.update({"ok": len(data) > 0, "error": "" if data else "empty",
                    "entry": 0, "sections": 0, "text_bytes": 0,
                    "data_bytes": 0, "bss_bytes": 0,
                    "mem1_bytes": 0, "mem2_bytes": 0})
    if measure_read:
        row["host_read_ms"] = round(host_ms, 3)
    return row


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("paths", nargs="+", help="DOL files or directories")
    ap.add_argument("--format", choices=("md", "json"), default="md")
    ap.add_argument("--max-dol-mib", type=float, default=12.0)
    ap.add_argument("--max-mem1-mib", type=float, default=24.0)
    ap.add_argument("--max-mem2-mib", type=float, default=64.0)
    ap.add_argument("--measure-read", action="store_true",
                    help="host read+hash ms (size proxy, NOT Wii launch)")
    args = ap.parse_args(argv)

    files = []
    for raw in args.paths:
        p = Path(raw)
        if p.is_dir():
            files += sorted(p.rglob("*.dol"))
        elif p.is_file():
            files.append(p)
        else:
            print(f"missing: {raw}", file=sys.stderr)
            return 2
    if not files:
        print("no DOL files found", file=sys.stderr)
        return 2

    rows, failed = [], False
    for f in files:
        row = inspect(f, args.measure_read)
        over = []
        if row["size"] > args.max_dol_mib * 1024 * 1024:
            over.append("DOL")
        if row["mem1_bytes"] > args.max_mem1_mib * 1024 * 1024:
            over.append("MEM1")
        if row["mem2_bytes"] > args.max_mem2_mib * 1024 * 1024:
            over.append("MEM2")
        row["over"] = over
        if not row["ok"] or over:
            failed = True
        rows.append(row)

    if args.format == "json":
        print(json.dumps(rows, indent=1))
    else:
        print("| module | size | MEM1 | MEM2 | bss | sections | sha256 | status |")
        print("|---|---:|---:|---:|---:|---:|---|---|")
        for r in rows:
            status = "OK" if r["ok"] and not r["over"] else \
                ("OVER " + ",".join(r["over"]) if r["over"] else
                 "INVALID: " + r["error"])
            print(f"| {r['name']} | {r['size']} | {r['mem1_bytes']} | "
                  f"{r['mem2_bytes']} | {r['bss_bytes']} | {r['sections']} | "
                  f"{r['sha256'][:12]} | {status} |")
        print(f"\nBudget: DOL <= {args.max_dol_mib} MiB, "
              f"MEM1 <= {args.max_mem1_mib} MiB, "
              f"MEM2 <= {args.max_mem2_mib} MiB. "
              "MEM1/MEM2 = section+bss load bytes from the DOL header.")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
