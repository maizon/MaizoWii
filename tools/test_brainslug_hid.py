#!/usr/bin/env python3
"""Testes host do modulo Brainslug HID generico.

Compila o mapeamento real (maizo_pad_map.h + maizo_report.h) e confere
relatorio HID -> PADData com fixture generica e Microntek 0079:0006,
layout identico ao PADData_t, sintaxe do main.c do modulo e o layout
SD gerado por brainslug_pack. NAO prova nada no Wii fisico.
"""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import brainslug_pack  # noqa: E402

HARNESS = r"""
#include <stdint.h>
#include <string.h>
#include <assert.h>
#include <stddef.h>
#include "rvl/Pad.h"
#include "maizo_pad_map.h"

/* MzPadData precisa ser byte a byte o PADData_t do jogo. */
_Static_assert(sizeof(MzPadData) == sizeof(PADData_t), "tamanho PAD");
_Static_assert(offsetof(MzPadData, buttons) == offsetof(PADData_t, buttons), "buttons");
_Static_assert(offsetof(MzPadData, aStickX) == offsetof(PADData_t, aStickX), "aStickX");
_Static_assert(offsetof(MzPadData, cStickY) == offsetof(PADData_t, cStickY), "cStickY");
_Static_assert(offsetof(MzPadData, sliderL) == offsetof(PADData_t, sliderL), "sliderL");
_Static_assert(offsetof(MzPadData, error) == offsetof(PADData_t, error), "error");
_Static_assert(MZ_PAD_A == PADData_BUTTON_A && MZ_PAD_START == PADData_BUTTON_S, "bits");

/* Gamepad generico: 10 botoes, X/Y/Rx/Ry 8 bits, hat 4 bits. */
static const uint8_t generic_desc[] = {
  0x05,0x01,0x09,0x05,0xa1,0x01,
  0x05,0x09,0x19,0x01,0x29,0x0a,0x15,0x00,0x25,0x01,
  0x95,0x0a,0x75,0x01,0x81,0x02,
  0x75,0x06,0x95,0x01,0x81,0x03,              /* padding */
  0x05,0x01,0x09,0x30,0x09,0x31,0x09,0x33,0x09,0x34,
  0x15,0x00,0x26,0xff,0x00,0x75,0x08,0x95,0x04,0x81,0x02,
  0x09,0x39,0x15,0x00,0x25,0x07,0x75,0x04,0x95,0x01,0x81,0x02,
  0x75,0x04,0x95,0x01,0x81,0x03,0xc0
};

int main(void) {
  MzrMap map; MzPadData pad;
  assert(mzr_parse(generic_desc, sizeof(generic_desc), &map));

  /* A(1)+Start(8)+L(5) apertados, stick full direita/cima, hat=Nordeste */
  uint8_t report[] = {0x00,0x00,0,0,0,0,0};
  /* botoes sao 10 bits: byte0 = botoes 1..8, byte1 bits0..1 = 9..10 */
  report[0] = (1<<0) | (1<<4) | (1<<7);   /* A + L + Start */
  report[1] = 0;
  report[2] = 255;  /* X max */
  report[3] = 0;    /* Y min = cima no HID */
  report[4] = 128;  /* Rx centro */
  report[5] = 255;  /* Ry max = baixo */
  report[6] = 1;    /* hat nordeste */
  assert(mz_pad_from_report(&map, report, sizeof(report), &pad));
  assert(pad.error == MZ_PAD_OK);
  assert(pad.buttons & MZ_PAD_A);
  assert(pad.buttons & MZ_PAD_L);
  assert(pad.buttons & MZ_PAD_START);
  assert(pad.buttons & MZ_PAD_DU);
  assert(pad.buttons & MZ_PAD_DR);
  assert(!(pad.buttons & MZ_PAD_B));
  assert(pad.sliderL == 255 && pad.sliderR == 0);
  assert(pad.aStickX == 96);
  assert(pad.aStickY == 96);   /* cima vira +Y no PAD */
  assert(pad.cStickX == 0);    /* deadzone/centro */
  assert(pad.cStickY == -96);

  /* Neutro: hat 8, eixos no centro -> nada apertado, sem drift. */
  uint8_t neutral[] = {0,0,128,128,128,128,8};
  assert(mz_pad_from_report(&map, neutral, sizeof(neutral), &pad));
  assert(pad.buttons == 0);
  assert(pad.aStickX == 0 && pad.aStickY == 0);
  assert(pad.cStickX == 0 && pad.cStickY == 0);

  /* Select(7) -> Z, R3(10) -> R cheio. */
  uint8_t sel[] = {(1<<6), (1<<1), 128,128,128,128, 8};
  assert(mz_pad_from_report(&map, sel, sizeof(sel), &pad));
  assert(pad.buttons & MZ_PAD_Z);
  assert(pad.buttons & MZ_PAD_R);
  assert(pad.sliderR == 255);

  /* Relatorio truncado nao vira input fantasma. */
  assert(!mz_pad_from_report(&map, report, 3, &pad));

  /* Microntek 0079:0006: A+Start, hat oeste, stick esquerda/baixo. */
  uint8_t micro[] = {0, 255, 128, 255, 0, 0x40 | 6, 0x20};
  assert(mz_pad_from_microntek(micro, sizeof(micro), &pad));
  assert(pad.buttons & MZ_PAD_A);
  assert(pad.buttons & MZ_PAD_START);
  assert(pad.buttons & MZ_PAD_DL);
  assert(!(pad.buttons & MZ_PAD_DU));
  assert(pad.aStickX == -96);
  assert(pad.aStickY == -96);  /* byte1=255 = baixo */
  assert(pad.cStickX == 96);
  assert(pad.cStickY == 96);   /* byte4=0 = cima */
  uint8_t micro_neutral[] = {128,128,128,128,128,0x0f,0};
  assert(mz_pad_from_microntek(micro_neutral, sizeof(micro_neutral), &pad));
  assert(pad.buttons == 0 && pad.aStickX == 0 && pad.aStickY == 0);
  assert(!mz_pad_from_microntek(micro, 6, &pad));

  mz_pad_disconnected(&pad);
  assert(pad.error == MZ_PAD_NO_CONNECTION && pad.buttons == 0);
  return 0;
}
"""


