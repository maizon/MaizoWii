/*
 * MaizoWii: modulo Brainslug de gamepads USB HID genericos dentro de
 * jogos de Wii com suporte a controle GameCube. GPL-2.0-or-later.
 *
 * Arquitetura baseada no wup-028-bslug de Alex "Chadderz" Chadwick
 * (MIT, ver LICENSE-CHADDERZ.txt): substituir PADRead/PADInit via
 * simbolos do jogo e falar com o IOS por /dev/usb/hid (v4 e v5).
 * Diferenca: em vez de um unico adaptador WUP-028, enumeramos qualquer
 * gamepad HID padrao, lemos o report descriptor, decodificamos com o
 * parser do MaizoWii (integrations/maizo_report.h) e mapeamos para
 * PADData (maizo_pad_map.h). Microntek 0079:0006 usa o perfil embutido.
 * Ate 4 gamepads simultaneos, um por porta GameCube. O PADRead nativo
 * continua sendo chamado e o HID so sobrescreve as portas que ocupa,
 * entao controle GameCube de verdade coexiste nas outras portas.
 *
 * Modos por gamepad (Select SEGURADO >=800 ms alterna, toque curto
 * mantem a funcao do modo): GC (PAD, padrao) -> Wiimote+Nunchuk ->
 * Classic -> GC. Os modos WPAD hookam WPADRead/WPADProbe/
 * WPADSetDataFormat do SDK (simbolos em symbols/wpad.xml, vindos do
 * netslug MIT) como substituicoes OPCIONAIS: jogo sem esses simbolos
 * boota igual e so o modo GC funciona. Conceito de troca de extensao
 * em runtime + pointer IR absoluto no stick direito inspirado no
 * Fakemote (xerpi) e no ProMote, que emulam no nivel IOS/Bluetooth;
 * aqui a emulacao e no WPAD do processo do jogo.
 *
 * Limites honestos: XInput/proprietario sem interface HID nao
 * funciona; rumble generico nao e enviado (sem output report
 * padrao); sem MotionPlus/giroscopio, accel e repouso + shake
 * sintetico e o IR e aproximacao (jogo de motion real nao fecha
 * 100%); NAO TESTADO em Wii fisico ainda
 * (ver docs/HID_BRAINSLUG_JOGOS.md).
 */
#include <bslug.h>
#include <rvl/cache.h>
#include <rvl/ipc.h>
#include <rvl/Pad.h>
#include <stdbool.h> /* WPAD.h vendorizado usa bool */
#include <rvl/WPAD.h>
#include "maizo_wpad_map.h"

BSLUG_MODULE_GAME("????");
BSLUG_MODULE_NAME("MaizoWii Generic USB HID Gamepads");
BSLUG_MODULE_VERSION("v1.1");
BSLUG_MODULE_AUTHOR("MaizoWii");
BSLUG_MODULE_LICENSE("GPL-2.0-or-later");

/* ------------------------------------------------------------------ */
/* Constantes                                                          */
/* ------------------------------------------------------------------ */
#define MZ_SLOTS 4
#define MZ_REPORT_MAX 128
#define MZ_DESCRIPTOR_MAX 512
#define MZ_TIMEOUT_MS 1500
#define ms * (243000 / 4) /* unidades de timebase, como no wup-028 */
#define DEV_USB_HID_PATH "/dev/usb/hid"

/* /dev/usb/hid v4 (IOS37/60) */
#define HID4_GET_DEVICE_CHANGE 0
#define HID4_CONTROL 2
#define HID4_INTERRUPT_IN 3
#define HID4_GET_VERSION 6
#define HID4_VERSION 0x00040001
#define HID4_CHANGE_SIZE 0x600

