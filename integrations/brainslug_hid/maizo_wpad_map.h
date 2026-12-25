/*
 * MaizoWii: mapeamento portatil relatorio HID -> WPAD (Wiimote+Nunchuk /
 * Classic) + maquina de estados do gesto Select. GPL-2.0-or-later.
 * Sem headers de Wii: o modulo Brainslug e os testes host compilam
 * exatamente este codigo. Layout conferido com o WPADData_t vendorizado
 * (include/rvl/WPAD.h, MIT): core 0x2a, nunchuk 0x32, classic 0x36.
 *
 * Modelos existentes estudados (arquitetura, nao copia de codigo):
 *  - Fakemote (xerpi, GPL-2.0): modulo IOS que finge Wiimotes no nivel
 *    Bluetooth/HCI a partir de DS3/DS4; alterna Nunchuk<->Classic por
 *    combo (L1+L3) e emula pointer IR pelo analogico direito em modo
 *    relativo e absoluto (centro = centro da tela). Aproveitamos o
 *    conceito: troca de extensao em runtime + IR absoluto no stick
 *    direito. Nao da para reusar o caminho IOS aqui: modulo Brainslug
 *    roda no processo do jogo, entao hookamos o WPAD do SDK.
 *  - GC2Wiimote (Aurelio/RVLoader) e ProMote (fork do Fakemote p/ Wii U
 *    Pro): confirmam que Wiimote+Nunchuk, sideways e Classic sao os
 *    modos que os jogos esperam e que shake/pointer sao aproximacoes.
 *
 * Modos (por gamepad, ciclo com Select SEGURADO >= MZ_SELECT_HOLD_MS):
 *   GC (padrao, maizo_pad_map.h) -> Wiimote+Nunchuk -> Classic -> GC...
 * Toque curto no Select mantem a funcao do modo (Z no GC, Minus nos
 * modos WPAD): a funcao entra na hora do aperto e, se o Select ficar
 * segurado ate o limiar, o modo troca uma vez e o Select e suprimido
 * ate soltar (nao cicla segurando). Tradeoff documentado: segurar o
 * Select manda Z/Minus por ate 800 ms antes da troca.
 *
 * Limites honestos: sem giroscopio/MotionPlus; accel e repouso +
 * shake sintetico (L3/R3 no modo Nunchuk); IR e aproximacao absoluta
 * pelo stick direito (sem sensor bar); jogo que exige motion real
 * (ex.: Skyward Sword) nao vai funcionar 100%.
 */
#ifndef MAIZO_WPAD_MAP_H
#define MAIZO_WPAD_MAP_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "maizo_pad_map.h" /* MzrState, deadzone, convencao de botoes */

/* Bits do campo buttons do WPADStatus (SDK). */
#define MZ_WPAD_LEFT  0x0001u
#define MZ_WPAD_RIGHT 0x0002u
#define MZ_WPAD_DOWN  0x0004u
#define MZ_WPAD_UP    0x0008u
#define MZ_WPAD_PLUS  0x0010u
#define MZ_WPAD_2     0x0100u
#define MZ_WPAD_1     0x0200u
#define MZ_WPAD_B     0x0400u
#define MZ_WPAD_A     0x0800u
#define MZ_WPAD_MINUS 0x1000u
#define MZ_WPAD_Z     0x2000u /* Nunchuk Z */
#define MZ_WPAD_C     0x4000u /* Nunchuk C */
#define MZ_WPAD_HOME  0x8000u

#define MZ_WPAD_EXT_NONE    0
#define MZ_WPAD_EXT_NUNCHUK 1
#define MZ_WPAD_EXT_CLASSIC 2

/* Bits do clButton (ordem do relatorio da extensao Classic). */
#define MZ_CL_UP     0x0001u
#define MZ_CL_LEFT   0x0002u
#define MZ_CL_ZR     0x0004u
#define MZ_CL_X      0x0008u
#define MZ_CL_A      0x0010u
#define MZ_CL_Y      0x0020u
#define MZ_CL_B      0x0040u
#define MZ_CL_ZL     0x0080u
#define MZ_CL_FULL_R 0x0200u
#define MZ_CL_PLUS   0x0400u
#define MZ_CL_HOME   0x0800u
#define MZ_CL_MINUS  0x1000u
#define MZ_CL_FULL_L 0x2000u
#define MZ_CL_DOWN   0x4000u
#define MZ_CL_RIGHT  0x8000u

typedef struct {
  int16_t x, y, size;
  uint8_t id, pad;
} MzIrObject; /* 8 bytes, como o IRObject do SDK */

/* Layout identico ao WPADData_t (core). */
typedef struct {
  uint16_t buttons;
  int16_t accelX, accelY, accelZ; /* resolucao 1024, repouso ~512 */
  MzIrObject ir[4];
  uint8_t ext, err;
} MzWpadCore; /* 42 bytes */

