#!/usr/bin/env python3
"""Sync Wii/GameCube via GameTDB and retro-system cover art via Libretro.

Run on a PC or rooted Android with an attached FAT32 storage volume:
python3 tools/cover_sync.py /media/WII --region US
python3 tools/build_cover_cache.py /media/WII/maizo/covers
"""
import argparse
import json
import pathlib
import re
import time
import urllib.request
import urllib.parse

PNG = b"\x89PNG\r\n\x1a\n"
ID = re.compile(rb"[A-Za-z0-9]{6}")
FOLDER_ID = re.compile(r"\[([A-Za-z0-9]{6})\]")

def images(root, kind):
    """Return ID6 keys without downloading or processing game data."""
    seen = set()
    if kind == "gc":
        candidates = root.rglob("*")
        formats = {".iso", ".gcm", ".ciso"}
    else:
        candidates = root.rglob("*")
        formats = {".iso", ".wbfs"}
    for p in candidates:
        if not p.is_file() or p.suffix.lower() not in formats:
            continue
        code = None
        if kind == "wii":
            match = FOLDER_ID.search(p.parent.name)
            if match:
                code = match.group(1).encode()
            elif ID.fullmatch(p.stem.encode("ascii", "ignore")):
                code = p.stem.encode("ascii")
        if code is None and kind == "wii" and p.suffix.lower() == ".wbfs":
            # Genuine WBFS: six-byte Wii disc ID at 0x200, not at offset 0.
            try:
                with p.open("rb") as f:
                    if f.read(4) == b"WBFS":
                        f.seek(0x200)
                        code = f.read(6)
            except OSError:
                continue
        if code is None and p.suffix.lower() in (".iso", ".gcm"):
            try:
                with p.open("rb") as f:
                    code = f.read(6)
            except OSError:
                continue
        # A CISO header is not a GameCube disc ID; don't invent a title key.
        if code and ID.fullmatch(code):
            key = code.decode("ascii").upper()
            if key not in seen:
                seen.add(key)
                yield key

def download(url, dest):
    request = urllib.request.Request(url, headers={
        "User-Agent": "MAIZO-Wii-CoverSync/0.2 (https://github.com/maizon/MaizoWii)"
    })
    with urllib.request.urlopen(request, timeout=15) as response:
        if response.status != 200:
            return False
        data = response.read(2_000_001)
    if len(data) > 2_000_000 or not data.startswith(PNG):
        return False
    tmp = dest.with_suffix(".part")
    tmp.write_bytes(data)
    tmp.replace(dest)
    return True

# Public Libretro thumbnail library repo names (verified, master / Named_Boxarts).
LIBRETRO = {
    "ps1": ("Sony_-_PlayStation", ("ps1", "wiisxrx/isos", "roms/ps1"),
            (".cue", ".iso", ".img", ".bin", ".pbp")),
    "snes": ("Nintendo_-_Super_Nintendo_Entertainment_System",
             ("snes9xgx/roms", "roms/snes"), (".sfc", ".smc", ".fig", ".zip")),
    "nes": ("Nintendo_-_Nintendo_Entertainment_System",
            ("fceugx/roms", "roms/nes"), (".nes", ".fds", ".unf", ".zip")),
    "gba": ("Nintendo_-_Game_Boy_Advance",
            ("vbagx/roms", "roms/gba"), (".gba",)),
    "gb": ("Nintendo_-_Game_Boy",
           ("vbagx/roms", "roms/gb"), (".gb",)),
    "gbc": ("Nintendo_-_Game_Boy_Color",
            ("vbagx/roms", "roms/gb"), (".gbc",)),
}

def cover_key(name):
    """Match the firmware's cover key canonicalizer for games without disc IDs."""
    buf = []
    for ch in name.upper().replace("_", " "):
        if ("A" <= ch <= "Z") or ("0" <= ch <= "9"):
            buf.append(ch)
        elif ch == " " and buf and buf[-1] != "-":
            buf.append("-")
    return "".join(buf).rstrip("-")[:119]

