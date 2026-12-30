#!/usr/bin/env python3
"""Frente C: RD-11/HB-05 update core, RD-10 download limits, ES-14 fuzz.

Host only. No network is touched and nothing downloaded is executed:
the update core verifies bytes/files already on disk (SHA-256 + size +
channel + version), stages them next to the target, swaps with a
backup, and can roll back. There is NO signature scheme yet -- the
manifest hash is only as trustworthy as the HTTPS fetch of the
manifest itself, and these tests assert we never claim otherwise.
"""
from pathlib import Path
import ctypes, hashlib, os, random, shutil, struct, subprocess, tempfile
import unittest, zlib

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ["sha256.c", "download_guard.c", "update_core.c", "safe_parse.c",
           "ps1_cue.c", "hostile_guard.c", "cover_transport.c"]


def png_bytes(w=2, h=2, extra=b"", ihdr_crc_ok=True, trailing=b"",
              color=6, depth=8, idat=True, iend=True):
    def chunk(tag, data, crc_ok=True):
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        if not crc_ok:
            crc ^= 0xFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)
    raw = b"".join(b"\x00" + b"\x10\x20\x30\xff" * w for _ in range(h))
    out = b"\x89PNG\r\n\x1a\n"
    out += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, depth, color, 0, 0, 0),
                 ihdr_crc_ok)
    out += extra
    if idat:
        out += chunk(b"IDAT", zlib.compress(raw))
    if iend:
        out += chunk(b"IEND", b"")
    return out + trailing


class FrenteCBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which("gcc") or shutil.which("cc")
        if not cc:
            raise unittest.SkipTest("host C compiler unavailable")
        cls.cc = cc
        cls.temp = tempfile.TemporaryDirectory()
        libpath = Path(cls.temp.name) / "libfrentec.so"
        subprocess.run(
            [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
             "-I", str(ROOT / "include")] +
            [str(ROOT / "source" / s) for s in SOURCES] +
            ["-o", str(libpath)],
            check=True, capture_output=True, text=True)
        cls.lib = ctypes.CDLL(str(libpath))
        L = cls.lib
        L.maizo_sha256_hex.argtypes = [ctypes.c_char_p, ctypes.c_size_t,
                                       ctypes.c_char_p]
        L.maizo_sha256_hex.restype = ctypes.c_int
        L.maizo_dl_url_ok.argtypes = [ctypes.c_char_p, ctypes.c_void_p]
        L.maizo_dl_url_ok.restype = ctypes.c_int
        L.maizo_dl_redirect_ok.argtypes = [ctypes.c_char_p, ctypes.c_char_p,
                                           ctypes.c_uint, ctypes.c_void_p]
        L.maizo_dl_redirect_ok.restype = ctypes.c_int
        L.maizo_dl_cover_policy.restype = ctypes.c_void_p
        L.maizo_dl_update_policy.restype = ctypes.c_void_p
        L.maizo_dl_png_ok.argtypes = [ctypes.c_char_p, ctypes.c_size_t,
                                      ctypes.POINTER(ctypes.c_uint),
                                      ctypes.POINTER(ctypes.c_uint)]
        L.maizo_dl_png_ok.restype = ctypes.c_int
        L.maizo_dl_content_length_ok.argtypes = [ctypes.c_longlong,
                                                 ctypes.c_size_t]
        L.maizo_dl_content_length_ok.restype = ctypes.c_int
        L.maizo_update_parse_version.argtypes = [ctypes.c_char_p,
                                                 ctypes.POINTER(ctypes.c_uint)]
        L.maizo_update_parse_version.restype = ctypes.c_int
        L.maizo_parse_cue_tracks.argtypes = [ctypes.c_char_p, ctypes.c_size_t,
                                             ctypes.c_void_p, ctypes.c_int]
        L.maizo_parse_cue_tracks.restype = ctypes.c_int
        L.maizo_cue_track_name_ok.argtypes = [ctypes.c_char_p]
        L.maizo_cue_track_name_ok.restype = ctypes.c_int
        L.maizo_probe_ps1_image.argtypes = [ctypes.c_char_p, ctypes.c_char_p,
                                            ctypes.c_size_t]
        L.maizo_probe_ps1_image.restype = ctypes.c_int

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def sha_hex(self, data):
        out = ctypes.create_string_buffer(65)
        ok = self.lib.maizo_sha256_hex(data, len(data), out)
        return ok, out.value.decode()

    def manifest_text(self, payload, **over):
        fields = {
            "maizo-update": "1",
            "target": "maizowii",
            "channel": "stable",
            "version": "1.2.0",
            "url": "https://github.com/maizon/MaizoWii/releases/download/"
                   "v1.2.0/boot.dol",
            "size": str(len(payload)),
            "sha256": hashlib.sha256(payload).hexdigest(),
        }
        fields.update(over)
        return "".join(f"{k}={v}\n" for k, v in fields.items() if v is not None)