/* /dev/usb/hid v5 (IOS58+) */
#define HID5_GET_VERSION 0
#define HID5_GET_DEVICE_CHANGE 1
#define HID5_GET_DEVICE_PARAMETERS 3
#define HID5_ATTACH_FINISH 6
#define HID5_SET_RESUME 16
#define HID5_CONTROL 18
#define HID5_INTERRUPT 19
#define HID5_VERSION 0x00050001
#define HID5_CHANGE_SIZE 0x180
#define HID5_PARAMS_SIZE 0x60
#define HID5_PARAMS_DESC_OFFSET 36

#define OS_IPC_HEAP_HIGH ((void **)0x80003134)
#define MEM2_CARVE_SIZE 0x4000

/* ------------------------------------------------------------------ */
/* libc minima (o processo do jogo nao oferece libc confiavel)         */
/* ------------------------------------------------------------------ */
void *memset(void *dst, int c, size_t n) {
  uint8_t *d = (uint8_t *)dst;
  while (n--) *d++ = (uint8_t)c;
  return dst;
}
void *memcpy(void *dst, const void *src, size_t n) {
  uint8_t *d = (uint8_t *)dst;
  const uint8_t *s = (const uint8_t *)src;
  while (n--) *d++ = *s++;
  return dst;
}

/* ------------------------------------------------------------------ */
/* Estado                                                              */
/* ------------------------------------------------------------------ */
typedef struct {
  int32_t device_id;      /* -1 = livre */
  uint16_t vid, pid;
  uint8_t endpoint, report_len, kind; /* kind: 1=descritor 2=microntek */
  uint8_t polling;
  uint32_t generation;    /* invalida callbacks de ocupacao anterior */
  uint32_t written;       /* timebase do ultimo relatorio valido */
  MzModeState emu;        /* modo GC/Nunchuk/Classic + gesto Select */
  MzrMap map;
} MzSlot;

typedef struct {
  int32_t device_id;
  uint16_t vid, pid;
  uint8_t endpoint, report_len, iface;
  uint16_t descriptor_len;
  uint8_t is_hid, microntek;
} MzCandidate;

static MzSlot slots[MZ_SLOTS];
static PADData_t pad_data[MZ_SLOTS];
static MzWpadClassic wpad_data[MZ_SLOTS]; /* maior status WPAD */
static int wpad_format[MZ_SLOTS];         /* WPADDataFormat_t do jogo */
static MzCandidate candidates[8];
static int candidate_count, candidate_index;
static ios_fd_t hid_fd = -1;
static int hid_version; /* 4 ou 5 */
static int started;

/* Buffers IOS em MEM2 (alinhados a 32), recortados em my_start. */
static uint8_t *mem2_base;
static uint8_t *change_buf;    /* 0x600 */
static uint8_t *params_buf;    /* 0xC0 */
static uint8_t *ctrl_msg;      /* 64 */
static uint8_t *ctrl_data;     /* MZ_DESCRIPTOR_MAX */
static ioctlv *ctrl_argv;      /* 2 */
static ioctlv *slot_argv;      /* MZ_SLOTS * 2 */
static uint8_t *slot_msg;      /* MZ_SLOTS * 64 */
static uint8_t *slot_report;   /* MZ_SLOTS * MZ_REPORT_MAX */
static uint32_t *misc_buf;     /* 64: versao/resume/params-in */

static uint32_t mftb(void) {
  uint32_t r;
  asm volatile("mftb %0" : "=r"(r));
  return r;
}
static uint32_t isr_disable(void) {
  uint32_t isr, tmp;
  asm volatile("mfmsr %0; rlwinm %1, %0, 0, 0xFFFF7FFF; mtmsr %1"
               : "=r"(isr), "=r"(tmp));
  return isr;
}
static void isr_restore(uint32_t isr) {
  uint32_t tmp;
  asm volatile("mfmsr %0; rlwimi %0, %1, 0, 0x8000; mtmsr %0"
               : "=&r"(tmp) : "r"(isr));
}

/* Recorta MEM2 antes do jogo subir (mesma tecnica do wup-028-bslug):
 * buffers do IOS precisam ficar em MEM2 e o heap IPC comeca alto. */