/* Nunchuk: +8 bytes (accel 3x s16 + stick 2x u8, resolucao 256). */
typedef struct {
  MzWpadCore core;
  int16_t ncAccX, ncAccY, ncAccZ;
  uint8_t ncStickX, ncStickY; /* 128 = centro, Y para cima */
} MzWpadNunchuk; /* 50 bytes */

/* Classic: +12 bytes. Cauda conforme decompilacoes publicas do SDK;
 * NAO verificada em hardware (ver docs/HID_BRAINSLUG_JOGOS.md). */
typedef struct {
  MzWpadCore core;
  uint16_t clButton;
  int16_t clLStickX, clLStickY, clRStickX, clRStickY; /* -512..512 */
  uint8_t clTriggerL, clTriggerR;                     /* 0..255 */
} MzWpadClassic; /* 54 bytes */

#define MZ_WPAD_CORE_SIZE    42u
#define MZ_WPAD_NUNCHUK_SIZE 50u
#define MZ_WPAD_CLASSIC_SIZE 54u

/* Tamanhos por WPADDataFormat_t (0..8), igual ao WPAD.h vendorizado. */
static unsigned mz_wpad_format_size(int format) {
  if (format >= 0 && format <= 2) return MZ_WPAD_CORE_SIZE;
  if (format >= 3 && format <= 5) return MZ_WPAD_NUNCHUK_SIZE;
  if (format >= 6 && format <= 8) return MZ_WPAD_CLASSIC_SIZE;
  return MZ_WPAD_CLASSIC_SIZE; /* desconhecido: maior buffer seguro */
}

/* ------------------------------------------------------------------ */
/* Modos + gesto Select                                                */
/* ------------------------------------------------------------------ */
enum MzEmuMode {
  MZ_MODE_GC = 0,      /* PAD GameCube (padrao, rodada anterior) */
  MZ_MODE_NUNCHUK = 1, /* Wiimote + Nunchuk */
  MZ_MODE_CLASSIC = 2, /* Wiimote + Classic Controller */
  MZ_MODE_COUNT = 3
};

#define MZ_SELECT_HOLD_MS 800u

typedef struct {
  uint8_t mode;          /* enum MzEmuMode */
  uint8_t select_down;   /* Select estava apertado no ultimo relatorio */
  uint8_t switched;      /* ja trocou neste aperto; suprime ate soltar */
  uint32_t down_since_ms;
} MzModeState;

static void mz_mode_init(MzModeState *m) {
  memset(m, 0, sizeof(*m));
  m->mode = MZ_MODE_GC;
}

/*
 * Alimenta o estado do Select a cada relatorio. Retorna 1 no relatorio
 * em que o modo trocou. select_suppressed() diz se a funcao do Select
 * (Z/Minus) deve ser mascarada neste relatorio.
 */
static int mz_mode_feed_select(MzModeState *m, int select_pressed,
                               uint32_t now_ms) {
  if (!select_pressed) {
    m->select_down = 0;
    m->switched = 0;
    return 0;
  }
  if (!m->select_down) {
    m->select_down = 1;
    m->switched = 0;
    m->down_since_ms = now_ms;
    return 0;
  }
  if (!m->switched &&
      (uint32_t)(now_ms - m->down_since_ms) >= MZ_SELECT_HOLD_MS) {
    m->mode = (uint8_t)((m->mode + 1) % MZ_MODE_COUNT);
    m->switched = 1;
    return 1;
  }
  return 0;
}

static int mz_mode_select_suppressed(const MzModeState *m) {
  return m->switched;
}

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */
static int mz_btn(const MzrState *s, int n) { /* n = 1..10 */
  return (s->buttons & (1u << (n - 1))) != 0;
}

