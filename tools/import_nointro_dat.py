#!/usr/bin/env python3
"""Import official DAT metadata into Maizo's offline title database.

Only text names/metadata are processed: game ROM content is never
downloaded or read. Output is titles.tsv v2 (CP-10/CP-11):

  #MAIZODB2<TAB>version=2<TAB>source=<fonte><TAB>date=YYYY-MM-DD<TAB>records=N
  SYSTEM<TAB>KEY<TAB>TITLE<TAB>YEAR<TAB>REGION<TAB>PUBLISHER<TAB>GENRE<TAB>PLAYERS<TAB>DESCRIPTION

The frontend also reads legacy v1 rows (5 columns). Source/date are
declared by the user (--source/--date) or taken from the DAT header;
nothing is invented when they are absent.
Usage: python3 tools/import_nointro_dat.py SNES your-dat.xml --out titles.tsv
"""
import argparse
import datetime
import re
from pathlib import Path
import xml.etree.ElementTree as ET

SYSTEMS = ("WII", "GC", "PS1", "SNES", "NES", "GBA", "GB")
REGIONS = (("USA", "USA"), ("Europe", "EUROPA"), ("Japan", "JAPAO"),
           ("Brazil", "BRASIL"), ("World", "MUNDO"))
EMPTY = ("", "", "", "", "", "", "", "")


def clean(value):
    return (value or "").replace("\t", " ").replace("\r", " ") \
        .replace("\n", " ").strip()


def _field(elem, name):
    """Attribute or child element text (DAT dialects vary)."""
    value = clean(elem.attrib.get(name, ""))
    if value:
        return value
    child = elem.find(name)
    return clean(child.text if child is not None else "")


def dat_header(source):
    """(name, version) from the DAT <header>, empty when absent."""
    name = version = ""
    for _event, elem in ET.iterparse(source, events=("end",)):
        if elem.tag == "header":
            name = _field(elem, "name")
            version = _field(elem, "version")
            elem.clear()
            break
        elem.clear()
    return name, version


def import_dat(system, source):
    """{(system, key): (title, year, region, publisher, genre,
    players, description)} for every ROM name in the DAT, including
    names equal to the official title (metadata still applies)."""
    result = {}
    for _event, elem in ET.iterparse(source, events=("end",)):
        if elem.tag not in ("game", "machine"):
            continue
        title = clean(elem.attrib.get("name", ""))
        if not title:
            elem.clear()
            continue
        area = next((label for key, label in REGIONS
                     if f"({key})" in title), "")
        year = _field(elem, "year")
        year = year if re.fullmatch(r"19\d\d|20\d\d", year) else ""
        publisher = _field(elem, "publisher") or _field(elem, "manufacturer")
        genre = _field(elem, "genre")
        players = _field(elem, "players")
        players = players if re.fullmatch(r"[0-8]", players) else ""
        description = _field(elem, "description")
        if description.casefold() == title.casefold():
            description = ""  # redundant with the title itself
        record = (title, year, area, publisher, genre, players,
                  description)
        for rom in elem.findall("rom"):
            filename = clean(rom.attrib.get("name", ""))
            if not filename:
                continue
            key = Path(filename).stem
            if key:
                result[(system, key)] = record
        elem.clear()
    return result


def read_titles(path):
    """Existing titles.tsv (v1 or v2) as import_dat-shaped records."""
    records = {}
    if not path.exists():
        return records
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("#"):
            continue
        bits = line.split("\t")
        if len(bits) >= 3 and bits[0] in SYSTEMS:
            values = tuple(bits[2:9]) + EMPTY
            records[(bits[0], bits[1])] = values[:7]
    return records


def write_titles(out, records, source="", date=""):
    """Atomic v2 write with the versioned header (CP-11)."""
    header = ["#MAIZODB2", "version=2"]
    if source:
        header.append(f"source={clean(source)}")
    if date:
        header.append(f"date={clean(date)}")
    header.append(f"records={len(records)}")
    tmp = out.with_suffix(out.suffix + ".part")
    with tmp.open("w", encoding="utf-8", newline="\n") as fh:
        fh.write("\t".join(header) + "\n")
        for (system, key), values in sorted(records.items()):
            row = (system, key) + tuple(values) + EMPTY
            fh.write("\t".join(map(clean, row[:9])) + "\n")
    tmp.replace(out)
    return len(records)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("system", choices=SYSTEMS)
    p.add_argument("dat", type=Path)
    p.add_argument("--out", type=Path, default=Path("titles.tsv"))
    p.add_argument("--source", default="",
                   help="declared database source (default: DAT header)")
    p.add_argument("--date", default="",
                   help="declared database date YYYY-MM-DD "
                        "(default: today, the import date)")
    args = p.parse_args()
    records = read_titles(args.out)
    records.update(import_dat(args.system, args.dat))
    source = args.source
    if not source:
        name, version = dat_header(args.dat)
        source = f"{name} {version}".strip()
    date = args.date or datetime.date.today().isoformat()
    count = write_titles(args.out, records, source=source, date=date)
    print(f"Maizo offline title records: {count} -> {args.out}")


if __name__ == "__main__":
    main()