class Sha256Tests(FrenteCBase):
    def test_known_vectors(self):
        self.assertEqual(self.sha_hex(b""),
                         (1, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934"
                             "ca495991b7852b855"))
        self.assertEqual(self.sha_hex(b"abc")[1],
                         hashlib.sha256(b"abc").hexdigest())
        big = bytes(range(256)) * 4096  # 1 MiB, multi-block
        self.assertEqual(self.sha_hex(big)[1],
                         hashlib.sha256(big).hexdigest())


class DownloadGuardTests(FrenteCBase):
    def url_ok(self, url, policy=None):
        pol = policy or self.lib.maizo_dl_cover_policy()
        return self.lib.maizo_dl_url_ok(url.encode(), pol)

    def test_cover_hosts_https_only(self):
        for good in (
            "https://art.gametdb.com/wii/cover/US/RMCE01.png",
            "https://thumbnails.libretro.com/Nintendo%20-%20Wii/Named_Boxarts/X.png",
            "https://raw.githubusercontent.com/libretro-thumbnails/a/master/b.png",
            "https://ART.GAMETDB.COM/wii/cover/US/RMCE01.png",
            "https://art.gametdb.com:443/wii/cover/US/RMCE01.png",
        ):
            self.assertEqual(self.url_ok(good), 1, good)
        for bad in (
            "http://art.gametdb.com/wii/cover/US/RMCE01.png",
            "https://evil.com/wii/cover/US/RMCE01.png",
            "https://art.gametdb.com.evil.com/x.png",
            "https://art.gametdb.com@evil.com/x.png",
            "https://user:pass@art.gametdb.com/x.png",
            "https://art.gametdb.com:8443/x.png",
            "https://art.gametdb.com./x.png",
            "https://art.gametdb.com/../x.png",
            "https://art.gametdb.com/%2e%2e/x.png",
            "https://art.gametdb.com/x.png#frag",
            "https://art.gametdb.com\\x.png",
            "https://art.gametdb.com/x y.png",
            "ftp://art.gametdb.com/x.png",
            "https://127.0.0.1/x.png",
            "",
        ):
            self.assertEqual(self.url_ok(bad), 0, bad)

    def test_redirect_https_allowlist_and_hops(self):
        pol = self.lib.maizo_dl_update_policy()
        src = b"https://github.com/maizon/MaizoWii/releases/download/v1/boot.dol"
        dst = b"https://release-assets.githubusercontent.com/x/boot.dol"
        self.assertEqual(self.lib.maizo_dl_redirect_ok(src, dst, 1, pol), 1)
        self.assertEqual(self.lib.maizo_dl_redirect_ok(
            src, b"http://release-assets.githubusercontent.com/x", 1, pol), 0)
        self.assertEqual(self.lib.maizo_dl_redirect_ok(
            src, b"https://evil.com/x", 1, pol), 0)
        self.assertEqual(self.lib.maizo_dl_redirect_ok(src, dst, 4, pol), 0)
        self.assertEqual(self.lib.maizo_dl_redirect_ok(src, dst, 0, pol), 0)

    def test_budget_and_content_length(self):
        # Budget struct exercised through the fuzz harness + contracts;
        # content-length policy is direct.
        ok = self.lib.maizo_dl_content_length_ok
        self.assertEqual(ok(100, 1000), 1)
        self.assertEqual(ok(1001, 1000), 0)
        self.assertEqual(ok(0, 1000), 0)
        self.assertEqual(ok(-1, 1000), 1)  # unknown: budget still enforces

    def test_png_validation(self):
        def check(data):
            w, h = ctypes.c_uint(0), ctypes.c_uint(0)
            ok = self.lib.maizo_dl_png_ok(data, len(data),
                                          ctypes.byref(w), ctypes.byref(h))
            return ok, w.value, h.value
        self.assertEqual(check(png_bytes(2, 3)), (1, 2, 3))
        self.assertEqual(check(b"<html>404</html>" + b"x" * 64)[0], 0)
        self.assertEqual(check(png_bytes(0, 2))[0], 0)
        self.assertEqual(check(png_bytes(4096, 2))[0], 0)
        self.assertEqual(check(png_bytes(2048, 2048))[0], 0)  # pixel cap
        self.assertEqual(check(png_bytes(ihdr_crc_ok=False))[0], 0)
        self.assertEqual(check(png_bytes(trailing=b"junk"))[0], 0)
        self.assertEqual(check(png_bytes(idat=False))[0], 0)
        self.assertEqual(check(png_bytes(iend=False))[0], 0)
        self.assertEqual(check(png_bytes(color=1))[0], 0)
        self.assertEqual(check(png_bytes()[:20])[0], 0)  # truncated
        self.assertEqual(check(b"")[0], 0)
        # Chunk length lying past end of buffer.
        lying = png_bytes()[:33] + struct.pack(">I", 10**6) + b"IDAT" + b"xx"
        self.assertEqual(check(lying)[0], 0)


