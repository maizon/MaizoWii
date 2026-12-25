/*
 * MaizoWii unified frontend input mapping (GPL-2.0-or-later).
 *
 * Portable on purpose: production (source/input.c) and host tests
 * (tools/test_input_map.py) compile exactly this code. Every physical
 * device is translated into the same abstract action mask, so every
 * screen behaves identically no matter which controller is in hand:
 *
 *   MZ_ACT_ACCEPT   confirm / start game          (A, Enter)
 *   MZ_ACT_BACK     back / cancel                 (B, Esc)
 *   MZ_ACT_SEARCH   search                        (X, Wiimote 1, F2)
 *   MZ_ACT_DETAIL   details / game options        (Y, Wiimote 2, C)
 *   MZ_ACT_SETTINGS options menu                  (Start, Classic +, F1)
 *   MZ_ACT_HOME     go home / open menu at home   (HOME, Home key)
 *   MZ_ACT_REFRESH  context action: reindex at home, favorite in
 *                   library/detail, HID diagnostic in settings
 *                   (GC Z, Classic -, Select, F key)
 *   MZ_ACT_TAB_*    previous/next system          (L/R, -/+, Q/E)
 *   MZ_ACT_PAGE_*   jump a page in long lists     (C-stick Y, PgUp/Dn)
 */
#ifndef MAIZO_INPUT_MAP_H
#define MAIZO_INPUT_MAP_H
#include <stdint.h>

enum {
 MZ_ACT_UP=1u<<0, MZ_ACT_DOWN=1u<<1, MZ_ACT_LEFT=1u<<2, MZ_ACT_RIGHT=1u<<3,
 MZ_ACT_ACCEPT=1u<<4, MZ_ACT_BACK=1u<<5, MZ_ACT_SEARCH=1u<<6,
 MZ_ACT_DETAIL=1u<<7, MZ_ACT_TAB_PREV=1u<<8, MZ_ACT_TAB_NEXT=1u<<9,
 MZ_ACT_SETTINGS=1u<<10, MZ_ACT_REFRESH=1u<<11, MZ_ACT_HOME=1u<<12,
 MZ_ACT_PAGE_UP=1u<<13, MZ_ACT_PAGE_DOWN=1u<<14
};
#define MZ_ACT_DIRS (MZ_ACT_UP|MZ_ACT_DOWN|MZ_ACT_LEFT|MZ_ACT_RIGHT)
#define MZ_ACT_REPEATABLE (MZ_ACT_DIRS|MZ_ACT_TAB_PREV|MZ_ACT_TAB_NEXT)

/* libogc PAD (GameCube) button bits. input.c static-asserts these
 * against the real PAD_BUTTON_* constants so they can never drift. */
enum {
 MZ_PAD_LEFT=0x0001, MZ_PAD_RIGHT=0x0002, MZ_PAD_DOWN=0x0004,
 MZ_PAD_UP=0x0008, MZ_PAD_Z=0x0010, MZ_PAD_R=0x0020, MZ_PAD_L=0x0040,
 MZ_PAD_A=0x0100, MZ_PAD_B=0x0200, MZ_PAD_X=0x0400, MZ_PAD_Y=0x0800,
 MZ_PAD_START=0x1000
};
static uint32_t mz_map_gc(uint32_t c){
 uint32_t m=0;
 if(c&MZ_PAD_UP)m|=MZ_ACT_UP;
 if(c&MZ_PAD_DOWN)m|=MZ_ACT_DOWN;
 if(c&MZ_PAD_LEFT)m|=MZ_ACT_LEFT;
 if(c&MZ_PAD_RIGHT)m|=MZ_ACT_RIGHT;
 if(c&MZ_PAD_A)m|=MZ_ACT_ACCEPT;
 if(c&MZ_PAD_B)m|=MZ_ACT_BACK;
 if(c&MZ_PAD_X)m|=MZ_ACT_SEARCH;
 if(c&MZ_PAD_Y)m|=MZ_ACT_DETAIL;
 if(c&MZ_PAD_L)m|=MZ_ACT_TAB_PREV;
 if(c&MZ_PAD_R)m|=MZ_ACT_TAB_NEXT;
 if(c&MZ_PAD_START)m|=MZ_ACT_SETTINGS;
 if(c&MZ_PAD_Z)m|=MZ_ACT_REFRESH;
 return m;
}

/* libogc WPAD bits: Wiimote core in the low half, Nunchuk and Classic
 * expansion buttons shifted <<16 inside WPAD_ButtonsHeld(). The old
 * frontend only read the core bits, so Classic/Nunchuk were dead. */
