#!/usr/bin/env python3
"""Prepare the MaizoWii platform icons (9 systems, one visual family).

PS1/SNES/NES/GBA/GB come from KyleBing's CC BY 4.0 collection;
Wii, GameCube, Media and Homebrew are drawn locally as vector-style
artwork (the upstream set has no Wii portrait, its GameCube image
showed a handheld, and text-in-a-box "Wii"/"HB" placeholders were
not final art). Local icons are supersampled 4x and downscaled so
edges are anti-aliased at tile size and at tiny topbar size alike.

Downloads happen on CI or a PC, NEVER on the Wii rendering thread.
Output is native MZG1/YUYV-compatible cache (128x176, GX tiled RGBA8).
All supplied icons retain their original proportions.
"""
import argparse
import io
import struct
from pathlib import Path
import urllib.request

from PIL import Image, ImageDraw, ImageOps
from build_cover_cache import pack_rgba, W, H

REV = "b4facf0720a0bfaa8befc8234d714b29141f3b99"
BASE = ("https://raw.githubusercontent.com/KyleBing/retro-game-console-icons/"
        + REV + "/series_trimui/300w@1x/")
# Current KyleBing collection has no Nintendo Wii portrait.
ICONS = {
    "IPS1": "PS", "ISNES": "SFC",
    "INES": "FC", "IGBA": "GBA", "IGB": "GB",
}
# Drawn locally, never downloaded: Wii, GameCube, Media, Homebrew.
LOCAL_ICONS = ("IWII", "IGC2", "IMEDIA", "IHB")