void _start(void);
static void my_start(void) {
  uint8_t *top = (uint8_t *)*OS_IPC_HEAP_HIGH;
  top -= MEM2_CARVE_SIZE;
  *OS_IPC_HEAP_HIGH = top;
  mem2_base = top;
  change_buf = top;                 /* 0x0000..0x0600 */
  params_buf = top + 0x0600;        /* 0x0600..0x06C0 */
  ctrl_msg = top + 0x06C0;          /* 64 */
  ctrl_data = top + 0x0700;         /* 512 */
  ctrl_argv = (ioctlv *)(top + 0x0900);
  slot_argv = (ioctlv *)(top + 0x0920);
  slot_msg = top + 0x0A00;          /* 4*64 */
  slot_report = top + 0x0B00;       /* 4*128 */
  misc_buf = (uint32_t *)(top + 0x0D00);
  for (int i = 0; i < MZ_SLOTS; i++) {
    slots[i].device_id = -1;
    pad_data[i].error = PADData_ERROR_NO_CONNECTION;
    mz_mode_init(&slots[i].emu);
    wpad_format[i] = -1; /* jogo ainda nao chamou WPADSetDataFormat */
  }
  _start();
}
BSLUG_MUST_REPLACE(_start, my_start);

/* ------------------------------------------------------------------ */
/* Interface com o jogo                                                */
/* ------------------------------------------------------------------ */
static void on_dev_open(ios_fd_t fd, usr_t unused);

/* Comeca a enumeracao USB na primeira leitura de qualquer API: jogo
 * so-Wiimote pode nunca chamar PADRead. Chamar com ISR desabilitada. */
static void ensure_started(void) {
  if (!started) {
    started = 1;
    IOS_OpenAsync(DEV_USB_HID_PATH, 0, on_dev_open, NULL);
  }
}

static int slot_fresh(int i, uint32_t now) {
  return slots[i].device_id >= 0 && slots[i].polling &&
         now - slots[i].written <= (uint32_t)(MZ_TIMEOUT_MS ms);
}

static void myPADInit(void) { PADInit(); }

static void myPADRead(PADData_t result[MZ_SLOTS]) {
  PADRead(result); /* nativo primeiro: GC de verdade continua valendo */
  uint32_t isr = isr_disable();
  ensure_started();
  uint32_t now = mftb();
  for (int i = 0; i < MZ_SLOTS; i++) {
    if (slots[i].device_id < 0 || !slots[i].polling) continue;
    if (!slot_fresh(i, now)) {
      pad_data[i].error = PADData_ERROR_NO_CONNECTION;
      continue;
    }
    if (slots[i].emu.mode != MZ_MODE_GC) continue; /* virou Wiimote */
    result[i] = pad_data[i];
    if (pad_data[i].error == 0) pad_data[i].error = PADData_ERROR_2;
  }
  isr_restore(isr);
}

/* ------------------------------------------------------------------ */
/* WPAD emulado (Wiimote+Nunchuk / Classic)                            */
/* Substituicoes OPCIONAIS: sem simbolo no jogo, o loader nao instala */
/* o hook e as chamadas ao original abaixo nunca acontecem (o stub   */
/* de simbolo ausente so seria alcancado de dentro do hook).         */
/* ------------------------------------------------------------------ */
static void myWPADRead(int chan, WPADData_t *data) {
  WPADRead(chan, data); /* nativo primeiro: Wiimote real coexiste */
  if (chan < 0 || chan >= MZ_SLOTS || !data) return;
  uint32_t isr = isr_disable();
  ensure_started();
  if (slot_fresh(chan, mftb()) && slots[chan].emu.mode != MZ_MODE_GC) {
    unsigned mode_size = mz_wpad_mode_size(slots[chan].emu.mode);
    unsigned fmt_size = mz_wpad_format_size(wpad_format[chan]);
    unsigned n = mode_size < fmt_size ? mode_size : fmt_size;
    /* Respeita o buffer do formato que o jogo pediu: nunca escreve
     * alem dele, mesmo se o modo emulado for maior. */
    memcpy(data, &wpad_data[chan], n);
  }
  isr_restore(isr);
}