WPAD_HARNESS = r"""
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <stddef.h>
#include "rvl/WPAD.h"
#include "maizo_wpad_map.h"

/* Layout identico ao WPADData_t vendorizado (core/nunchuk/classic). */
_Static_assert(sizeof(MzWpadCore) == 0x2a, "core 42");
_Static_assert(sizeof(MzWpadNunchuk) == 0x32, "nunchuk 50");
_Static_assert(sizeof(MzWpadClassic) == 0x36, "classic 54");
_Static_assert(offsetof(MzWpadCore, buttons) ==
               offsetof(WPADData_t, buttons), "buttons");
_Static_assert(offsetof(MzWpadCore, accelX) ==
               offsetof(WPADData_t, acceleration), "accel");
_Static_assert(offsetof(MzWpadCore, ir) == offsetof(WPADData_t, ir), "ir");
_Static_assert(offsetof(MzWpadCore, ext) ==
               offsetof(WPADData_t, extension), "ext");
_Static_assert(offsetof(MzWpadCore, err) ==
               offsetof(WPADData_t, status), "err");
_Static_assert(offsetof(MzWpadNunchuk, ncAccX) ==
               offsetof(WPADData_t, extension_data), "nc ext");
_Static_assert(MZ_WPAD_EXT_NUNCHUK == WPAD_EXTENSION_NUNCHUCK, "ext nc");
_Static_assert(MZ_WPAD_EXT_CLASSIC == WPAD_EXTENSION_CLASSIC, "ext cl");
/* mz_wpad_format_size conferido em runtime no main (nao e constante) */

static MzrState state_with(uint16_t buttons) {
  MzrState s; memset(&s, 0, sizeof(s)); s.buttons = buttons; return s;
}

int main(void) {
  assert(mz_wpad_format_size(0) == 42);
  assert(mz_wpad_format_size(5) == 50);
  assert(mz_wpad_format_size(8) == 54);
  assert(mz_wpad_format_size(-1) == 54);
  /* --- gesto Select: toque nao troca, segurar troca uma vez --- */
  MzModeState m; mz_mode_init(&m);
  assert(m.mode == MZ_MODE_GC);
  assert(!mz_mode_feed_select(&m, 1, 1000));       /* apertou */
  assert(!mz_mode_feed_select(&m, 1, 1500));       /* 500 ms: nada */
  assert(!mz_mode_select_suppressed(&m));          /* Z/Minus valendo */
  assert(!mz_mode_feed_select(&m, 0, 1600));       /* soltou: toque */
  assert(m.mode == MZ_MODE_GC);
  assert(!mz_mode_feed_select(&m, 1, 2000));
  assert(!mz_mode_feed_select(&m, 1, 2799));       /* 799 ms */
  assert(mz_mode_feed_select(&m, 1, 2800));        /* 800 ms: troca */
  assert(m.mode == MZ_MODE_NUNCHUK);
  assert(mz_mode_select_suppressed(&m));           /* suprime ate soltar */
  assert(!mz_mode_feed_select(&m, 1, 5000));       /* segurar nao cicla */
  assert(m.mode == MZ_MODE_NUNCHUK);
  assert(!mz_mode_feed_select(&m, 0, 5100));
  assert(!mz_mode_select_suppressed(&m));
  /* ciclo completo: Nunchuk -> Classic -> GC */
  mz_mode_feed_select(&m, 1, 6000);
  assert(mz_mode_feed_select(&m, 1, 6800) && m.mode == MZ_MODE_CLASSIC);
  mz_mode_feed_select(&m, 0, 6900);
  mz_mode_feed_select(&m, 1, 7000);
  assert(mz_mode_feed_select(&m, 1, 7800) && m.mode == MZ_MODE_GC);
  mz_mode_feed_select(&m, 0, 7900);
  /* relogio com wrap de 32 bits nao quebra o gesto */
  mz_mode_feed_select(&m, 1, 0xfffff000u);
  assert(mz_mode_feed_select(&m, 1, 0xfffff000u + 800u));

  /* --- modo Nunchuk: A+B+1+2, L=C, R=Z, Select=Minus, Start=Plus --- */
  MzrState s = state_with(0x3ff); /* todos os 10 botoes */
  s.up = 1; s.right = 1; s.x = 96; s.y = -96; s.rx = 96; s.ry = 96;
  MzWpadNunchuk nc;
  mz_wpad_nunchuk_from_state(&s, 0, 0, &nc);
  assert(nc.core.ext == MZ_WPAD_EXT_NUNCHUK && nc.core.err == 0);
  assert(nc.core.buttons & MZ_WPAD_A);
  assert(nc.core.buttons & MZ_WPAD_B);
  assert(nc.core.buttons & MZ_WPAD_1);
  assert(nc.core.buttons & MZ_WPAD_2);
  assert(nc.core.buttons & MZ_WPAD_C);
  assert(nc.core.buttons & MZ_WPAD_Z);
  assert(nc.core.buttons & MZ_WPAD_UP);
  assert(nc.core.buttons & MZ_WPAD_RIGHT);
  /* Select+Start = HOME, sem Minus/Plus vazando */
  assert(nc.core.buttons & MZ_WPAD_HOME);
  assert(!(nc.core.buttons & MZ_WPAD_MINUS));
  assert(!(nc.core.buttons & MZ_WPAD_PLUS));
  assert(nc.ncStickX == 255);       /* full direita */
  assert(nc.ncStickY == 255);       /* HID cima -> Nunchuk cima */
  /* IR absoluto: stick direito full dir/baixo -> pontos a direita */
  assert(nc.core.ir[0].x == 512 + 384 - 64);
  assert(nc.core.ir[1].x == 512 + 384 + 64);
  assert(nc.core.ir[0].y == 384 + 288);
  assert(nc.core.ir[2].x == 1023 && nc.core.ir[2].size == 0);
  /* shake: R3 (botao 10) e L3 (botao 9) fora do repouso, alternando */
  assert(nc.core.accelX != MZ_ACCEL_REST);
  assert(nc.ncAccX != MZ_ACCEL_REST);
  MzWpadNunchuk nc2;
  mz_wpad_nunchuk_from_state(&s, 0, 60, &nc2);
  assert(nc2.core.accelX != nc.core.accelX);

  /* neutro: centro, repouso, sem botoes, IR no centro */
  MzrState neutral = state_with(0);
  mz_wpad_nunchuk_from_state(&neutral, 0, 0, &nc);
  assert(nc.core.buttons == 0);
  assert(nc.ncStickX == 128 && nc.ncStickY == 128);
  assert(nc.core.accelX == MZ_ACCEL_REST);
  assert(nc.core.ir[0].x == 512 - 64 && nc.core.ir[0].y == 384);

  /* toque Select sozinho = Minus; suprimido = nada */
  MzrState sel = state_with(1u << 6);
  mz_wpad_nunchuk_from_state(&sel, 0, 0, &nc);
  assert(nc.core.buttons == MZ_WPAD_MINUS);
  mz_wpad_nunchuk_from_state(&sel, 1, 0, &nc);
  assert(nc.core.buttons == 0);

  /* --- modo Classic --- */
  MzWpadClassic cl;
  mz_wpad_classic_from_state(&s, 0, 0, &cl);
  assert(cl.core.ext == MZ_WPAD_EXT_CLASSIC);
  assert(cl.clButton & MZ_CL_A);
  assert(cl.clButton & MZ_CL_B);
  assert(cl.clButton & MZ_CL_X);
  assert(cl.clButton & MZ_CL_Y);
  assert(cl.clButton & MZ_CL_FULL_L);
  assert(cl.clButton & MZ_CL_FULL_R);
  assert(cl.clButton & MZ_CL_ZL);   /* L3 */
  assert(cl.clButton & MZ_CL_ZR);   /* R3 */
  assert(cl.clButton & MZ_CL_HOME); /* Select+Start */
  assert(cl.clButton & MZ_CL_UP);
  assert(cl.clButton & MZ_CL_RIGHT);
  assert(cl.clTriggerL == 255 && cl.clTriggerR == 255);
  assert(cl.clLStickX == 512 && cl.clLStickY == 512);
  assert(cl.clRStickX == 512 && cl.clRStickY == -512);
  mz_wpad_classic_from_state(&neutral, 0, 0, &cl);
  assert(cl.clButton == 0 && cl.clLStickX == 0 && cl.clTriggerL == 0);
  mz_wpad_classic_from_state(&sel, 0, 0, &cl);
  assert(cl.clButton == MZ_CL_MINUS);
  assert(cl.core.buttons == MZ_WPAD_MINUS);

  /* --- Microntek -> estado generico -> WPAD --- */
  /* A + Select + Start, hat NE, sticks nos extremos */
  uint8_t micro[] = {255, 0, 128, 0, 255, 0x41, 0x30};
  MzrState ms;
  assert(mz_state_from_microntek(micro, sizeof(micro), &ms));
  assert(ms.buttons & (1u << 0));   /* A */
  assert(ms.buttons & (1u << 6));   /* Select */
  assert(ms.buttons & (1u << 7));   /* Start */
  assert(ms.up && ms.right);
  mz_wpad_nunchuk_from_state(&ms, 0, 0, &nc);
  assert(nc.core.buttons & MZ_WPAD_A);
  assert(nc.core.buttons & MZ_WPAD_HOME);
  assert(nc.ncStickX == 255 && nc.ncStickY == 255);
  assert(!mz_state_from_microntek(micro, 6, &ms));

  assert(mz_wpad_mode_size(MZ_MODE_GC) == 0);
  assert(mz_wpad_mode_size(MZ_MODE_NUNCHUK) == 50);
  assert(mz_wpad_mode_size(MZ_MODE_CLASSIC) == 54);
  assert(mz_wpad_mode_ext(MZ_MODE_CLASSIC) == MZ_WPAD_EXT_CLASSIC);
  (void)mz_pad_from_report; (void)mz_pad_from_microntek; (void)mzr_parse;
  MzPadData pad; mz_pad_disconnected(&pad);
  assert(pad.error == MZ_PAD_NO_CONNECTION);
  return 0;
}
"""


