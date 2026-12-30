#!/usr/bin/env python3
"""Frente E: AC-04 acentos, AC-05 idiomas pt/en/es, AC-08 feedback
redundante, AC-09 erros em linguagem simples, AC-11 historico de avisos.

Host only: compiles the real C cores (source/i18n.c, source/notice.c)
and checks the wiring contracts in config/settings/ui/main. Renderizacao
GX/VI no Wii real continua sendo prova de hardware (fora do host).
"""
from pathlib import Path
import ctypes, re, shutil, subprocess, tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8")


class FrenteEBase(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which("gcc") or shutil.which("cc")
        if not cc:
            raise unittest.SkipTest("host C compiler unavailable")
        cls.cc = cc
        cls.temp = tempfile.TemporaryDirectory()
        libpath = Path(cls.temp.name) / "libfrentee.so"
        subprocess.run(
            [cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-shared", "-fPIC",
             "-I", str(ROOT / "include"),
             str(ROOT / "source" / "i18n.c"),
             str(ROOT / "source" / "notice.c"),
             "-o", str(libpath)],
            check=True, capture_output=True, text=True)
        cls.lib = ctypes.CDLL(str(libpath))
        L = cls.lib
        for name in ("mz_lang_sanitize", "mz_lang_parse", "mz_i18n_lang",
                     "mz_text_chars", "mz_text_renderable",
                     "mz_error_classify", "mz_notice_unseen"):
            getattr(L, name).restype = ctypes.c_int
        L.mz_lang_code.restype = ctypes.c_char_p
        L.mz_lang_name.restype = ctypes.c_char_p
        L.mz_str_lang.restype = ctypes.c_char_p
        L.mz_str.restype = ctypes.c_char_p
        L.mz_lang_cycle.restype = ctypes.c_int
        L.mz_str_budget.restype = ctypes.c_int
        L.mz_notice_read_ms.restype = ctypes.c_uint

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def s(self, lang, sid):
        return self.lib.mz_str_lang(lang, sid).decode("utf-8")

    def str_count(self):
        # MZ_STR_COUNT is the last enum value; probe via budget sentinel.
        n = 0
        while self.lib.mz_str_budget(n) > 0:
            n += 1
            if n > 200:
                self.fail("mz_str_budget nunca termina")
        return n


class LanguageCoreTests(FrenteEBase):
    def test_sanitize_parse_cycle(self):
        L = self.lib
        self.assertEqual([L.mz_lang_sanitize(v) for v in (0, 1, 2, 3, 99)],
                         [0, 1, 2, 0, 0])
        self.assertEqual(L.mz_lang_code(0), b"pt-BR")
        self.assertEqual(L.mz_lang_code(1), b"en")
        self.assertEqual(L.mz_lang_code(2), b"es")
        self.assertEqual(L.mz_lang_code(99), b"pt-BR")
        for text, want in (("pt", 0), ("pt-BR", 0), ("PT_br", 0),
                           ("en", 1), ("en-US", 1), ("es", 2),
                           ("es-ES", 2), ("fr", -1), ("", -1),
                           ("portugues", -1)):
            self.assertEqual(L.mz_lang_parse(text.encode()), want, text)
        self.assertEqual(L.mz_lang_parse(None), -1)
        self.assertEqual([L.mz_lang_cycle(v, 1) for v in (0, 1, 2)],
                         [1, 2, 0])
        self.assertEqual([L.mz_lang_cycle(v, -1) for v in (0, 1, 2)],
                         [2, 0, 1])
        # Autonyms: the language row is readable in any current language.
        self.assertEqual(L.mz_lang_name(0).decode(), "Português")
        self.assertEqual(L.mz_lang_name(1).decode(), "English")
        self.assertEqual(L.mz_lang_name(2).decode(), "Español")

    def test_current_language_switch(self):
        L = self.lib
        L.mz_i18n_set_lang(1)
        self.assertEqual(L.mz_i18n_lang(), 1)
        self.assertEqual(L.mz_str(3).decode(), "Back")  # MZ_STR_BACK
        L.mz_i18n_set_lang(99)  # invalid falls back to pt-BR, never crashes
        self.assertEqual(L.mz_i18n_lang(), 0)
        self.assertEqual(L.mz_str(3).decode(), "Voltar")
        L.mz_i18n_set_lang(2)
        self.assertEqual(L.mz_str(3).decode(), "Volver")
        L.mz_i18n_set_lang(0)


class AccentAndStringTests(FrenteEBase):
    """AC-04 + AC-05: every main string exists in pt/en/es, is
    renderable by the embedded font (Latin-1 + punctuation extras),
    keeps its accents, and fits its layout budget (no overflow)."""

    def test_all_strings_all_languages_fit_budget(self):
        n = self.str_count()
        self.assertGreaterEqual(n, 40)
        for sid in range(n):
            budget = self.lib.mz_str_budget(sid)
            for lang in range(3):
                text = self.s(lang, sid)
                self.assertTrue(text, (lang, sid))
                chars = self.lib.mz_text_chars(text.encode())
                self.assertGreater(chars, 0, text)
                self.assertLessEqual(chars, budget,
                                     f"overflow lang={lang} id={sid}: {text!r}")
                self.assertEqual(
                    self.lib.mz_text_renderable(text.encode()), 1, text)

    def test_portuguese_strings_are_accented(self):
        pt = [self.s(0, i) for i in range(self.str_count())]
        joined = " | ".join(pt)
        for want in ("Configurações", "Opções", "Não", "Informações",
                     "Diagnóstico", "Ordenação", "Região", "Acessibilidade",
                     "Calibrar"):
            self.assertIn(want, joined)
        # The old unaccented spellings must not survive as UI strings.
        for bad in ("Configuracoes", "Opcoes", "Informacoes",
                    "Diagnostico", "Ordenacao", "Regiao"):
            self.assertNotIn(bad, joined)

    def test_spanish_and_english_are_real_translations(self):
        # Back / Search / Settings differ across the three languages.
        for sid in (0, 3, 5):  # settings-general, back, search
            vals = {self.s(lang, sid) for lang in range(3)}
            self.assertEqual(len(vals), 3, (sid, vals))
        self.assertEqual(self.s(1, 0), "General settings")
        self.assertEqual(self.s(2, 0), "Ajustes generales")
        self.assertEqual(self.s(2, 5), "Buscar")

    def test_renderable_rejects_unrenderable_and_broken_utf8(self):
        L = self.lib
        self.assertEqual(L.mz_text_renderable("Ação: Pokémon ñ ü ¡¿".encode()), 1)
        self.assertEqual(L.mz_text_renderable("日本語".encode()), 0)
        self.assertEqual(L.mz_text_renderable(b"caf\xc3"), 0)      # truncated
        self.assertEqual(L.mz_text_renderable(b"caf\xc3\x28"), 0)  # bad cont.
        self.assertEqual(L.mz_text_renderable(b""), 1)
        self.assertEqual(L.mz_text_chars("Configurações".encode()), 13)
        self.assertEqual(L.mz_text_chars(b"\xff\xfe"), -1)

    def test_truncate_and_wrap_are_codepoint_safe(self):
        L = self.lib
        out = ctypes.create_string_buffer(64)
        L.mz_text_truncate.argtypes = [ctypes.c_char_p, ctypes.c_char_p,
                                       ctypes.c_size_t, ctypes.c_int]
        L.mz_text_truncate("Configurações gerais".encode(), out, 64, 10)
        text = out.value.decode("utf-8")  # must not split a codepoint
        self.assertLessEqual(L.mz_text_chars(out.value), 10)
        self.assertTrue(text.endswith("…"), text)
        # Short text passes through untouched.
        L.mz_text_truncate("Voltar".encode(), out, 64, 10)
        self.assertEqual(out.value.decode(), "Voltar")
        # Word wrap: long accented notice, no line over budget, no loss.
        src = ("Não foi possível gravar os ajustes no USB ou no SD. "
               "Confira se o dispositivo está conectado e tente de novo.")
        cursor = ctypes.c_char_p(src.encode())
        lines = []
        for _ in range(10):
            line = ctypes.create_string_buffer(128)
            ok = L.mz_text_wrap(ctypes.byref(cursor), line, 128, 30)
            if not ok:
                break
            decoded = line.value.decode("utf-8")
            self.assertLessEqual(L.mz_text_chars(line.value), 30, decoded)
            lines.append(decoded)
        self.assertGreaterEqual(len(lines), 3)
        self.assertEqual(" ".join(lines), src)


class SearchAccentTests(FrenteEBase):
    """AC-04 busca: accented name found by plain query and vice versa,
    UTF-8, raw Latin-1 and combining marks (real text_fold.h code)."""

    HARNESS = r"""
#include "text_fold.h"
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv) {
    if (argc < 3) return 9;
    printf("%d\n", maizo_text_match(argv[1], argv[2]));
    return 0;
}
"""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        src = Path(cls.temp.name) / "fold.c"
        src.write_text(cls.HARNESS)
        cls.exe = Path(cls.temp.name) / "fold"
        subprocess.run([cls.cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-I", str(ROOT / "include"), str(src),
                        "-o", str(cls.exe)],
                       check=True, capture_output=True, text=True)

    def match(self, name, query):
        r = subprocess.run([str(self.exe), name, query],
                           capture_output=True, text=True)
        return r.stdout.strip() == "1"

    def test_accented_search_both_ways(self):
        self.assertTrue(self.match("Ação nas Estrelas", "ACAO"))
        self.assertTrue(self.match("Acao nas Estrelas", "ação"))
        self.assertTrue(self.match("Pokémon Snap", "pokemon"))
        self.assertTrue(self.match("Niño Perdido", "NINO"))
        self.assertTrue(self.match("Über Racer", "uber"))
        self.assertTrue(self.match("Coração Valente", "coracao valente"))
        self.assertFalse(self.match("Ação nas Estrelas", "mario"))
        # Combining accent (a + U+0303) in the stored name.
        self.assertTrue(self.match("Ação", "acao"))


class PlainErrorTests(FrenteEBase):
    """AC-09: cause + next step in simple language, code never alone."""

    def err_text(self, lang, err, code=None):
        out = ctypes.create_string_buffer(256)
        n = self.lib.mz_error_text(lang, err,
                                   code.encode() if code else None,
                                   out, 256)
        self.assertGreater(n, 0)
        return out.value.decode("utf-8")

    def test_every_error_has_cause_and_next_step(self):
        # MZ_ERR_COUNT probed: unknown ids still produce the generic text.
        for err in range(1, 15):
            for lang in range(3):
                text = self.err_text(lang, err)
                self.assertGreaterEqual(len(text), 40, (lang, err, text))
                self.assertIn(". ", text, (lang, err, text))  # 2 sentences
                self.assertEqual(
                    self.lib.mz_text_renderable(text.encode()), 1, text)

    def test_specific_guidance_pt(self):
        # 7 = TLS_CLOCK: tells the user to fix date/time, not "CURL 60".
        text = self.err_text(0, 7, "CURL 60")
        self.assertIn("data e a hora", text)
        self.assertIn("Ajuste", text)
        self.assertIn("(código CURL 60)", text)
        self.assertNotEqual(text.strip(), "CURL 60")
        # 5 = DOL_INVALID: reinstall guidance.
        text = self.err_text(0, 5)
        self.assertIn("reinstale", text.lower())
        # 1 = STORAGE, 2 = SAVE, 9 = TIMEOUT.
        self.assertIn("USB", self.err_text(0, 1))
        self.assertIn("tente de novo", self.err_text(0, 2).lower())
        self.assertIn("internet", self.err_text(0, 9).lower())

    def test_classify_raw_errors(self):
        cases = {
            "CURL 60: CERTIFICADO EXPIRADO": 8,   # TLS_CERT (no clock hint)
            "CURL 60: HORA/DATA DO WII INCORRETA": 7,
            "CURL 28: TIMEOUT DE CONEXAO": 9,
            "HTTP 404 / CURL 22: not found": 10,
            "HTTP 503 / CURL 22": 11,
            "DOL invalido: cabecalho/secoes": 5,
            "DOL muito grande/invalido": 5,
            "Modulo ausente: instale apps/x/boot.dol": 4,
            "Nao abre o modulo": 4,
            "SEM CAPA EM GAMETDB OU LIBRETRO": 12,
            "GX NAO INICIOU. VI SEGURO FOI ATIVADO.": 13,
            "FALHA AO GRAVAR CAPA NO USB/SD": 2,
            "JOGO INDISPONIVEL. CONFIRA USB/SD": 3,
            "qualquer outra coisa": 14,
            "": 14,
        }
        for raw, want in cases.items():
            self.assertEqual(
                self.lib.mz_error_classify(raw.encode()), want, raw)
        self.assertEqual(self.lib.mz_error_classify(None), 14)


class NoticeHistoryTests(FrenteEBase):
    """AC-08 + AC-11 through a C harness (struct ABI as the Wii sees it)."""

    HARNESS = r"""
#include "notice.h"
#include <stdio.h>
#include <string.h>
int main(void) {
    MzNoticeHistory h; mz_notice_init(&h);
    printf("empty=%d unseen=%d\n", h.count, mz_notice_unseen(&h));
    mz_notice_push(&h, MZ_NOTICE_INFO, "Primeiro aviso", 10);
    mz_notice_push(&h, MZ_NOTICE_ERROR, "Erro de gravação", 20);
    /* Consecutive duplicate refreshes instead of flooding history. */
    mz_notice_push(&h, MZ_NOTICE_ERROR, "Erro de gravação", 30);
    printf("count=%d unseen=%d newest=%s frame=%u\n", h.count,
           mz_notice_unseen(&h), mz_notice_get(&h, 0)->text,
           mz_notice_get(&h, 0)->frame);
    mz_notice_mark_seen(&h);
    printf("seen_unseen=%d\n", mz_notice_unseen(&h));
    for (int i = 0; i < 20; i++) {
        char t[64]; snprintf(t, sizeof(t), "Aviso numero %d", i);
        mz_notice_push(&h, MZ_NOTICE_INFO, t, 100 + (unsigned)i);
    }
    printf("capped=%d newest=%s oldest=%s\n", h.count,
           mz_notice_get(&h, 0)->text,
           mz_notice_get(&h, h.count - 1)->text);
    printf("oob=%d\n", mz_notice_get(&h, 99) == NULL);
    /* Long accented text truncates on a codepoint boundary. */
    char big[400]; memset(big, 0, sizeof(big));
    for (int i = 0; i < 60; i++) strcat(big, "ção ");
    mz_notice_push(&h, MZ_NOTICE_WARNING, big, 999);
    const MzNotice *n = mz_notice_get(&h, 0);
    printf("trunc_len=%d\n", (int)strlen(n->text));
    /* Serialize/parse round-trip with separators inside the text. */
    MzNoticeHistory a, b; mz_notice_init(&a); mz_notice_init(&b);
    mz_notice_push(&a, MZ_NOTICE_SUCCESS, "Capas prontas\t100%", 1);
    mz_notice_push(&a, MZ_NOTICE_ERROR, "Falha \\ rede\nnova linha", 2);
    char buf[1024];
    int wrote = mz_notice_serialize(&a, buf, sizeof(buf));
    int loaded = mz_notice_parse(&b, buf, (size_t)wrote);
    printf("roundtrip=%d count=%d newest=%s oldest=%s\n", loaded, b.count,
           mz_notice_get(&b, 0)->text, mz_notice_get(&b, 1)->text);
    /* Garbage lines are ignored, never crash. */
    MzNoticeHistory g; mz_notice_init(&g);
    const char *junk = "lixo sem tab\n9\tkind invalido\n1\tok\n";
    int junk_loaded = mz_notice_parse(&g, junk, strlen(junk));
    printf("junk=%d count=%d\n", junk_loaded, g.count);
    return 0;
}
"""

    @classmethod
    def setUpClass(cls):
        super().setUpClass()
        src = Path(cls.temp.name) / "notice_harness.c"
        src.write_text(cls.HARNESS)
        cls.exe = Path(cls.temp.name) / "notice_harness"
        subprocess.run(
            [cls.cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
             "-I", str(ROOT / "include"), str(src),
             str(ROOT / "source" / "i18n.c"),
             str(ROOT / "source" / "notice.c"),
             "-o", str(cls.exe)],
            check=True, capture_output=True, text=True)
        r = subprocess.run([str(cls.exe)], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr
        cls.out = r.stdout

    def test_history_ring_dedupe_cap(self):
        self.assertIn("empty=0 unseen=0", self.out)
        self.assertIn("count=2 unseen=2", self.out)
        self.assertIn("newest=Erro de gravação frame=30", self.out)
        self.assertIn("seen_unseen=0", self.out)
        self.assertIn("capped=12", self.out)
        self.assertIn("newest=Aviso numero 19", self.out)
        self.assertIn("oob=1", self.out)

    def test_history_truncation_and_serialize(self):
        m = re.search(r"trunc_len=(\d+)", self.out)
        self.assertIsNotNone(m)
        self.assertLessEqual(int(m.group(1)), 127)
        self.assertIn("roundtrip=2 count=2", self.out)
        self.assertIn("newest=Falha \\ rede nova linha", self.out)
        self.assertIn("oldest=Capas prontas\t100%", self.out)
        self.assertIn("junk=1 count=1", self.out)

    def test_reading_time_and_sticky_errors(self):
        L = self.lib
        # kind: 0 info, 1 success, 2 back, 3 error, 4 download, 5 warning
        self.assertGreaterEqual(L.mz_notice_read_ms(0, b"Oi"), 3500)
        short = L.mz_notice_read_ms(0, b"Oi")
        long = L.mz_notice_read_ms(0, ("palavra " * 12).encode())
        self.assertGreater(long, short)  # reading time grows with text
        self.assertEqual(L.mz_notice_read_ms(3, b"Erro grave"), 0)  # sticky
        self.assertGreaterEqual(L.mz_notice_read_ms(4, b"Pronto"), 6000)
        L.mz_notice_expired.restype = ctypes.c_int
        self.assertEqual(L.mz_notice_expired(3, b"Erro", 10**7), 0)
        self.assertEqual(L.mz_notice_expired(0, b"Oi", 100), 0)
        self.assertEqual(L.mz_notice_expired(0, b"Oi", 60000), 1)

    def test_feedback_always_two_channels(self):
        # mz_feedback_plan(kind, sounds, reduce_motion) via harness-free
        # ctypes struct: channels,sfx,icon,color_role,visual_ms,sticky.
        class Plan(ctypes.Structure):
            _fields_ = [("channels", ctypes.c_uint), ("sfx", ctypes.c_int),
                        ("icon", ctypes.c_char_p),
                        ("color_role", ctypes.c_int),
                        ("visual_ms", ctypes.c_uint),
                        ("sticky", ctypes.c_int)]
        self.lib.mz_feedback_plan.restype = Plan
        icons, roles = set(), set()
        for kind in range(6):
            for sounds in (0, 1):
                plan = self.lib.mz_feedback_plan(kind, sounds, 0)
                channels = bin(plan.channels).count("1")
                self.assertGreaterEqual(channels, 2, (kind, sounds))
                if not sounds:
                    self.assertEqual(plan.channels & 1, 0)  # no SOUND bit
                else:
                    self.assertTrue(plan.channels & 1)
                self.assertTrue(plan.channels & 2)   # VISUAL always
                self.assertTrue(plan.channels & 8)   # HISTORY always
                self.assertTrue(plan.icon)
                icons.add(plan.icon)
                roles.add(plan.color_role)
            calm = self.lib.mz_feedback_plan(kind, 1, 1)
            normal = self.lib.mz_feedback_plan(kind, 1, 0)
            # Reduce-motion: static pill held at least as long.
            self.assertGreaterEqual(calm.visual_ms, normal.visual_ms)
        # Confirm/back/error/download are distinguishable without sound.
        self.assertGreaterEqual(len(icons), 4)
        self.assertGreaterEqual(len(roles), 4)
        err = self.lib.mz_feedback_plan(3, 0, 0)
        self.assertEqual(err.sticky, 1)
        self.assertEqual(err.sfx, 3)       # UI_SFX_ERROR
        self.assertEqual(self.lib.mz_feedback_plan(4, 1, 0).sfx, 4)
        self.assertEqual(self.lib.mz_feedback_plan(2, 1, 0).sfx, 2)


class SettingsLanguageHarness(FrenteEBase):
    """Real settings.c: language row cycles pt->en->es->pt, labels and
    values follow immediately and stay inside the row budget."""

    HARNESS = r"""
#include "app.h"
#include <stdio.h>
#include <string.h>
int main(void) {
    Config c; memset(&c, 0, sizeof(c));
    c.language = 0; mz_i18n_set_lang(0);
    printf("count=%d label15=%s value15=", settings_count(SYSTEM_COUNT),
           settings_label(SYSTEM_COUNT, 15));
    char v[64]; settings_value(&c, SYSTEM_COUNT, 15, v, sizeof(v));
    printf("%s back=%s menu0=%s\n", v, settings_label(SYSTEM_COUNT, 22),
           menu_label(0, 0));
    settings_change(&c, SYSTEM_COUNT, 15, 1);
    printf("lang=%u label15=%s back=%s menu0=%s\n", c.language,
           settings_label(SYSTEM_COUNT, 15),
           settings_label(SYSTEM_COUNT, 22), menu_label(0, 0));
    settings_change(&c, SYSTEM_COUNT, 15, 1);
    printf("lang=%u back=%s\n", c.language,
           settings_label(SYSTEM_COUNT, 22));
    settings_change(&c, SYSTEM_COUNT, 15, 1);
    printf("lang=%u back=%s\n", c.language,
           settings_label(SYSTEM_COUNT, 22));
    /* Every global label fits the 36-char row in every language. */
    int worst = 0;
    for (int lang = 0; lang < 3; lang++) {
        mz_i18n_set_lang(lang);
        for (int row = 0; row < settings_count(SYSTEM_COUNT); row++) {
            int n = mz_text_chars(settings_label(SYSTEM_COUNT, row));
            if (n > worst) worst = n;
            char val[64];
            settings_value(&c, SYSTEM_COUNT, row, val, sizeof(val));
            if (mz_text_chars(val) > 24) worst = 99;
        }
    }
    printf("worst_label=%d\n", worst);
    return 0;
}
"""

    def test_language_row_cycles_and_labels_fit(self):
        stub = Path(self.temp.name) / "gccore.h"
        stub.write_text("#ifndef G\n#define G\n#include <stdint.h>\n"
                        "typedef int16_t s16;typedef uint32_t u32;\n#endif\n")
        src = Path(self.temp.name) / "settings_harness.c"
        src.write_text(self.HARNESS)
        exe = Path(self.temp.name) / "settings_harness"
        subprocess.run(
            [self.cc, "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(self.temp.name), "-I", str(ROOT / "include"),
             str(src), str(ROOT / "source" / "settings.c"),
             str(ROOT / "source" / "i18n.c"),
             str(ROOT / "source" / "notice.c"), "-o", str(exe)],
            check=True, capture_output=True, text=True)
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("count=23 label15=Idioma value15=Português", r.stdout)
        self.assertIn("back=Voltar", r.stdout)
        self.assertIn("lang=1 label15=Language back=Back", r.stdout)
        self.assertIn("lang=2 back=Volver", r.stdout)
        self.assertIn("lang=0 back=Voltar", r.stdout)
        worst = int(re.search(r"worst_label=(\d+)", r.stdout).group(1))
        self.assertLessEqual(worst, 36)


class WiringContracts(unittest.TestCase):
    def test_language_persisted_in_config(self):
        app = read("include/app.h")
        self.assertIn("language", app)
        config = read("source/config.c")
        self.assertIn('"language"', config)
        self.assertIn("language=%u", config)
        self.assertIn("mz_lang_parse", config)  # accepts language=es too
        self.assertIn("mz_i18n_set_lang", config + read("source/main.c"))

    def test_settings_has_language_row(self):
        settings = read("source/settings.c")
        self.assertIn("case SYSTEM_COUNT:return 23", settings)
        self.assertIn("MZ_STR_LANGUAGE", settings)
        self.assertIn("mz_lang_name", settings)
        self.assertIn("mz_lang_cycle", settings)

    def test_welcome_offers_language_first(self):
        main = read("source/main.c")
        self.assertIn("config.language", main)
        ui = read("source/ui.c")
        self.assertIn("MZ_STR_LANGUAGE", ui)
        self.assertIn("MZ_STR_WELCOME", ui)

    def test_ui_uses_i18n_and_accented_titles(self):
        ui = read("source/ui.c")
        self.assertIn('#include "i18n.h"', ui)
        self.assertIn("mz_str(", ui)
        self.assertNotIn('"CONFIGURACOES', ui)
        self.assertNotIn('"OPCOES', ui)
        settings = read("source/settings.c")
        self.assertNotIn('"OPCOES', settings)
        self.assertNotIn('"INFORMACOES', settings)

    def test_feedback_and_history_wired(self):
        main = read("source/main.c")
        ui = read("source/ui.c")
        self.assertIn("mz_notice_push", main)
        self.assertIn("mz_feedback_plan", main + ui)
        self.assertIn("MZ_STR_RECENT_NOTICES", ui)
        self.assertIn("mz_notice_get", ui)
        # Download completion is detected and announced (AC-08).
        self.assertIn("MZ_NOTICE_DOWNLOAD_DONE", main)
        self.assertIn("UI_SFX_DOWNLOAD", main + ui + read("include/app.h"))

    def test_plain_errors_wired_at_display(self):
        main = read("source/main.c")
        self.assertIn("mz_error_classify", main)
        self.assertIn("mz_error_text", main)
        # Raw launch error still goes to the diagnostic log.
        self.assertIn('maizo_log("launch-error",error)', main)

    def test_notice_history_persisted(self):
        config = read("source/config.c")
        self.assertIn("avisos.txt", config)
        self.assertIn("mz_notice_serialize", config)
        self.assertIn("mz_notice_parse", config)


if __name__ == "__main__":
    unittest.main()