/* -96..96 (Y p/ baixo) -> 0..255 com centro 128 e Y p/ cima. */
static uint8_t mz_stick_u8(int8_t v, int invert) {
  int x = mz_pad_axis(v);
  if (invert) x = -x;
  int r = 128 + x * 127 / 96;
  return (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
}

/* -96..96 -> -512..512 (stick Classic), Y p/ cima se invert. */
static int16_t mz_stick_s16(int8_t v, int invert) {
  int x = mz_pad_axis(v);
  if (invert) x = -x;
  return (int16_t)(x * 512 / 96);
}

/*
 * Pointer IR absoluto pelo stick direito (modelo Fakemote/ProMote):
 * centro do stick = centro da tela (512,384 numa camera 1024x768),
 * dois pontos separados na horizontal como a sensor bar. Stick solto
 * mantem o cursor no centro (nao some), igual ao modo absoluto deles.
 */
static void mz_wpad_fill_ir(const MzrState *s, MzWpadCore *core) {
  int cx = 512 + mz_pad_axis(s->rx) * 4; /* 128..896 */
  int cy = 384 + mz_pad_axis(s->ry) * 3; /* 96..672, Y p/ baixo */
  for (int i = 0; i < 4; i++) {
    core->ir[i].x = 1023;
    core->ir[i].y = 1023;
    core->ir[i].size = 0;
    core->ir[i].id = (uint8_t)i;
    core->ir[i].pad = 0;
  }
  core->ir[0].x = (int16_t)(cx - 64);
  core->ir[0].y = (int16_t)cy;
  core->ir[0].size = 4;
  core->ir[1].x = (int16_t)(cx + 64);
  core->ir[1].y = (int16_t)cy;
  core->ir[1].size = 4;
}

/* Accel de repouso + shake sintetico: fase alterna a cada ~60 ms
 * enquanto o botao de shake estiver apertado. */
#define MZ_ACCEL_REST 512
#define MZ_ACCEL_SHAKE 320
static int16_t mz_accel_shake(int shaking, uint32_t now_ms) {
  if (!shaking) return MZ_ACCEL_REST;
  return (int16_t)(MZ_ACCEL_REST +
                   (((now_ms / 60u) & 1u) ? MZ_ACCEL_SHAKE
                                           : -MZ_ACCEL_SHAKE));
}

static void mz_wpad_fill_core(const MzrState *s, int select_suppressed,
                              uint32_t now_ms, MzWpadCore *core) {
  memset(core, 0, sizeof(*core));
  uint16_t b = 0;
  if (s->up) b |= MZ_WPAD_UP;
  if (s->down) b |= MZ_WPAD_DOWN;
  if (s->left) b |= MZ_WPAD_LEFT;
  if (s->right) b |= MZ_WPAD_RIGHT;
  /* Select+Start juntos = HOME (suprime Minus/Plus do acorde). */
  int home = mz_btn(s, 7) && mz_btn(s, 8) && !select_suppressed;
  if (home) {
    b |= MZ_WPAD_HOME;
  } else {
    if (mz_btn(s, 7) && !select_suppressed) b |= MZ_WPAD_MINUS;
    if (mz_btn(s, 8)) b |= MZ_WPAD_PLUS;
  }
  core->buttons = b;
  core->accelX = mz_accel_shake(mz_btn(s, 10), now_ms); /* R3 = shake */
  core->accelY = MZ_ACCEL_REST;
  core->accelZ = MZ_ACCEL_REST;
  mz_wpad_fill_ir(s, core);
  core->err = 0;
}

/*
 * Modo Wiimote+Nunchuk:
 *   1=A 2=B 3=1 4=2, L=C, R=Z, Select(toque)=Minus, Start=Plus,
 *   Select+Start=HOME, D-pad=D-pad, stick esquerdo=stick do Nunchuk,
 *   stick direito=pointer IR, L3=shake Nunchuk, R3=shake Wiimote.
 */
static void mz_wpad_nunchuk_from_state(const MzrState *s,
                                       int select_suppressed,
                                       uint32_t now_ms,
                                       MzWpadNunchuk *out) {
  memset(out, 0, sizeof(*out));
  mz_wpad_fill_core(s, select_suppressed, now_ms, &out->core);
  uint16_t b = out->core.buttons;
  if (mz_btn(s, 1)) b |= MZ_WPAD_A;
  if (mz_btn(s, 2)) b |= MZ_WPAD_B;
  if (mz_btn(s, 3)) b |= MZ_WPAD_1;
  if (mz_btn(s, 4)) b |= MZ_WPAD_2;
  if (mz_btn(s, 5)) b |= MZ_WPAD_C;
  if (mz_btn(s, 6)) b |= MZ_WPAD_Z;
  out->core.buttons = b;
  out->core.ext = MZ_WPAD_EXT_NUNCHUK;
  out->ncAccX = mz_accel_shake(mz_btn(s, 9), now_ms); /* L3 */
  out->ncAccY = MZ_ACCEL_REST;
  out->ncAccZ = MZ_ACCEL_REST;
  out->ncStickX = mz_stick_u8(s->x, 0);
  out->ncStickY = mz_stick_u8(s->y, 1);
}

/*
 * Modo Classic:
 *   1=A 2=B 3=X 4=Y, L/R=gatilhos cheios (FULL_L/R + trigger 255),
 *   L3=ZL, R3=ZR, Select(toque)=Minus, Start=Plus, Select+Start=HOME,
 *   D-pad e os dois sticks diretos. O core Wiimote acompanha (A/B/
 *   D-pad/Minus/Plus/HOME) porque jogos leem os dois campos.
 */
static void mz_wpad_classic_from_state(const MzrState *s,
                                       int select_suppressed,
                                       uint32_t now_ms,
                                       MzWpadClassic *out) {
  memset(out, 0, sizeof(*out));
  mz_wpad_fill_core(s, select_suppressed, now_ms, &out->core);
  uint16_t b = out->core.buttons;
  if (mz_btn(s, 1)) b |= MZ_WPAD_A;
  if (mz_btn(s, 2)) b |= MZ_WPAD_B;
  out->core.buttons = b;
  out->core.ext = MZ_WPAD_EXT_CLASSIC;

  uint16_t c = 0;
  if (s->up) c |= MZ_CL_UP;
  if (s->down) c |= MZ_CL_DOWN;
  if (s->left) c |= MZ_CL_LEFT;
  if (s->right) c |= MZ_CL_RIGHT;
  if (mz_btn(s, 1)) c |= MZ_CL_A;
  if (mz_btn(s, 2)) c |= MZ_CL_B;
  if (mz_btn(s, 3)) c |= MZ_CL_X;
  if (mz_btn(s, 4)) c |= MZ_CL_Y;
  if (mz_btn(s, 5)) { c |= MZ_CL_FULL_L; out->clTriggerL = 255; }
  if (mz_btn(s, 6)) { c |= MZ_CL_FULL_R; out->clTriggerR = 255; }
  if (mz_btn(s, 9)) c |= MZ_CL_ZL;
  if (mz_btn(s, 10)) c |= MZ_CL_ZR;
  int home = mz_btn(s, 7) && mz_btn(s, 8) && !select_suppressed;
  if (home) {
    c |= MZ_CL_HOME;
  } else {
    if (mz_btn(s, 7) && !select_suppressed) c |= MZ_CL_MINUS;
    if (mz_btn(s, 8)) c |= MZ_CL_PLUS;
  }
  out->clButton = c;
  out->clLStickX = mz_stick_s16(s->x, 0);
  out->clLStickY = mz_stick_s16(s->y, 1);
  out->clRStickX = mz_stick_s16(s->rx, 0);
  out->clRStickY = mz_stick_s16(s->ry, 1);
}

/* Tamanho do status do modo (0 = modo GC, nao e WPAD). */
static unsigned mz_wpad_mode_size(int mode) {
  if (mode == MZ_MODE_NUNCHUK) return MZ_WPAD_NUNCHUK_SIZE;
  if (mode == MZ_MODE_CLASSIC) return MZ_WPAD_CLASSIC_SIZE;
  return 0;
}

static uint8_t mz_wpad_mode_ext(int mode) {
  if (mode == MZ_MODE_NUNCHUK) return MZ_WPAD_EXT_NUNCHUK;
  if (mode == MZ_MODE_CLASSIC) return MZ_WPAD_EXT_CLASSIC;
  return MZ_WPAD_EXT_NONE;
}

/*
 * Microntek 0079:0006 -> estado generico (mesmo layout do perfil
 * embutido em maizo_pad_map.h), para os modos WPAD reusarem o mapa.
 * Botao extra d[6]&0x08 vira L3 (shake/ZL conforme o modo).
 */
static int mz_state_from_microntek(const uint8_t *d, size_t len,
                                   MzrState *out) {
  if (!d || len < 7) return 0;
  memset(out, 0, sizeof(*out));
  uint16_t b = 0;
  if (d[5] & 0x40) b |= 1u << 0; /* 1=A */
  if (d[5] & 0x80) b |= 1u << 1; /* 2=B */
  if (d[5] & 0x20) b |= 1u << 2; /* 3=X */
  if (d[5] & 0x10) b |= 1u << 3; /* 4=Y */
  if (d[6] & 0x01) b |= 1u << 4; /* 5=L */
  if (d[6] & 0x02) b |= 1u << 5; /* 6=R */
  if (d[6] & 0x10) b |= 1u << 6; /* 7=Select */
  if (d[6] & 0x20) b |= 1u << 7; /* 8=Start */
  if (d[6] & 0x08) b |= 1u << 8; /* 9=L3 */
  out->buttons = b;
  switch (d[5] & 0x0f) {
    case 0: out->up = 1; break;
    case 1: out->up = 1; out->right = 1; break;
    case 2: out->right = 1; break;
    case 3: out->right = 1; out->down = 1; break;
    case 4: out->down = 1; break;
    case 5: out->down = 1; out->left = 1; break;
    case 6: out->left = 1; break;
    case 7: out->left = 1; out->up = 1; break;
    default: break;
  }
  out->x = (int8_t)(((int)d[0] - 128) * 96 / 127);
  out->y = (int8_t)(((int)d[1] - 128) * 96 / 127);
  out->rx = (int8_t)(((int)d[3] - 128) * 96 / 127);
  out->ry = (int8_t)(((int)d[4] - 128) * 96 / 127);
  return 1;
}
#endif