class UpdateCoreTests(FrenteCBase):
    """Manifest/apply/rollback driven through a compiled C harness so
    the struct ABI is exercised exactly as the Wii build sees it."""

    HARNESS = r"""
#include "update_core.h"
#include "download_guard.h"
#include "safe_parse.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long s = ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)s + 1);
    if (!b || fread(b, 1, (size_t)s, f) != (size_t)s) { fclose(f); return NULL; }
    fclose(f); b[s] = 0; *n = (size_t)s; return b;
}
int main(int argc, char **argv) {
    char err[160] = {0};
    if (argc > 1 && !strcmp(argv[1], "parse")) {
        size_t n; char *t = slurp(argv[2], &n); if (!t) return 9;
        MaizoUpdateManifest m;
        int ok = maizo_update_parse_manifest(t, n, &m, err, sizeof(err));
        printf("ok=%d err=%s", ok, err);
        if (ok) printf(" target=%s version=%s channel=%d size=%llu",
                       m.target, m.version, m.channel, m.size);
        printf("\n"); free(t); return ok ? 0 : 1;
    }
    if (argc > 1 && !strcmp(argv[1], "decide")) {
        size_t n; char *t = slurp(argv[2], &n); if (!t) return 9;
        MaizoUpdateManifest m;
        if (!maizo_update_parse_manifest(t, n, &m, err, sizeof(err))) {
            printf("parse-fail %s\n", err); free(t); return 1;
        }
        printf("decision=%d\n",
               maizo_update_decide(&m, argv[3], atoi(argv[4])));
        free(t); return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "apply")) {
        size_t n; char *t = slurp(argv[2], &n); if (!t) return 9;
        MaizoUpdateManifest m;
        if (!maizo_update_parse_manifest(t, n, &m, err, sizeof(err))) {
            printf("parse-fail %s\n", err); free(t); return 1;
        }
        int ok = maizo_update_apply(&m, argv[3], argv[4], err, sizeof(err));
        printf("ok=%d err=%s\n", ok, err); free(t); return ok ? 0 : 1;
    }
    if (argc > 1 && !strcmp(argv[1], "rollback")) {
        int ok = maizo_update_rollback(argv[2], err, sizeof(err));
        printf("ok=%d err=%s\n", ok, err); return ok ? 0 : 1;
    }
    if (argc > 1 && !strcmp(argv[1], "meta")) {
        size_t n; char *t = slurp(argv[2], &n); if (!t) return 9;
        MaizoMeta m;
        int ok = maizo_parse_meta_xml(t, n, &m);
        printf("ok=%d name=%s|author=%s|version=%s|short=%s\n",
               ok, m.name, m.author, m.version, m.short_description);
        free(t); return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "kv")) {
        size_t n; char *t = slurp(argv[2], &n); if (!t) return 9;
        MaizoKvIter it; maizo_kv_init(&it, t, n);
        char key[64]; unsigned val; int count = 0;
        while (maizo_kv_next(&it, key, sizeof(key), &val)) {
            printf("%s=%u;", key, val); count++;
        }
        printf(" count=%d errors=%u\n", count, it.errors);
        free(t); return 0;
    }
    return 9;
}
"""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        src = Path(cls.temp.name) / "harness.c"
        src.write_text(cls.HARNESS)
        cls.harness = Path(cls.temp.name) / "harness"
        subprocess.run(
            [cls.cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I", str(ROOT / "include"), str(src)] +
            [str(ROOT / "source" / s) for s in SOURCES] +
            ["-o", str(cls.harness)],
            check=True, capture_output=True, text=True)

    def run_h(self, *args):
        r = subprocess.run([str(self.harness), *args],
                           capture_output=True, text=True)
        return r.returncode, (r.stdout + r.stderr).strip()

    def write(self, name, data):
        p = Path(self.temp.name) / name
        p.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(data, bytes):
            p.write_bytes(data)
        else:
            p.write_text(data)
        return str(p)

    def test_manifest_valid_and_rejections(self):
        payload = b"DOL!" * 1024
        good = self.write("m.txt", self.manifest_text(payload))
        rc, out = self.run_h("parse", good)
        self.assertEqual(rc, 0, out)
        self.assertIn("target=maizowii version=1.2.0 channel=0", out)
        bad_cases = {
            "hash curto": {"sha256": "abcd"},
            "hash nao-hex": {"sha256": "z" * 64},
            "canal desconhecido": {"channel": "nightly"},
            "versao ruim": {"version": "1.2"},
            "versao overflow": {"version": "999999999999.0.0"},
            "http": {"url": "http://github.com/x/boot.dol"},
            "host fora": {"url": "https://evil.com/boot.dol"},
            "tamanho zero": {"size": "0"},
            "tamanho gigante": {"size": str(65 * 1024 * 1024)},
            "tamanho texto": {"size": "12abc"},
            "target traversal": {"target": "../maizo"},
            "target maiusculo": {"target": "MaizoWii"},
            "sem sha": {"sha256": None},
            "formato futuro": {"maizo-update": "2"},
            # No signature scheme exists; claiming one must be rejected,
            # never silently trusted.
            "assinatura inventada": {"signature": "deadbeef"},
        }
        for label, over in bad_cases.items():
            with self.subTest(label=label):
                p = self.write("bad.txt", self.manifest_text(payload, **over))
                rc, out = self.run_h("parse", p)
                self.assertEqual(rc, 1, out)
        # Duplicate key and unknown key are rejected too.
        dup = self.manifest_text(payload) + "version=9.9.9\n"
        rc, _ = self.run_h("parse", self.write("dup.txt", dup))
        self.assertEqual(rc, 1)
        unk = self.manifest_text(payload) + "exec=rm\n"
        rc, _ = self.run_h("parse", self.write("unk.txt", unk))
        self.assertEqual(rc, 1)
        # CRLF manifest is fine.
        crlf = self.manifest_text(payload).replace("\n", "\r\n")
        rc, out = self.run_h("parse", self.write("crlf.txt", crlf))
        self.assertEqual(rc, 0, out)

    def test_channel_and_version_decision(self):
        payload = b"DOL!" * 1024
        stable = self.write("s.txt", self.manifest_text(payload))
        # decision: 0 reject, 1 up-to-date, 2 update available
        self.assertIn("decision=2", self.run_h("decide", stable, "1.1.0", "0")[1])
        self.assertIn("decision=1", self.run_h("decide", stable, "1.2.0", "0")[1])
        self.assertIn("decision=0", self.run_h("decide", stable, "1.3.0", "0")[1])
        test_m = self.write("t.txt", self.manifest_text(
            payload, channel="test", version="1.3.0"))
        # Stable user is never offered the test channel.
        self.assertIn("decision=0", self.run_h("decide", test_m, "1.2.0", "0")[1])
        self.assertIn("decision=2", self.run_h("decide", test_m, "1.2.0", "1")[1])
        # Test user may take a stable release.
        self.assertIn("decision=2", self.run_h("decide", stable, "1.1.0", "1")[1])

    def test_apply_verify_backup_rollback(self):
        d = Path(self.temp.name) / "app"
        d.mkdir(exist_ok=True)
        target = d / "boot.dol"
        staged = d / "boot.dol.part"
        old, new = b"OLD!" * 1024, b"NEW!" * 1024
        target.write_bytes(old)
        staged.write_bytes(new)
        man = self.write("apply.txt", self.manifest_text(new))
        rc, out = self.run_h("apply", man, str(staged), str(target))
        self.assertEqual(rc, 0, out)
        self.assertEqual(target.read_bytes(), new)
        self.assertEqual((d / "boot.dol.maizo-bak").read_bytes(), old)
        self.assertFalse(staged.exists())
        rc, out = self.run_h("rollback", str(target))
        self.assertEqual(rc, 0, out)
        self.assertEqual(target.read_bytes(), old)
        self.assertEqual((d / "boot.dol.maizo-failed").read_bytes(), new)
        # Backup consumed: a second rollback fails without touching target.
        rc, _ = self.run_h("rollback", str(target))
        self.assertEqual(rc, 1)
        self.assertEqual(target.read_bytes(), old)

    def test_apply_rejects_bad_hash_and_cross_dir(self):
        d = Path(self.temp.name) / "app2"
        d.mkdir(exist_ok=True)
        target, staged = d / "boot.dol", d / "boot.dol.part"
        old, new = b"OLD!" * 1024, b"NEW!" * 1024
        target.write_bytes(old)
        staged.write_bytes(b"TAMPERED" * 512)  # same size class, wrong hash
        man = self.write("apply2.txt", self.manifest_text(new))
        rc, out = self.run_h("apply", man, str(staged), str(target))
        self.assertEqual(rc, 1, out)
        self.assertEqual(target.read_bytes(), old)  # untouched
        self.assertFalse((d / "boot.dol.maizo-bak").exists())
        # Staged file must live beside the target (same volume rename).
        other = Path(self.temp.name) / "elsewhere.part"
        other.write_bytes(new)
        rc, _ = self.run_h("apply", man, str(other), str(target))
        self.assertEqual(rc, 1)
        self.assertEqual(target.read_bytes(), old)
        # Non-.dol target is refused.
        staged.write_bytes(new)
        rc, _ = self.run_h("apply", man, str(staged), str(d / "boot.txt"))
        self.assertEqual(rc, 1)

    def test_meta_and_kv_parsers(self):
        meta = self.write("meta.xml",
                          '<?xml version="1.0"?><app><name>MAIZO &amp; Wii</name>'
                          "<coder>maizon</coder><version>1.0</version>"
                          "<short_description> Frontend </short_description></app>")
        rc, out = self.run_h("meta", meta)
        self.assertIn("ok=1 name=MAIZO & Wii|author=maizon|version=1.0"
                      "|short=Frontend", out)
        broken = self.write("meta2.xml", "<app><name>Sem fechar")
        rc, out = self.run_h("meta", broken)
        self.assertIn("ok=0", out)
        kv = self.write("settings.ini",
                        "theme=5\nlixo sem igual\nwii_ios=249\n"
                        "overflow=99999999999999999999\nnegativo=-1\n"
                        "trailing=3abc\n# comentario\nmedia_volume=75\n")
        rc, out = self.run_h("kv", kv)
        self.assertIn("theme=5;wii_ios=249;media_volume=75;", out)
        self.assertIn("count=3", out)


class CueParserTests(FrenteCBase):
    def tracks(self, text, cap=8):
        buf = ctypes.create_string_buffer(128 * cap)
        n = self.lib.maizo_parse_cue_tracks(text, len(text), buf, cap)
        names = [buf.raw[i * 128:(i + 1) * 128].split(b"\0")[0].decode()
                 for i in range(max(n, 0))]
        return n, names

    def test_cue_tracks_and_traversal(self):
        cue = (b'FILE "game.bin" BINARY\n  TRACK 01 MODE2/2352\n'
               b'FILE "track 02.bin" BINARY\n')
        self.assertEqual(self.tracks(cue), (2, ["game.bin", "track 02.bin"]))
        for bad in (b'FILE "../evil.bin" BINARY\n',
                    b'FILE "/abs.bin" BINARY\n',
                    b'FILE "C:\\evil.bin" BINARY\n',
                    b'FILE "sub/../../evil.bin" BINARY\n',
                    b'FILE "" BINARY\n',
                    b'FILE "unterminated.bin BINARY\n',
                    b"TRACK 01 MODE2/2352\n"):
            self.assertEqual(self.tracks(bad)[0], -1, bad)
        # Subdirectory track beside the cue is legitimate.
        self.assertEqual(self.tracks(b'FILE "tracks/a.bin" BINARY\n'),
                         (1, ["tracks/a.bin"]))

    def test_ps1_probe_rejects_traversal(self):
        d = Path(tempfile.mkdtemp(dir=self.temp.name))
        (d / "game.bin").write_bytes(b"\0" * 64)
        cue = d / "game.cue"
        cue.write_text('FILE "../game.bin" BINARY\n')
        err = ctypes.create_string_buffer(128)
        self.assertEqual(
            self.lib.maizo_probe_ps1_image(str(cue).encode(), err, 128), 0)
        cue.write_text('FILE "game.bin" BINARY\n')
        self.assertEqual(
            self.lib.maizo_probe_ps1_image(str(cue).encode(), err, 128), 1)


class FuzzTests(FrenteCBase):
    """ES-14: deterministic mutation fuzz of every parser, in-process
    via ctypes and in an ASan/UBSan harness. A crash fails the suite."""

    SEEDS = [
        b'maizo-update=1\ntarget=maizowii\nchannel=stable\nversion=1.2.0\n'
        b'url=https://github.com/a/b/boot.dol\nsize=4096\nsha256=' + b'a' * 64 + b'\n',
        b'FILE "game.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n',
        b'<app><name>MAIZO</name><coder>maizon</coder><version>1.0</version>'
        b'<short_description>x</short_description></app>',
        b'theme=5\nwii_ios=249\nmedia_volume=75\ntv_module_0=1\n',
        png_bytes(4, 4),
    ]

    def mutate(self, rng, data):
        b = bytearray(data)
        for _ in range(rng.randint(1, 8)):
            op = rng.randrange(4)
            if not b:
                break
            i = rng.randrange(len(b))
            if op == 0:
                b[i] = rng.randrange(256)
            elif op == 1:
                del b[i:i + rng.randint(1, 16)]
            elif op == 2:
                b[i:i] = bytes(rng.randrange(256)
                               for _ in range(rng.randint(1, 16)))
            else:
                b = b[:i]
        return bytes(b)

    def test_mutation_fuzz_no_crash(self):
        rng = random.Random(20261230)
        buf = ctypes.create_string_buffer(128 * 8)
        w, h = ctypes.c_uint(0), ctypes.c_uint(0)
        for i in range(4000):
            data = self.mutate(rng, self.SEEDS[i % len(self.SEEDS)])
            self.lib.maizo_parse_cue_tracks(data, len(data), buf, 8)
            self.lib.maizo_dl_png_ok(data, len(data),
                                     ctypes.byref(w), ctypes.byref(h))
            self.lib.maizo_dl_url_ok(
                data.split(b"\0")[0][:200],
                self.lib.maizo_dl_update_policy())
            out = ctypes.create_string_buffer(65)
            self.lib.maizo_sha256_hex(data, len(data), out)
            self.assertEqual(out.value.decode(),
                             hashlib.sha256(data).hexdigest())

    def test_asan_fuzz_harness(self):
        src = Path(self.temp.name) / "fuzz.c"
        src.write_text(r"""
#include "update_core.h"
#include "download_guard.h"
#include "safe_parse.h"
#include <string.h>
#include <stdlib.h>
static unsigned long long rng = 88172645463325252ull;
static unsigned rnd(void){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;
                          return (unsigned)(rng>>32);}
static const char *seeds[] = {
 "maizo-update=1\ntarget=maizowii\nchannel=stable\nversion=1.2.0\n"
 "url=https://github.com/a/b/boot.dol\nsize=4096\nsha256="
 "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n",
 "FILE \"game.bin\" BINARY\n  TRACK 01 MODE2/2352\n",
 "<app><name>MAIZO</name><coder>m</coder><version>1</version></app>",
 "theme=5\nwii_ios=249\nmedia_volume=75\n",
 "https://github.com/maizon/MaizoWii/releases/download/v1/boot.dol",
};
int main(void){
 char buf[4096]; char err[128];
 for(int iter=0;iter<60000;iter++){
  const char *seed=seeds[iter%5]; size_t n=strlen(seed);
  if(n>=sizeof(buf))return 2;
  memcpy(buf,seed,n);
  for(int k=0;k<8;k++){unsigned op=rnd()%3; if(!n)break;
   size_t i=rnd()%n;
   if(op==0)buf[i]=(char)rnd();
   else if(op==1&&n>1){memmove(buf+i,buf+i+1,n-i-1);n--;}
   else n=i;}
  MaizoUpdateManifest m; maizo_update_parse_manifest(buf,n,&m,err,sizeof(err));
  char names[8][128]; maizo_parse_cue_tracks(buf,n,names,8);
  MaizoMeta meta; maizo_parse_meta_xml(buf,n,&meta);
  MaizoKvIter it; maizo_kv_init(&it,buf,n);
  char key[64]; unsigned val;
  while(maizo_kv_next(&it,key,sizeof(key),&val)){}
  unsigned w,h; maizo_dl_png_ok((unsigned char*)buf,n,&w,&h);
  if(n<sizeof(buf)){buf[n]=0;
   maizo_dl_url_ok(buf,maizo_dl_update_policy());
   maizo_dl_url_ok(buf,maizo_dl_cover_policy());
   maizo_cue_track_name_ok(buf);}
  MaizoDlBudget b; maizo_dl_budget_init(&b,1024);
  maizo_dl_budget_feed(&b,rnd()%4096);
 }
 return 0;
}
""")
        exe = Path(self.temp.name) / "fuzz"
        subprocess.run(
            [self.cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I", str(ROOT / "include"), str(src)] +
            [str(ROOT / "source" / s) for s in SOURCES] + ["-o", str(exe)],
            check=True, capture_output=True, text=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True,
                           timeout=120)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])