class BrainslugHidContracts(unittest.TestCase):
    def compile_and_run(self, harness, extra_includes=()):
        gcc = shutil.which("cc")
        if gcc is None:
            self.skipTest("C compiler absent")
        with tempfile.TemporaryDirectory() as temp:
            directory = Path(temp)
            source = directory / "main.c"
            binary = directory / "bslug-hid-test"
            source.write_text(harness, encoding="utf-8")
            cmd = [gcc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                   "-I", str(ROOT / "integrations/brainslug_hid/include"),
                   "-I", str(ROOT / "integrations/brainslug_hid"),
                   "-I", str(ROOT / "integrations")]
            for inc in extra_includes:
                cmd += ["-I", str(inc)]
            cmd += [str(source), "-o", str(binary)]
            subprocess.run(cmd, check=True, capture_output=True, text=True)
            subprocess.run([str(binary)], check=True, capture_output=True)

    def test_report_to_pad_mapping(self):
        self.compile_and_run(HARNESS)

    def test_wpad_modes_and_select_gesture(self):
        self.compile_and_run(WPAD_HARNESS)

    def test_module_main_syntax(self):
        gcc = shutil.which("cc")
        if gcc is None:
            self.skipTest("C compiler absent")
        module = ROOT / "integrations/brainslug_hid"
        # Host 64-bit: ponteiros usr_t de 32 bits no PPC geram avisos de
        # cast que nao existem na toolchain alvo; o resto e -Werror.
        subprocess.run(
            [gcc, "-fsyntax-only", "-std=gnu99", "-Wall", "-Wextra", "-Werror",
             "-Wno-int-to-pointer-cast", "-Wno-pointer-to-int-cast",
             "-I", str(module / "include"), "-I", str(module),
             str(module / "main.c")],
            check=True, capture_output=True, text=True)

    def test_pack_layout(self):
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            mod = base / "maizo-hid.mod"
            mod.write_bytes(b"\x7fELF-fake-mod-for-layout-test")
            dol = base / "boot.dol"
            dol.write_bytes(b"fake-brainslug-dol")
            out = base / "sd"
            manifest = brainslug_pack.pack(
                out, mod, dol, ["RMCE01", "rsbe01", "RMCE01"])
            self.assertEqual(manifest["games"], ["RMCE01", "RSBE01"])
            for rel in (
                "brainslug/modules/maizo-hid.mod",
                "brainslug/modules/RMCE/maizo-hid.mod",
                "brainslug/modules/RSBE/maizo-hid.mod",
                "brainslug/symbols/pad.xml",
                "brainslug/symbols/wpad.xml",
                "bslug/symbols/wpad.xml",
                "bslug/modules/maizo-hid.mod",
                "bslug/symbols/pad.xml",
                "alternative_dols/RMCE01.dol",
                "alternative_dols/RSBE01.dol",
                "maizo/BRAINSLUG_HID_MANIFEST.json",
            ):
                self.assertTrue((out / rel).is_file(), rel)
            self.assertFalse(manifest["tested_on_real_wii"])

    def test_pack_rejects_bad_inputs(self):
        with tempfile.TemporaryDirectory() as temp:
            base = Path(temp)
            with self.assertRaises(ValueError):
                brainslug_pack.pack(base / "sd", base / "missing.mod",
                                    None, [])
            mod = base / "m.mod"
            mod.write_bytes(b"x")
            with self.assertRaises(ValueError):
                brainslug_pack.pack(base / "sd", mod, None, ["CURTO"])


if __name__ == "__main__":
    unittest.main()