_REGION_TAGS = {"USA": "USA", "U": "USA", "US": "USA", "NTSC-U": "USA",
                "EUROPE": "Europe", "EUR": "Europe", "E": "Europe",
                "PAL": "Europe", "JAPAN": "Japan", "J": "Japan",
                "JP": "Japan", "BRAZIL": "Brazil", "BR": "Brazil",
                "WORLD": "World"}


def titles_for_lookup(name):
    """CP-02 mirror of mz_title_candidates: exact name, then the
    declared region/disc normalized, other regions, bare base.
    Only tags declared in the ROM name are normalized (region,
    revision, disc, hack/translation); nothing is guessed."""
    name = re.sub(r"\s+", " ", name.replace("_", " ")).strip()
    region = disc = None
    base = name
    for tag in re.findall(r"[\(\[]([^\]\)]*)[\)\]]", name):
        upper = tag.strip().upper()
        if upper in _REGION_TAGS and region is None:
            region = _REGION_TAGS[upper]
        m = re.fullmatch(r"(?:DISC|DISK|CD)\s*([1-9])", upper)
        if m:
            disc = m.group(1)
    base = re.sub(r"\s*[\(\[][^\]\)]*[\)\]]", "", base).strip()
    base = re.sub(r"\s+-\s+(?:CD|DISC|DISK)\s*[1-9]$", "", base,
                  flags=re.I).strip()
    versions = [name]
    regions = [region] if region else []
    regions += [r for r in ("USA", "Europe", "Japan") if r != region]
    for reg in regions:
        if disc:
            versions.append(f"{base} ({reg}) (Disc {disc})")
        versions.append(f"{base} ({reg})")
    if disc:
        versions.append(f"{base} (Disc {disc})")
    versions.append(base)
    return list(dict.fromkeys(t for t in versions if t))[:10]


_LOCK_SYSTEMS = {0: "wii", 1: "gc", 2: "ps1", 3: "snes", 4: "nes",
                 5: "gba", 6: "gb", 7: "media", 8: "hb"}


def load_locked_keys(device):
    """CP-14: {(folder, KEY)} from maizo/covers/locked.tsv; batch
    sync never overwrites a cover the user locked in the frontend."""
    locked = set()
    registry = device / "maizo" / "covers" / "locked.tsv"
    try:
        lines = registry.read_text(encoding="utf-8").splitlines()
    except OSError:
        return locked
    for line in lines:
        bits = line.split("\t")
        if len(bits) >= 2 and bits[0].isdigit():
            folder = _LOCK_SYSTEMS.get(int(bits[0]))
            if folder and bits[1]:
                locked.add((folder, bits[1].upper()))
    return locked

def named_roms(device, system):
    """Yield (cover_key, source title) for supported formats, unique by key."""
    _, paths, extensions = LIBRETRO[system]
    seen = set()
    for folder in paths:
        root = device / folder
        if not root.is_dir():
            continue
        for p in root.rglob("*"):
            if not p.is_file() or p.suffix.lower() not in extensions:
                continue
            if system == "ps1" and p.suffix.lower() == ".bin" and p.with_suffix(".cue").is_file():
                continue
            title = p.stem
            key = cover_key(title)
            if not key or key in seen:
                continue
            seen.add(key)
            yield key, title

def fetch_libretro(repo, title, dest):
    for candidate in titles_for_lookup(title):
        encoded = urllib.parse.quote(candidate + ".png", safe="")
        url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Boxarts/{encoded}"
        try:
            if download(url, dest):
                return True
        except (OSError, ValueError):
            pass
    return False