class WiringContracts(unittest.TestCase):
    def src(self, p):
        return (ROOT / p).read_text(encoding="utf-8")

    def test_cover_download_uses_guard(self):
        s = self.src("source/cover_download.c")
        self.assertIn("maizo_dl_budget_feed", s)
        self.assertIn("maizo_dl_url_ok", s)
        self.assertIn("maizo_dl_png_ok", s)
        self.assertIn("CURLOPT_MAXFILESIZE_LARGE", s)
        self.assertIn("CURLINFO_EFFECTIVE_URL", s)
        # TLS verification is never weakened by the guard.
        self.assertIn("CURLOPT_SSL_VERIFYPEER,1L", s)
        self.assertNotIn("CURLOPT_SSL_VERIFYPEER,0L", s)

    def test_library_and_cue_use_safe_parse(self):
        self.assertIn("maizo_parse_meta_xml", self.src("source/library.c"))
        self.assertIn("maizo_cue_track_name_ok", self.src("source/ps1_cue.c"))

    def test_no_signature_claim(self):
        for p in ("include/update_core.h", "source/update_core.c",
                  "docs/ATUALIZACAO_SEGURA.md"):
            text = self.src(p).lower()
            self.assertIn("sem assinatura", text, p)


if __name__ == "__main__":
    unittest.main()