def background():
    canvas = Image.new("RGBA", (W, H))
    p = canvas.load()
    for y in range(H):
        for x in range(W):
            tone = int(23 + 11 * y / H + (W // 2 - abs(x - W // 2)) / 35)
            p[x, y] = (tone, tone + 5, tone + 12, 255)
    return canvas

SS = 4  # supersampling factor for locally drawn icons

def _canvas():
    return Image.new("RGBA", (200 * SS, 200 * SS), (0, 0, 0, 0))

def _finish(im):
    return im.resize((200, 200), Image.Resampling.LANCZOS)

def _wii(silhouette=False):
    """Vertical white home console on its stand, glowing disc slot.
    Original drawing; no logo or brand text."""
    im = _canvas(); d = ImageDraw.Draw(im); k = SS
    body = (239, 245, 249, 255) if silhouette else (232, 238, 243, 255)
    side = (203, 214, 224, 255) if silhouette else (188, 201, 213, 255)
    dark = (44, 64, 88, 255)
    glow = (96, 200, 255, 255)
    # Stand: flat foot + neck.
    d.rounded_rectangle((52*k, 168*k, 150*k, 180*k), radius=5*k, fill=side)
    d.rectangle((92*k, 156*k, 112*k, 170*k), fill=side)
    # Body with a hint of side face (slight perspective).
    d.polygon([(118*k, 22*k), (140*k, 34*k), (140*k, 158*k), (118*k, 168*k)],
              fill=side)
    d.rounded_rectangle((58*k, 20*k, 120*k, 170*k), radius=9*k, fill=body,
                        outline=dark, width=3*k)
    d.line([(120*k, 24*k), (140*k, 36*k)], fill=dark, width=3*k)
    d.line([(140*k, 36*k), (140*k, 156*k)], fill=dark, width=3*k)
    # Disc slot: dark groove with the signature light strip.
    d.rounded_rectangle((72*k, 38*k, 84*k, 140*k), radius=6*k, fill=dark)
    d.rounded_rectangle((76*k, 42*k, 80*k, 136*k), radius=2*k, fill=glow)
    # Power / reset dots and a subtle front seam.
    d.ellipse((96*k, 44*k, 108*k, 56*k), outline=dark, width=3*k)
    d.ellipse((99*k, 47*k, 105*k, 53*k), fill=glow)
    d.ellipse((97*k, 66*k, 107*k, 76*k), outline=dark, width=3*k)
    d.line([(64*k, 150*k), (114*k, 150*k)], fill=side, width=3*k)
    return _finish(im)

def _media(silhouette=False):
    """Film strip with a play triangle: videos and music."""
    im = _canvas(); d = ImageDraw.Draw(im); k = SS
    body = (239, 245, 249, 255) if silhouette else (38, 52, 72, 255)
    hole = (44, 64, 88, 255) if silhouette else (226, 233, 238, 255)
    accent = (96, 200, 255, 255) if silhouette else (64, 190, 160, 255)
    d.rounded_rectangle((34*k, 26*k, 166*k, 174*k), radius=12*k, fill=body)
    for y in (40, 72, 104, 136):
        for x in (46, 140):
            d.rounded_rectangle((x*k, y*k, (x+14)*k, (y+20)*k),
                                radius=3*k, fill=hole)
    d.polygon([(82*k, 62*k), (82*k, 138*k), (128*k, 100*k)], fill=accent)
    return _finish(im)

def _homebrew(silhouette=False):
    """House with a gamepad door: homebrew that lives on the console."""
    im = _canvas(); d = ImageDraw.Draw(im); k = SS
    body = (239, 245, 249, 255) if silhouette else (232, 238, 243, 255)
    roof = (239, 245, 249, 255) if silhouette else (64, 150, 110, 255)
    dark = (44, 64, 88, 255)
    accent = (96, 200, 255, 255) if silhouette else (64, 190, 160, 255)
    # Roof + walls.
    d.polygon([(100*k, 24*k), (172*k, 86*k), (152*k, 86*k), (100*k, 42*k),
               (48*k, 86*k), (28*k, 86*k)], fill=roof)
    d.rounded_rectangle((48*k, 78*k, 152*k, 172*k), radius=8*k, fill=body,
                        outline=dark, width=3*k)
    # Gamepad as the door: rounded body, d-pad cross, two buttons.
    d.rounded_rectangle((66*k, 112*k, 134*k, 150*k), radius=16*k, fill=dark)
    d.rectangle((78*k, 124*k, 84*k, 140*k), fill=body)
    d.rectangle((72*k, 128*k, 90*k, 134*k), fill=body)
    d.ellipse((112*k, 120*k, 122*k, 130*k), fill=accent)
    d.ellipse((122*k, 132*k, 132*k, 142*k), fill=accent)
    # Chimney spark: a small plus, the "made at home" mark.
    d.rectangle((138*k, 40*k, 144*k, 58*k), fill=accent)
    d.rectangle((132*k, 46*k, 150*k, 52*k), fill=accent)
    return _finish(im)

def local_icon(name, silhouette=False):
    if name == "IWII":
        return _wii(silhouette)
    if name == "IMEDIA":
        return _media(silhouette)
    if name == "IHB":
        return _homebrew(silhouette)
    raise KeyError(name)


def portrait(name):
    if name == "IGC2":
        # A native vector drawing of the GAMECUBE home console.
        # Versioned key: stale IGC.gxt files on user media showed a handheld.
        # The upstream "NGC" image in series_trimui showed a handheld:
        # never download that ambiguous image for the GameCube carousel.
        im = Image.new("RGBA", (200, 200), (0, 0, 0, 0))
        d = ImageDraw.Draw(im)
        outline = (35, 29, 65, 255)
        d.polygon([(32, 65), (80, 33), (171, 50), (123, 87)],
                  fill=(153, 144, 214, 255))
        d.polygon([(32, 65), (123, 87), (123, 167), (32, 146)],
                  fill=(101, 94, 174, 255))
        d.polygon([(123, 87), (171, 50), (171, 130), (123, 167)],
                  fill=(70, 63, 138, 255))
        d.line([(32,65),(80,33),(171,50),(171,130),(123,167),
                (32,146),(32,65),(123,87),(171,50)], fill=outline, width=4)
        # Four controller ports on the cube's front face.
        for x,y in [(51,93),(85,102),(51,126),(85,135)]:
            d.ellipse((x-11,y-11,x+11,y+11), fill=(30,31,53,255),
                      outline=(195,194,229,255), width=3)
            d.ellipse((x-3,y-3,x+3,y+3),fill=(121,126,166,255))
        d.line([(137,110),(158,96)],fill=(21,23,45,255),width=6)
        d.line([(54,60),(88,50),(141,58)],fill=(212,207,245,255),width=5)
        return im
    if name in ("IWII", "IMEDIA", "IHB"):
        return local_icon(name)
    name = ICONS[name]
    url = BASE + name + ".png"
    request = urllib.request.Request(url, headers={"User-Agent": "MaizoWii/1.0 (+https://github.com/maizon/MaizoWii)"})
    with urllib.request.urlopen(request, timeout=20) as response:
        raw = response.read(2_000_001)
        if len(raw) > 2_000_000:
            raise ValueError("Icon exceeds size limit: " + name)
    with Image.open(io.BytesIO(raw)) as source:
        source.load()
        return source.convert("RGBA")

def transparent_pack(im):
    """GX RGBA8 tiles preserving alpha for true masked topbar icons."""
    px=im.load()
    output=bytearray(b"MZG1"+struct.pack(">HH",W,H))
    for ty in range(0,H,4):
        for tx in range(0,W,4):
            data=[px[tx+x,ty+y] for y in range(4) for x in range(4)]
            for r,g,b,a in data: output.extend((a,r))
            for r,g,b,a in data: output.extend((g,b))
    return bytes(output)

def render_icon(code, transparent=False):
    canvas = Image.new("RGBA",(W,H),(0,0,0,0)) if transparent else background()
    if transparent and code in ("IWII", "IMEDIA", "IHB"):
        # Tiny topbar sprite: light silhouette of the same artwork,
        # no card baked into the alpha.
        original = local_icon(code, silhouette=True)
    else:
        original = portrait(code)
    fitted = ImageOps.contain(original, (112, 148), Image.Resampling.LANCZOS)
    canvas.alpha_composite(fitted, ((W - fitted.width)//2, (H - fitted.height)//2))
    return transparent_pack(canvas) if transparent else pack_rgba(canvas)

def main():
    p = argparse.ArgumentParser()
    p.add_argument("--out", type=Path, required=True, help="Output maizo/covers folder")
    args = p.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for code in (*LOCAL_ICONS, *ICONS):
        for transparent in (False,True):
            asset=("T" if transparent else "I")+code[1:]
            dest = args.out / (asset + ".gxt")
            data = render_icon(code,transparent)
            tmp = dest.with_suffix(".part")
            tmp.write_bytes(data)
            tmp.replace(dest)
            print("ICON", asset, len(data))
    license_file = args.out.parent / "SYSTEM_ICONS_CREDITS.txt"
    license_file.write_text(
        "MAIZO original UI adaptation of retro-game-console-icons by KyleBing.\n"
        "https://github.com/KyleBing/retro-game-console-icons\n"
        "Source revision: " + REV + "\n"
        "Source images (all except Wii): CC BY 4.0; attribution required.\n"
        "https://creativecommons.org/licenses/by/4.0/\n"
        "Modified by Maizo: resized, padded, composited and packed to native MZG1.\n"
        "Wii, GameCube, Media and Homebrew images: locally drawn original icons.\n",
        encoding="utf-8",
    )

if __name__ == "__main__":
    main()
