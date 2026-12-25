/*
 * MaizoWii: mapeamento portatil relatorio HID -> PADStatus (GameCube),
 * GPL-2.0-or-later. Sem headers de Wii: o modulo Brainslug e os testes
 * host compilam exatamente este codigo.
 *
 * Convencao de botoes genericos (mesma do frontend, maizo_hid.inc):
 *   1=A 2=B 3=X 4=Y 5=L 6=R 7=Select/Z 8=Start 9=L3 10=R3
 * L3/R3 viram clique de gatilho (slider cheio) porque o PAD do GameCube
 * nao tem clique de analogico; Select vira Z (o GC nao tem Select).
 * Eixos: MzrState ja vem escalado para -96..96 com Y para baixo
 * (convencao HID); o PAD espera Y para cima, entao invertemos aqui.
 */
#ifndef MAIZO_PAD_MAP_H
#define MAIZO_PAD_MAP_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "../maizo_report.h"

/* Bits identicos aos de rvl/Pad.h (SDK) para nao depender dele aqui. */
#define MZ_PAD_DL    (1u << 0)
#define MZ_PAD_DR    (1u << 1)
#define MZ_PAD_DD    (1u << 2)
#define MZ_PAD_DU    (1u << 3)
#define MZ_PAD_Z     (1u << 4)
#define MZ_PAD_R     (1u << 5)
#define MZ_PAD_L     (1u << 6)
#define MZ_PAD_A     (1u << 8)
#define MZ_PAD_B     (1u << 9)
#define MZ_PAD_X     (1u << 10)
#define MZ_PAD_Y     (1u << 11)
#define MZ_PAD_START (1u << 12)

#define MZ_PAD_OK              0
#define MZ_PAD_NO_CONNECTION  (-1)
#define MZ_PAD_ERR2           (-2)

/* Layout identico ao PADData_t de rvl/Pad.h (12 bytes). */
typedef struct {
  uint16_t buttons;
  int8_t aStickX, aStickY, cStickX, cStickY;
  uint8_t sliderL, sliderR;
  uint8_t _unknown8, _unknown9;
  int8_t error;
  uint8_t _unknownb;
} MzPadData;

#define MZ_PAD_DEADZONE 12 /* em unidades -96..96; stick gasto nao anda sozinho */

static int8_t mz_pad_axis(int8_t v) {
  if (v > -MZ_PAD_DEADZONE && v < MZ_PAD_DEADZONE) return 0;
  return v;
}

static void mz_pad_disconnected(MzPadData *out) {
  memset(out, 0, sizeof(*out));
  out->error = MZ_PAD_NO_CONNECTION;
}

/* Estado generico decodificado pelo descritor -> PAD. */
static void mz_pad_from_state(const MzrState *s, MzPadData *out) {
  memset(out, 0, sizeof(*out));
  uint16_t b = 0;
  if (s->buttons & (1u << 0)) b |= MZ_PAD_A;
  if (s->buttons & (1u << 1)) b |= MZ_PAD_B;
  if (s->buttons & (1u << 2)) b |= MZ_PAD_X;
  if (s->buttons & (1u << 3)) b |= MZ_PAD_Y;
  if (s->buttons & (1u << 4)) { b |= MZ_PAD_L; out->sliderL = 255; }
  if (s->buttons & (1u << 5)) { b |= MZ_PAD_R; out->sliderR = 255; }
  if (s->buttons & (1u << 6)) b |= MZ_PAD_Z;      /* Select -> Z */
  if (s->buttons & (1u << 7)) b |= MZ_PAD_START;
  if (s->buttons & (1u << 8)) { b |= MZ_PAD_L; out->sliderL = 255; } /* L3 */
  if (s->buttons & (1u << 9)) { b |= MZ_PAD_R; out->sliderR = 255; } /* R3 */
  if (s->up) b |= MZ_PAD_DU;
  if (s->down) b |= MZ_PAD_DD;
  if (s->left) b |= MZ_PAD_DL;
  if (s->right) b |= MZ_PAD_DR;
  out->buttons = b;
  out->aStickX = mz_pad_axis(s->x);
  out->aStickY = mz_pad_axis((int8_t)-s->y);
  out->cStickX = mz_pad_axis(s->rx);
  out->cStickY = mz_pad_axis((int8_t)-s->ry);
  out->error = MZ_PAD_OK;
}

/* Relatorio bruto -> PAD via mapa de descritor. 0 = relatorio invalido. */
static int mz_pad_from_report(const MzrMap *map, const uint8_t *data,
                              size_t len, MzPadData *out) {
  MzrState s;
  if (!mzr_decode(map, data, len, &s)) return 0;
  mz_pad_from_state(&s, out);
  return 1;
}

/*
 * Microntek 0079:0006 (perfil embutido, mesmo layout do frontend e do
 * controller.ini comum do Nintendont): eixos nos bytes 0,1,3,4; hat de
 * 3 bits no nibble baixo do byte 5; botoes nos bytes 5/6.
 */
static int mz_pad_from_microntek(const uint8_t *d, size_t len, MzPadData *out) {
  if (!d || len < 7) return 0;
  memset(out, 0, sizeof(*out));
  uint16_t b = 0;
  if (d[5] & 0x40) b |= MZ_PAD_A;
  if (d[5] & 0x80) b |= MZ_PAD_B;
  if (d[5] & 0x20) b |= MZ_PAD_X;
  if (d[5] & 0x10) b |= MZ_PAD_Y;
  if (d[6] & 0x01) { b |= MZ_PAD_L; out->sliderL = 255; }
  if (d[6] & 0x02) { b |= MZ_PAD_R; out->sliderR = 255; }
  if (d[6] & 0x20) b |= MZ_PAD_START;
  if (d[6] & 0x10) b |= MZ_PAD_Z;                /* Select -> Z */
  if (d[6] & 0x08) b |= MZ_PAD_Z;
  switch (d[5] & 0x0f) {                          /* hat: 0=N .. 7=NO, 8+=neutro */
    case 0: b |= MZ_PAD_DU; break;
    case 1: b |= MZ_PAD_DU | MZ_PAD_DR; break;
    case 2: b |= MZ_PAD_DR; break;
    case 3: b |= MZ_PAD_DR | MZ_PAD_DD; break;
    case 4: b |= MZ_PAD_DD; break;
    case 5: b |= MZ_PAD_DD | MZ_PAD_DL; break;
    case 6: b |= MZ_PAD_DL; break;
    case 7: b |= MZ_PAD_DL | MZ_PAD_DU; break;
    default: break;
  }
  out->buttons = b;
  out->aStickX = mz_pad_axis((int8_t)(((int)d[0] - 128) * 96 / 127));
  out->aStickY = mz_pad_axis((int8_t)(-(((int)d[1] - 128) * 96 / 127)));
  out->cStickX = mz_pad_axis((int8_t)(((int)d[3] - 128) * 96 / 127));
  out->cStickY = mz_pad_axis((int8_t)(-(((int)d[4] - 128) * 96 / 127)));
  out->error = MZ_PAD_OK;
  return 1;
}
#endif