def main():
    p = argparse.ArgumentParser()
    p.add_argument("device", type=pathlib.Path, help="USB or SD FAT32 root")
    p.add_argument("--region", default="US", choices=["US","EN","FR","DE","ES","IT","JP","BR"])
    p.add_argument("--limit", type=int, default=150)
    p.add_argument("--systems", choices=["all", "gc", "wii", *LIBRETRO], default="all")
    p.add_argument("--convert", action="store_true",
                   help="Also prepare native .gxt for MaizoWii in one pass (requires Pillow)")
    a = p.parse_args()
    out = a.device / "maizo" / "covers"
    out.mkdir(parents=True, exist_ok=True)
    locked = load_locked_keys(a.device)
    stats = {"downloaded": 0, "existing": 0, "missing": 0}
    pairs = [
        ("gc", a.device / "games"),
        ("gc", a.device / "roms/gamecube"),
        ("wii", a.device / "wbfs"),
        ("wii", a.device / "roms/wii"),
    ]
    for kind, game_root in pairs:
        if a.systems not in ("all", kind) or not game_root.is_dir():
            continue
        (out / kind).mkdir(parents=True, exist_ok=True)
        for key in images(game_root, kind):
            if sum(stats.values()) >= a.limit:
                break
            target = out / kind / (key + ".png")
            if (kind, key.upper()) in locked:
                stats["existing"] += 1
                continue
            if target.exists() or target.with_suffix(".gxt").exists():
                stats["existing"] += 1
                continue
            success = False
            for region in dict.fromkeys((a.region, "US")):
                url = f"https://art.gametdb.com/{kind}/cover/{region}/{key}.png"
                try:
                    if download(url, target):
                        success = True
                        break
                except (OSError, ValueError) as exc:
                    print(f"WARN {kind}/{key}/{region}: {exc}")
            stats["downloaded" if success else "missing"] += 1
            print(f"{kind.upper()} {key}: {'OK' if success else 'not found'}")
            time.sleep(0.15)
    for system, (repo, _, _) in LIBRETRO.items():
        if a.systems not in ("all", system):
            continue
        # Game Boy Color shares MAIZO's GB system tab and cover folder.
        folder = "gb" if system == "gbc" else system
        (out / folder).mkdir(parents=True, exist_ok=True)
        for key, title in named_roms(a.device, system):
            if sum(stats.values()) >= a.limit:
                break
            target = out / folder / (key + ".png")
            if (folder, key.upper()) in locked:
                stats["existing"] += 1
                continue
            if target.exists() or target.with_suffix(".gxt").exists():
                stats["existing"] += 1
                continue
            success = fetch_libretro(repo, title, target)
            stats["downloaded" if success else "missing"] += 1
            print(f"{system.upper()} {title}: {'OK' if success else 'not found'}")
            time.sleep(0.1)
    # CP-03: homebrew icon.png and media sidecar posters become
    # covers/hb|media/<KEY>.png (converted to .gxt with --convert).
    # Locked covers are never overwritten.
    for app in sorted((a.device / "apps").glob("*")):
        icon = app / "icon.png"
        if not icon.is_file():
            continue
        key = cover_key(app.name)
        target = out / "hb" / (key + ".png")
        if ("hb", key.upper()) in locked or target.exists():
            stats["existing"] += 1
            continue
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(icon.read_bytes())
        stats["downloaded"] += 1
    for folder_name in ("videos", "movies", "media"):
        root = a.device / folder_name
        if not root.is_dir():
            continue
        for poster in sorted(root.rglob("*.png")):
            if poster.name.lower() in ("poster.png", "folder.png",
                                       "cover.png"):
                continue
            key = cover_key(poster.stem)
            target = out / "media" / (key + ".png")
            if ("media", key.upper()) in locked or target.exists():
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_bytes(poster.read_bytes())
            stats["downloaded"] += 1
    if a.convert:
        from PIL import Image
        from build_cover_cache import pack_rgba, height_for_system
        converted = 0
        errors = 0
        for src in sorted(out.rglob("*.png")):
            dest = src.with_suffix(".gxt")
            if dest.is_file() and dest.stat().st_mtime >= src.stat().st_mtime:
                continue
            try:
                with Image.open(src) as img:
                    binary = pack_rgba(img, height_for_system(src.parent.name.lower()))
                # Atomic file replacement on FAT32: partial cached art is
                # never mistaken for a valid MZG1 image by the frontend.
                tmp = dest.with_suffix(".gxt.part")
                tmp.write_bytes(binary)
                tmp.replace(dest)
                converted += 1
            except (OSError, ValueError) as exc:
                print(f"WARN cover conversion {src}: {exc}")
                errors += 1
        stats["converted"] = converted
        stats["conversion_errors"] = errors
    print(json.dumps(stats,indent=2))

if __name__ == "__main__":
    main()