enum {
 MZ_WPAD_2=0x0001, MZ_WPAD_1=0x0002, MZ_WPAD_B=0x0004, MZ_WPAD_A=0x0008,
 MZ_WPAD_MINUS=0x0010, MZ_WPAD_HOME=0x0080, MZ_WPAD_LEFT=0x0100,
 MZ_WPAD_RIGHT=0x0200, MZ_WPAD_DOWN=0x0400, MZ_WPAD_UP=0x0800,
 MZ_WPAD_PLUS=0x1000,
 MZ_NUNCHUK_Z=0x0001<<16, MZ_NUNCHUK_C=0x0002<<16,
 MZ_CLASSIC_UP=0x0001<<16, MZ_CLASSIC_LEFT=0x0002<<16,
 MZ_CLASSIC_ZR=0x0004<<16, MZ_CLASSIC_X=0x0008<<16,
 MZ_CLASSIC_A=0x0010<<16, MZ_CLASSIC_Y=0x0020<<16,
 MZ_CLASSIC_B=0x0040<<16, MZ_CLASSIC_ZL=0x0080<<16,
 MZ_CLASSIC_R=0x0200<<16, MZ_CLASSIC_PLUS=0x0400<<16,
 MZ_CLASSIC_HOME=0x0800<<16, MZ_CLASSIC_MINUS=0x1000<<16,
 MZ_CLASSIC_L=0x2000<<16, MZ_CLASSIC_DOWN=0x4000<<16,
 MZ_CLASSIC_RIGHT=0x8000<<16
};
/* expansion: 0 none, 1 nunchuk, 2 classic (WPAD_EXP_* values).
 * Nunchuk and Classic share the <<16 space, so the type decides. */
static uint32_t mz_map_wpad(uint32_t w,int expansion){
 uint32_t m=0;
 if(w&MZ_WPAD_UP)m|=MZ_ACT_UP;
 if(w&MZ_WPAD_DOWN)m|=MZ_ACT_DOWN;
 if(w&MZ_WPAD_LEFT)m|=MZ_ACT_LEFT;
 if(w&MZ_WPAD_RIGHT)m|=MZ_ACT_RIGHT;
 if(w&MZ_WPAD_A)m|=MZ_ACT_ACCEPT;
 if(w&MZ_WPAD_B)m|=MZ_ACT_BACK;
 if(w&MZ_WPAD_1)m|=MZ_ACT_SEARCH;
 if(w&MZ_WPAD_2)m|=MZ_ACT_DETAIL;
 if(w&MZ_WPAD_HOME)m|=MZ_ACT_HOME;
 if(expansion==2){
  if(w&MZ_CLASSIC_UP)m|=MZ_ACT_UP;
  if(w&MZ_CLASSIC_DOWN)m|=MZ_ACT_DOWN;
  if(w&MZ_CLASSIC_LEFT)m|=MZ_ACT_LEFT;
  if(w&MZ_CLASSIC_RIGHT)m|=MZ_ACT_RIGHT;
  if(w&MZ_CLASSIC_A)m|=MZ_ACT_ACCEPT;
  if(w&MZ_CLASSIC_B)m|=MZ_ACT_BACK;
  if(w&MZ_CLASSIC_X)m|=MZ_ACT_SEARCH;
  if(w&MZ_CLASSIC_Y)m|=MZ_ACT_DETAIL;
  if(w&MZ_CLASSIC_L)m|=MZ_ACT_TAB_PREV;
  if(w&MZ_CLASSIC_R)m|=MZ_ACT_TAB_NEXT;
  if(w&MZ_CLASSIC_ZL)m|=MZ_ACT_TAB_PREV;
  if(w&MZ_CLASSIC_ZR)m|=MZ_ACT_TAB_NEXT;
  if(w&MZ_CLASSIC_PLUS)m|=MZ_ACT_SETTINGS;
  if(w&MZ_CLASSIC_MINUS)m|=MZ_ACT_REFRESH;
  if(w&MZ_CLASSIC_HOME)m|=MZ_ACT_HOME;
  /* Wiimote -/+ stay system tabs even with a Classic attached. */
  if(w&MZ_WPAD_MINUS)m|=MZ_ACT_TAB_PREV;
  if(w&MZ_WPAD_PLUS)m|=MZ_ACT_TAB_NEXT;
 }else{
  if(w&MZ_WPAD_MINUS)m|=MZ_ACT_TAB_PREV;
  if(w&MZ_WPAD_PLUS)m|=MZ_ACT_TAB_NEXT;
  if(expansion==1){
   if(w&MZ_NUNCHUK_C)m|=MZ_ACT_DETAIL;
   if(w&MZ_NUNCHUK_Z)m|=MZ_ACT_SEARCH;
  }
 }
 return m;
}