static WPADStatus_t myWPADProbe(int chan, WPADExtension_t *extension) {
  WPADStatus_t ret = WPADProbe(chan, extension);
  if (chan < 0 || chan >= MZ_SLOTS) return ret;
  uint32_t isr = isr_disable();
  ensure_started();
  if (slot_fresh(chan, mftb()) && slots[chan].emu.mode != MZ_MODE_GC) {
    if (extension)
      *extension = (WPADExtension_t)mz_wpad_mode_ext(slots[chan].emu.mode);
    ret = WPAD_STATUS_OK;
  }
  isr_restore(isr);
  return ret;
}

static int myWPADSetDataFormat(int chan, WPADDataFormat_t format) {
  int ret = WPADSetDataFormat(chan, format);
  if (chan >= 0 && chan < MZ_SLOTS) wpad_format[chan] = (int)format;
  return ret;
}

BSLUG_REPLACE(WPADRead, myWPADRead);
BSLUG_REPLACE(WPADProbe, myWPADProbe);
BSLUG_REPLACE(WPADSetDataFormat, myWPADSetDataFormat);

static void myPADControlMotor(int pad, int control) {
  /* Rumble so no controle nativo; gamepad HID generico nao tem output
   * report padrao de rumble, entao nao inventamos bytes. */
  PADControlMotor(pad, control);
}

BSLUG_MUST_REPLACE(PADInit, myPADInit);
BSLUG_MUST_REPLACE(PADRead, myPADRead);
BSLUG_REPLACE(PADControlMotor, myPADControlMotor);

/* ------------------------------------------------------------------ */
/* Polling por slot                                                    */
/* ------------------------------------------------------------------ */
static void on_poll(ios_ret_t ret, usr_t usr);
static int send_poll(int slot) {
  MzSlot *s = &slots[slot];
  uint8_t *msg = slot_msg + slot * 64;
  uint8_t *report = slot_report + slot * MZ_REPORT_MAX;
  memset(msg, 0, 64);
  DCFlushRange(report, MZ_REPORT_MAX);
  if (hid_version == 5) {
    *(int32_t *)(msg + 0) = s->device_id;   /* fd */
    *(uint32_t *)(msg + 8) = 0;             /* hid_intr_dir: IN */
    slot_argv[slot * 2 + 0].data = msg;
    slot_argv[slot * 2 + 0].len = 64;
    slot_argv[slot * 2 + 1].data = report;
    slot_argv[slot * 2 + 1].len = s->report_len;
    DCFlushRange(msg, 64);
    return IOS_IoctlvAsync(hid_fd, HID5_INTERRUPT, 1, 1,
                           &slot_argv[slot * 2], on_poll,
                           (usr_t)(uint32_t)(slot | (s->generation << 8)));
  }
  /* v4 req_args: padding16, device_no, endpoint, dLength, data */
  *(int32_t *)(msg + 16) = s->device_id;
  *(uint32_t *)(msg + 20) = s->endpoint;
  *(uint32_t *)(msg + 24) = s->report_len;
  *(void **)(msg + 28) = report;
  DCFlushRange(msg, 64);
  return IOS_IoctlAsync(hid_fd, HID4_INTERRUPT_IN, msg, 32, NULL, 0,
                        on_poll,
                        (usr_t)(uint32_t)(slot | (s->generation << 8)));
}

static void free_slot(int slot) {
  uint32_t isr = isr_disable();
  slots[slot].device_id = -1;
  slots[slot].polling = 0;
  slots[slot].generation++;
  mz_mode_init(&slots[slot].emu); /* replug volta ao modo GC */
  pad_data[slot].error = PADData_ERROR_NO_CONNECTION;
  isr_restore(isr);
}

static void on_poll(ios_ret_t ret, usr_t usr) {
  uint32_t tag = (uint32_t)usr;
  int slot = (int)(tag & 0xff);
  if (slot >= MZ_SLOTS) return;
  MzSlot *s = &slots[slot];
  if (s->device_id < 0 || s->generation != (tag >> 8)) return;
  if (ret < 0) { free_slot(slot); return; }
  unsigned len = ret > 0 ? (unsigned)ret : s->report_len;
  if (len > s->report_len) len = s->report_len;
  const uint8_t *report = slot_report + slot * MZ_REPORT_MAX;
  MzrState state;
  int ok = s->kind == 2
      ? mz_state_from_microntek(report, len, &state)
      : mzr_decode(&s->map, report, len, &state);
  if (ok) {
    uint32_t now_ms = mftb() / (uint32_t)(1 ms);
    int select = (state.buttons & (1u << 6)) != 0; /* botao 7 */
    uint32_t isr = isr_disable();
    mz_mode_feed_select(&s->emu, select, now_ms);
    int suppressed = mz_mode_select_suppressed(&s->emu);
    if (s->emu.mode == MZ_MODE_GC) {
      MzPadData decoded;
      mz_pad_from_state(&state, &decoded);
      if (suppressed) decoded.buttons &= (uint16_t)~MZ_PAD_Z;
      memcpy(&pad_data[slot], &decoded, sizeof(decoded));
    } else if (s->emu.mode == MZ_MODE_NUNCHUK) {
      mz_wpad_nunchuk_from_state(&state, suppressed, now_ms,
                                 (MzWpadNunchuk *)&wpad_data[slot]);
      pad_data[slot].error = PADData_ERROR_NO_CONNECTION;
    } else {
      mz_wpad_classic_from_state(&state, suppressed, now_ms,
                                 &wpad_data[slot]);
      pad_data[slot].error = PADData_ERROR_NO_CONNECTION;
    }
    s->written = mftb();
    isr_restore(isr);
  }
  if (send_poll(slot)) free_slot(slot);
}

static int claim_slot(const MzCandidate *c, int kind, const MzrMap *map) {
  for (int i = 0; i < MZ_SLOTS; i++) {
    if (slots[i].device_id >= 0) continue;
    MzSlot *s = &slots[i];
    s->device_id = c->device_id;
    s->vid = c->vid; s->pid = c->pid;
    s->endpoint = c->endpoint;
    s->report_len = c->report_len ? c->report_len : 8;
    if (s->report_len > MZ_REPORT_MAX) s->report_len = MZ_REPORT_MAX;
    s->kind = (uint8_t)kind;
    s->generation++;
    s->written = mftb() - (uint32_t)(MZ_TIMEOUT_MS ms); /* ate 1o relatorio */
    if (map) memcpy(&s->map, map, sizeof(*map));
    mz_mode_init(&s->emu);
    pad_data[i].error = PADData_ERROR_NO_CONNECTION;
    s->polling = 1;
    if (send_poll(i)) { free_slot(i); return 0; }
    return 1;
  }
  return 0; /* 4 portas ocupadas */
}

static int slot_has_device(int32_t id) {
  for (int i = 0; i < MZ_SLOTS; i++)
    if (slots[i].device_id == id) return 1;
  return 0;
}

/* ------------------------------------------------------------------ */
/* Candidatos: descritor de relatorio via control transfer             */
/* ------------------------------------------------------------------ */
static void next_candidate(void);
static void on_descriptor(ios_ret_t ret, usr_t usr) {
  (void)usr;
  MzCandidate *c = &candidates[candidate_index];
  if (ret >= 0) {
    unsigned len = ret > 0 ? (unsigned)ret : c->descriptor_len;
    if (len > MZ_DESCRIPTOR_MAX) len = MZ_DESCRIPTOR_MAX;
    MzrMap map;
    if (mzr_parse(ctrl_data, len, &map))
      claim_slot(c, 1, &map);
    /* sem parse = nao e gamepad padrao (teclado/mouse/XInput): ignora */
  }
  candidate_index++;
  next_candidate();
}