/* USB HID keyboard (boot protocol usage IDs, page 0x07). */
static uint32_t mz_map_key_usage(unsigned usage){
 switch(usage){
 case 0x28: case 0x58: return MZ_ACT_ACCEPT;      /* Enter, keypad Enter */
 case 0x29: return MZ_ACT_BACK;                    /* Esc */
 case 0x2a: return MZ_ACT_BACK;                    /* Backspace */
 case 0x2b: return MZ_ACT_SETTINGS;                /* Tab */
 case 0x3a: return MZ_ACT_SETTINGS;                /* F1 */
 case 0x3b: return MZ_ACT_SEARCH;                  /* F2 */
 case 0x4a: return MZ_ACT_HOME;                    /* Home */
 case 0x4b: return MZ_ACT_PAGE_UP;                 /* PageUp */
 case 0x4e: return MZ_ACT_PAGE_DOWN;               /* PageDown */
 case 0x4d: return MZ_ACT_PAGE_DOWN;               /* End */
 case 0x4f: return MZ_ACT_RIGHT;
 case 0x50: return MZ_ACT_LEFT;
 case 0x51: return MZ_ACT_DOWN;
 case 0x52: return MZ_ACT_UP;
 case 0x14: return MZ_ACT_TAB_PREV;                /* Q */
 case 0x08: return MZ_ACT_TAB_NEXT;                /* E */
 case 0x2d: return MZ_ACT_TAB_PREV;                /* - */
 case 0x2e: return MZ_ACT_TAB_NEXT;                /* = / + */
 case 0x09: return MZ_ACT_REFRESH;                 /* F (favorite) */
 case 0x1a: return MZ_ACT_UP;                      /* W */
 case 0x16: return MZ_ACT_DOWN;                    /* S */
 case 0x04: return MZ_ACT_LEFT;                    /* A */
 case 0x07: return MZ_ACT_RIGHT;                   /* D */
 default: return 0;
 }
}
/* Character for direct typing in search; 0 = not a text key.
 * shift: either shift modifier held. Only what the search alphabet
 * and game names need: letters, digits, space and '-'. */
static char mz_key_char(unsigned usage,int shift){
 if(usage>=0x04&&usage<=0x1d){ /* a..z */
  char c=(char)('a'+(usage-0x04));
  return shift?(char)(c-'a'+'A'):c;
 }
 if(usage>=0x1e&&usage<=0x26)return (char)('1'+(usage-0x1e)); /* 1..9 */
 if(usage==0x27)return '0';
 if(usage>=0x59&&usage<=0x61)return (char)('1'+(usage-0x59)); /* keypad */
 if(usage==0x62)return '0';
 if(usage==0x2c)return ' ';
 if(usage==0x2d)return '-';
 return 0;
}

/* Analog axis -> direction bits with a configurable deadzone.
 * value/deadzone share the caller's scale (GC/HID sticks ~+-100). */
static uint32_t mz_axis_dirs(int x,int y,int deadzone){
 uint32_t m=0;
 if(deadzone<5)deadzone=5;
 if(x<-deadzone)m|=MZ_ACT_LEFT;
 if(x>deadzone)m|=MZ_ACT_RIGHT;
 if(y<-deadzone)m|=MZ_ACT_DOWN; /* stick Y grows upward on Wii/GC */
 if(y>deadzone)m|=MZ_ACT_UP;
 return m;
}
/* Right/C-stick: horizontal switches system, vertical pages. */
static uint32_t mz_cstick_dirs(int x,int y,int deadzone){
 uint32_t m=0;
 if(deadzone<5)deadzone=5;
 if(x<-deadzone)m|=MZ_ACT_TAB_PREV;
 if(x>deadzone)m|=MZ_ACT_TAB_NEXT;
 if(y>deadzone)m|=MZ_ACT_PAGE_UP;
 if(y<-deadzone)m|=MZ_ACT_PAGE_DOWN;
 return m;
}

/* Key repeat: initial delay, then repeats that accelerate from
 * `rate` frames apart down to a floor of 2 frames. Pure state
 * machine so host tests can drive it frame by frame. */
typedef struct { uint32_t held; unsigned frames; } MzRepeat;
static uint32_t mz_repeat_step(MzRepeat*r,uint32_t held,
                               unsigned delay,unsigned rate){
 uint32_t repeatable=held&MZ_ACT_REPEATABLE;
 uint32_t pressed=held&~r->held;
 if(repeatable&&(repeatable==(r->held&MZ_ACT_REPEATABLE))){
  r->frames++;
  if(delay<6)delay=6;
  if(rate<2)rate=2;
  if(r->frames>=delay){
   unsigned held_for=r->frames-delay;
   unsigned interval=rate;
   /* Accelerate: every ~0.5s held shaves one frame off the gap. */
   unsigned shave=held_for/30;
   interval=shave>=rate-2?2:rate-shave;
   if(held_for%interval==0)pressed|=repeatable;
  }
 }else r->frames=0;
 r->held=held;
 return pressed;
}
#endif