static int send_descriptor_request(const MzCandidate *c) {
  uint16_t len = c->descriptor_len;
  if (!len || len > MZ_DESCRIPTOR_MAX) len = 256;
  memset(ctrl_msg, 0, 64);
  memset(ctrl_data, 0, MZ_DESCRIPTOR_MAX);
  DCFlushRange(ctrl_data, MZ_DESCRIPTOR_MAX);
  if (hid_version == 5) {
    *(int32_t *)(ctrl_msg + 0) = c->device_id;
    ctrl_msg[8] = 0x81;  /* device->host | interface */
    ctrl_msg[9] = 6;     /* GET_DESCRIPTOR */
    *(uint16_t *)(ctrl_msg + 10) = 0x2200; /* report descriptor */
    *(uint16_t *)(ctrl_msg + 12) = c->iface;
    *(uint16_t *)(ctrl_msg + 14) = len;
    *(void **)(ctrl_msg + 16) = ctrl_data;
    ctrl_argv[0].data = ctrl_msg; ctrl_argv[0].len = 64;
    ctrl_argv[1].data = ctrl_data; ctrl_argv[1].len = len;
    DCFlushRange(ctrl_msg, 64);
    return IOS_IoctlvAsync(hid_fd, HID5_CONTROL, 1, 1, ctrl_argv,
                           on_descriptor, NULL);
  }
  *(int32_t *)(ctrl_msg + 16) = c->device_id;
  ctrl_msg[20] = 0x81;
  ctrl_msg[21] = 6;
  *(uint16_t *)(ctrl_msg + 22) = 0x2200;
  *(uint16_t *)(ctrl_msg + 24) = c->iface;
  *(uint16_t *)(ctrl_msg + 26) = len;
  *(void **)(ctrl_msg + 28) = ctrl_data;
  DCFlushRange(ctrl_msg, 64);
  return IOS_IoctlAsync(hid_fd, HID4_CONTROL, ctrl_msg, 32, NULL, 0,
                        on_descriptor, NULL);
}

/* v5: resume + parametros (descritores) antes do control transfer. */
static void on_params(ios_ret_t ret, usr_t usr);
static void on_resume(ios_ret_t ret, usr_t usr) {
  (void)usr;
  MzCandidate *c = &candidates[candidate_index];
  if (ret < 0) { candidate_index++; next_candidate(); return; }
  memset(misc_buf, 0, 32);
  misc_buf[0] = (uint32_t)c->device_id;
  memset(params_buf, 0, HID5_PARAMS_SIZE);
  DCFlushRange(misc_buf, 32);
  DCFlushRange(params_buf, HID5_PARAMS_SIZE);
  if (IOS_IoctlAsync(hid_fd, HID5_GET_DEVICE_PARAMETERS, misc_buf, 0x20,
                     params_buf, HID5_PARAMS_SIZE, on_params, NULL)) {
    candidate_index++;
    next_candidate();
  }
}

/* Varre descritores USB (device/config/interface/HID/endpoints) num
 * buffer onde cada descritor e alinhado a 4 bytes (formato do IOS). */
static void scan_descriptors(const uint8_t *buf, unsigned size,
                             MzCandidate *c) {
  unsigned pos = 0;
  while (pos + 2 <= size && buf[pos] >= 2) {
    unsigned len = buf[pos], type = buf[pos + 1];
    if (len > size - pos) break;
    if (type == 4 && len >= 9) {          /* interface */
      c->iface = buf[pos + 2];
      c->is_hid = buf[pos + 5] == 3;
    } else if (type == 0x21 && len >= 9) {/* HID */
      if (buf[pos + 6] == 0x22)
        c->descriptor_len = (uint16_t)(buf[pos + 7] | (buf[pos + 8] << 8));
    } else if (type == 5 && len >= 7) {   /* endpoint */
      uint8_t addr = buf[pos + 2], attr = buf[pos + 3];
      unsigned packet = (buf[pos + 4] | (buf[pos + 5] << 8)) & 0x07ff;
      if ((addr & 0x80) && (attr & 3) == 3 && packet &&
          packet <= MZ_REPORT_MAX && !c->endpoint) {
        c->endpoint = addr;
        c->report_len = (uint8_t)packet;
      }
    }
    pos += (len + 3) & ~3u;
  }
}

static void on_params(ios_ret_t ret, usr_t usr) {
  (void)usr;
  MzCandidate *c = &candidates[candidate_index];
  if (ret >= 0)
    scan_descriptors(params_buf + HID5_PARAMS_DESC_OFFSET,
                     HID5_PARAMS_SIZE - HID5_PARAMS_DESC_OFFSET, c);
  if (!c->endpoint || (!c->is_hid && !c->microntek)) {
    candidate_index++;
    next_candidate();
    return;
  }
  if (c->microntek) {
    claim_slot(c, 2, NULL);
    candidate_index++;
    next_candidate();
    return;
  }
  if (send_descriptor_request(c)) {
    candidate_index++;
    next_candidate();
  }
}

static void rearm_device_change(void);
static void next_candidate(void) {
  while (candidate_index < candidate_count) {
    MzCandidate *c = &candidates[candidate_index];
    if (slot_has_device(c->device_id)) { candidate_index++; continue; }
    if (hid_version == 5) {
      memset(misc_buf, 0, 32);
      misc_buf[0] = (uint32_t)c->device_id;
      misc_buf[2] = 1; /* resume */
      DCFlushRange(misc_buf, 32);
      if (!IOS_IoctlAsync(hid_fd, HID5_SET_RESUME, misc_buf, 0x20,
                          NULL, 0, on_resume, NULL))
        return;
      candidate_index++;
      continue;
    }
    /* v4: descritores ja vieram no device change */
    if (!c->endpoint || (!c->is_hid && !c->microntek)) {
      candidate_index++;
      continue;
    }
    if (c->microntek) {
      claim_slot(c, 2, NULL);
      candidate_index++;
      continue;
    }
    if (!send_descriptor_request(c)) return;
    candidate_index++;
  }
  rearm_device_change();
}

/* ------------------------------------------------------------------ */
/* Enumeracao / device change                                          */
/* ------------------------------------------------------------------ */
static void on_change4(ios_ret_t ret, usr_t usr);
static void on_change5(ios_ret_t ret, usr_t usr);
static void on_attach5(ios_ret_t ret, usr_t count);

static void rearm_device_change(void) {
  if (hid_version == 5) {
    DCFlushRange(change_buf, HID5_CHANGE_SIZE);
    IOS_IoctlAsync(hid_fd, HID5_GET_DEVICE_CHANGE, NULL, 0,
                   change_buf, HID5_CHANGE_SIZE, on_change5, NULL);
  } else {
    DCFlushRange(change_buf, HID4_CHANGE_SIZE);
    IOS_IoctlAsync(hid_fd, HID4_GET_DEVICE_CHANGE, NULL, 0,
                   change_buf, HID4_CHANGE_SIZE, on_change4, NULL);
  }
}

static void drop_absent_slots(const int32_t *ids, int count) {
  for (int i = 0; i < MZ_SLOTS; i++) {
    if (slots[i].device_id < 0) continue;
    int present = 0;
    for (int j = 0; j < count; j++)
      if (ids[j] == slots[i].device_id) present = 1;
    if (!present) free_slot(i);
  }
}

static void on_change4(ios_ret_t ret, usr_t usr) {
  (void)usr;
  if (ret < 0) return; /* shutdown/erro: para de enumerar */
  candidate_count = 0;
  int32_t ids[16];
  int id_count = 0;
  unsigned pos = 0;
  while (pos + 8 <= HID4_CHANGE_SIZE) {
    uint32_t size = *(uint32_t *)(change_buf + pos);
    int32_t id = *(int32_t *)(change_buf + pos + 4);
    if (size == 0xffffffffu || size < 8 || pos + size > HID4_CHANGE_SIZE)
      break;
    if (id_count < 16) ids[id_count++] = id;
    if (candidate_count < 8 && size >= 8 + 18) {
      MzCandidate *c = &candidates[candidate_count];
      memset(c, 0, sizeof(*c));
      c->device_id = id;
      /* device descriptor logo apos o cabecalho de 8 bytes */
      c->vid = (uint16_t)(change_buf[pos + 8 + 8] |
                          (change_buf[pos + 8 + 9] << 8));
      c->pid = (uint16_t)(change_buf[pos + 8 + 10] |
                          (change_buf[pos + 8 + 11] << 8));
      c->microntek = c->vid == 0x0079 && c->pid == 0x0006;
      scan_descriptors(change_buf + pos + 8, size - 8, c);
      candidate_count++;
    }
    pos += size;
  }
  drop_absent_slots(ids, id_count);
  candidate_index = 0;
  next_candidate();
}

static void on_change5(ios_ret_t ret, usr_t usr) {
  (void)usr;
  if (ret < 0) return;
  IOS_IoctlAsync(hid_fd, HID5_ATTACH_FINISH, NULL, 0, NULL, 0,
                 on_attach5, (usr_t)(uint32_t)ret);
}

static void on_attach5(ios_ret_t ret, usr_t count_usr) {
  if (ret < 0) { rearm_device_change(); return; }
  int count = (int)(uint32_t)count_usr;
  if (count > 32) count = 32;
  candidate_count = 0;
  int32_t ids[32];
  for (int i = 0; i < count; i++) {
    uint32_t *entry = (uint32_t *)(change_buf + i * 12);
    int32_t id = (int32_t)entry[0];
    uint32_t vid_pid = entry[1];
    ids[i] = id;
    if (candidate_count < 8) {
      MzCandidate *c = &candidates[candidate_count];
      memset(c, 0, sizeof(*c));
      c->device_id = id;
      c->vid = (uint16_t)(vid_pid >> 16);
      c->pid = (uint16_t)vid_pid;
      c->microntek = c->vid == 0x0079 && c->pid == 0x0006;
      candidate_count++;
    }
  }
  drop_absent_slots(ids, count);
  candidate_index = 0;
  next_candidate();
}

/* ------------------------------------------------------------------ */
/* Abertura e deteccao de versao                                       */
/* ------------------------------------------------------------------ */
static void on_version5(ios_ret_t ret, usr_t usr) {
  (void)usr;
  if (ret == 0 && misc_buf[0] == HID5_VERSION) {
    hid_version = 5;
    rearm_device_change();
  }
  /* IOS sem /dev/usb/hid compativel (ex.: IOS36): modulo fica inerte */
}
static void on_version4(ios_ret_t ret, usr_t usr) {
  (void)usr;
  if (ret == HID4_VERSION) {
    hid_version = 4;
    rearm_device_change();
    return;
  }
  memset(misc_buf, 0, 32);
  DCFlushRange(misc_buf, 32);
  IOS_IoctlAsync(hid_fd, HID5_GET_VERSION, NULL, 0, misc_buf, 0x20,
                 on_version5, NULL);
}
static void on_dev_open(ios_fd_t fd, usr_t unused) {
  (void)unused;
  if (fd < 0) return;
  hid_fd = fd;
  IOS_IoctlAsync(hid_fd, HID4_GET_VERSION, NULL, 0, NULL, 0,
                 on_version4, NULL);
}
