/*
 * MaizoWii button remapping core (IN-08, GPL-2.0-or-later).
 *
 * Portable on purpose: the frontend (via include/input_remap.h), the
 * adapted-module HID shim (integrations/maizo_hid.inc, copied into each
 * module tree by tools/patch_upstreams.py / patch_yawm.py) and host
 * tests compile exactly this code. No Wii headers, no allocation.
 *
 * Model: a remap is a PERMUTATION of the 15 abstract frontend actions.
 * src[target] is the action the physical button must produce today
 * (before remapping) for the frontend/module to treat it as `target`.
 * Capture ("aperte o botao") swaps two sources, so no action is ever
 * lost or duplicated and CONFIRMAR/VOLTAR always exist somewhere.
 * HOME is pinned to itself: it is the recovery path out of any remap.
 *
 * Honest limits, declared in the UI via mz_remap_support_text():
 *  - the frontend respects the remap for every device, because it
 *    operates on the abstract action mask (Wiimote/Nunchuk/Classic/
 *    GameCube/USB HID/keyboard all feed the same mask). Two physical
 *    buttons that map to the same default action are indistinguishable
 *    here; analog directions are captured as their direction action.
 *  - adapted modules only see the remap through their USB HID shim
 *    (PAD bits, from the maizo-launch.txt record). Their native
 *    Wiimote/Classic/GameCube handling is NOT remapped.
 *  - Wii (USB Loader GX + the game) and GameCube (MaizoGameCube, which
 *    owns its controller.ini) and arbitrary homebrews do not read this
 *    remap at all. PAGE_UP/PAGE_DOWN have no PAD bit, so a target fed
 *    from them does nothing inside a module.
 */
#ifndef MAIZO_REMAP_H
#define MAIZO_REMAP_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* Action indices; bit (1u<<index) matches MZ_ACT_* in input_map.h
 * (input.c static-asserts the equivalence so they cannot drift). */
enum {
 MZ_RA_UP=0, MZ_RA_DOWN, MZ_RA_LEFT, MZ_RA_RIGHT, MZ_RA_ACCEPT,
 MZ_RA_BACK, MZ_RA_SEARCH, MZ_RA_DETAIL, MZ_RA_TAB_PREV, MZ_RA_TAB_NEXT,
 MZ_RA_SETTINGS, MZ_RA_REFRESH, MZ_RA_HOME, MZ_RA_PAGE_UP, MZ_RA_PAGE_DOWN,
 MZ_REMAP_ACTIONS
};
/* libogc PAD bits (same values as MZ_PAD_* in input_map.h). */
enum {
 MZ_REMAP_PAD_LEFT=0x0001, MZ_REMAP_PAD_RIGHT=0x0002,
 MZ_REMAP_PAD_DOWN=0x0004, MZ_REMAP_PAD_UP=0x0008,
 MZ_REMAP_PAD_Z=0x0010, MZ_REMAP_PAD_R=0x0020, MZ_REMAP_PAD_L=0x0040,
 MZ_REMAP_PAD_A=0x0100, MZ_REMAP_PAD_B=0x0200, MZ_REMAP_PAD_X=0x0400,
 MZ_REMAP_PAD_Y=0x0800, MZ_REMAP_PAD_START=0x1000
};
enum {
 MZ_REMAP_SCOPE_IDENTITY=0, MZ_REMAP_SCOPE_GLOBAL,
 MZ_REMAP_SCOPE_SYSTEM, MZ_REMAP_SCOPE_GAME
};
enum { MZ_REMAP_SUPPORT_NONE=0, MZ_REMAP_SUPPORT_HID_MODULE=1 };

typedef struct { uint8_t src[MZ_REMAP_ACTIONS]; } MzRemap;

static __attribute__((unused)) void mz_remap_identity(MzRemap*r){
 if(!r)return;
 for(int i=0;i<MZ_REMAP_ACTIONS;i++)r->src[i]=(uint8_t)i;
}
static __attribute__((unused)) int mz_remap_validate(const MzRemap*r){
 if(!r)return 0;
 unsigned seen=0;
 for(int i=0;i<MZ_REMAP_ACTIONS;i++){
  if(r->src[i]>=MZ_REMAP_ACTIONS)return 0;
  if(seen&(1u<<r->src[i]))return 0; /* duplicate source: two targets */
  seen|=1u<<r->src[i];
 }
 return r->src[MZ_RA_HOME]==MZ_RA_HOME;
}
static __attribute__((unused)) int mz_remap_is_identity(const MzRemap*r){
 if(!r)return 0;
 for(int i=0;i<MZ_REMAP_ACTIONS;i++)if(r->src[i]!=i)return 0;
 return 1;
}
/* Abstract action mask -> remapped mask. Invalid map = identity,
 * never a mask that locks the user out. */
static __attribute__((unused)) uint32_t mz_remap_apply(const MzRemap*r,uint32_t held){
 if(!mz_remap_validate(r))return held;
 uint32_t out=0;
 for(int t=0;t<MZ_REMAP_ACTIONS;t++)
  if(held&(1u<<r->src[t]))out|=1u<<t;
 return out;
}
static __attribute__((unused)) uint32_t mz_remap_pad_bit(int action){
 switch(action){
 case MZ_RA_UP:return MZ_REMAP_PAD_UP;
 case MZ_RA_DOWN:return MZ_REMAP_PAD_DOWN;
 case MZ_RA_LEFT:return MZ_REMAP_PAD_LEFT;
 case MZ_RA_RIGHT:return MZ_REMAP_PAD_RIGHT;
 case MZ_RA_ACCEPT:return MZ_REMAP_PAD_A;
 case MZ_RA_BACK:return MZ_REMAP_PAD_B;
 case MZ_RA_SEARCH:return MZ_REMAP_PAD_X;
 case MZ_RA_DETAIL:return MZ_REMAP_PAD_Y;
 case MZ_RA_TAB_PREV:return MZ_REMAP_PAD_L;
 case MZ_RA_TAB_NEXT:return MZ_REMAP_PAD_R;
 case MZ_RA_SETTINGS:return MZ_REMAP_PAD_START;
 case MZ_RA_REFRESH:return MZ_REMAP_PAD_Z;
 default:return 0; /* HOME/PAGE_*: no PAD bit inside a module */
 }
}
/* PAD mask (USB HID inside an adapted module) -> remapped PAD mask.
 * Bits outside the known PAD set pass through untouched. */
static __attribute__((unused)) uint32_t mz_remap_apply_pad(const MzRemap*r,uint32_t pad){
 if(!mz_remap_validate(r)||mz_remap_is_identity(r))return pad;
 uint32_t known=0,out=pad;
 for(int a=0;a<MZ_REMAP_ACTIONS;a++)known|=mz_remap_pad_bit(a);
 out&=~known;
 for(int t=0;t<MZ_REMAP_ACTIONS;t++){
  uint32_t src_bit=mz_remap_pad_bit(r->src[t]);
  uint32_t dst_bit=mz_remap_pad_bit(t);
  if(src_bit&&dst_bit&&(pad&src_bit))out|=dst_bit;
 }
 return out;
}
/* Capture assignment: `target` now comes from the button that today
 * produces `captured`; the action that used that button takes over
 * target's old source (swap). HOME can be neither side. */
static __attribute__((unused)) int mz_remap_assign_capture(MzRemap*r,int target,int captured){
 if(!mz_remap_validate(r))return 0;
 if(target<0||target>=MZ_REMAP_ACTIONS)return 0;
 if(captured<0||captured>=MZ_REMAP_ACTIONS)return 0;
 if(target==MZ_RA_HOME||captured==MZ_RA_HOME)return 0;
 if(r->src[target]==captured)return 1;
 for(int i=0;i<MZ_REMAP_ACTIONS;i++)
  if(r->src[i]==captured){r->src[i]=r->src[target];break;}
 r->src[target]=(uint8_t)captured;
 return mz_remap_validate(r);
}
/* "0,1,2,...,14" -- settings.ini / game profile / launch record. */
static __attribute__((unused)) int mz_remap_serialize(const MzRemap*r,char*buf,size_t cap){
 if(!mz_remap_validate(r)||!buf||cap<32)return 0;
 size_t used=0;
 for(int i=0;i<MZ_REMAP_ACTIONS;i++){
  int n=snprintf(buf+used,cap-used,"%s%u",i?",":"",r->src[i]);
  if(n<0||(size_t)n>=cap-used)return 0;
  used+=(size_t)n;
 }
 return (int)used;
}
/* Strict parse: exactly 15 comma-separated indices forming a valid
 * permutation with HOME pinned. On failure *out is left untouched,
 * so a corrupt settings line falls back to the previous/default map
 * instead of a half-applied one. Trailing CR/LF/space is tolerated
 * (INI lines); any other trailing junk is rejected. */
static __attribute__((unused)) int mz_remap_parse(const char*text,MzRemap*out){
 if(!text||!out)return 0;
 MzRemap tmp;const char*p=text;
 for(int i=0;i<MZ_REMAP_ACTIONS;i++){
  if(*p<'0'||*p>'9')return 0;
  unsigned v=0;int digits=0;
  while(*p>='0'&&*p<='9'){v=v*10u+(unsigned)(*p-'0');p++;digits++;}
  if(digits>2||v>=MZ_REMAP_ACTIONS)return 0;
  tmp.src[i]=(uint8_t)v;
  if(i<MZ_REMAP_ACTIONS-1){if(*p!=',')return 0;p++;}
 }
 while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;
 if(*p)return 0;
 if(!mz_remap_validate(&tmp))return 0;
 *out=tmp;return 1;
}
/* Effective layer: per-game > per-system > global > identity. */
static __attribute__((unused)) void mz_remap_resolve(const MzRemap*global,const MzRemap*system,
                             int has_system,const MzRemap*game,
                             int has_game,MzRemap*out,int*scope){
 mz_remap_identity(out);
 if(scope)*scope=MZ_REMAP_SCOPE_IDENTITY;
 if(global&&mz_remap_validate(global)&&!mz_remap_is_identity(global)){
  *out=*global;if(scope)*scope=MZ_REMAP_SCOPE_GLOBAL;
 }
 if(has_system&&system&&mz_remap_validate(system)){
  *out=*system;if(scope)*scope=MZ_REMAP_SCOPE_SYSTEM;
 }
 if(has_game&&game&&mz_remap_validate(game)){
  *out=*game;if(scope)*scope=MZ_REMAP_SCOPE_GAME;
 }
}
static __attribute__((unused)) const char*mz_remap_action_label(int action){
 static const char*labels[MZ_REMAP_ACTIONS]={
  "CIMA","BAIXO","ESQUERDA","DIREITA","CONFIRMAR","VOLTAR","BUSCAR",
  "DETALHES","SISTEMA ANTERIOR","PROXIMO SISTEMA","OPCOES","ACAO/FAVORITO",
  "HOME (FIXO)","PAGINA ACIMA","PAGINA ABAIXO"
 };
 if(action<0||action>=MZ_REMAP_ACTIONS)return "?";
 return labels[action];
}
/* System indices follow the frontend System enum:
 * 0 Wii, 1 GC, 2 PS1, 3 SNES, 4 NES, 5 GBA, 6 GB, 7 Media, 8 HB. */
static __attribute__((unused)) int mz_remap_support_level(int system){
 if(system>=2&&system<=7)return MZ_REMAP_SUPPORT_HID_MODULE;
 return MZ_REMAP_SUPPORT_NONE;
}
static __attribute__((unused)) const char*mz_remap_support_text(int system){
 switch(system){
 case 0:return "MODULO NAO RESPEITA: USB LOADER GX E O JOGO WII IGNORAM; SO O FRONTEND USA";
 case 1:return "MODULO NAO RESPEITA: MAIZOGAMECUBE USA O CONTROLLER.INI DELE; SO O FRONTEND USA";
 case 8:return "MODULO NAO RESPEITA: HOMEBREW QUALQUER IGNORA; SO O FRONTEND USA";
 default:return "MODULO RESPEITA SO HID USB ADAPTADO; WIIMOTE/CLASSIC/GC DO MODULO NAO";
 }
}

/* "Aperte o botao" capture state machine, driven once per frame with
 * the RAW (pre-remap) held/pressed masks. Waits for everything to be
 * released first, so the button that opened capture is never captured
 * by accident. Returns: >=0 captured action, -1 waiting, -2 cancelled
 * (HOME or timeout), -3 ambiguous multi-button press (retry). */
typedef struct { int target,phase; unsigned frames; } MzRemapCapture;
static __attribute__((unused)) void mz_remap_capture_begin(MzRemapCapture*c,int target){
 if(!c)return;
 c->target=target;c->phase=0;c->frames=0;
}
static __attribute__((unused)) int mz_remap_capture_step(MzRemapCapture*c,uint32_t raw_held,
                                 uint32_t raw_pressed,unsigned timeout){
 if(!c||c->target<0||c->target>=MZ_REMAP_ACTIONS)return -2;
 if(timeout&&++c->frames>timeout)return -2;
 if(raw_pressed&(1u<<MZ_RA_HOME))return -2;
 if(c->phase==0){ /* wait release */
  if(raw_held==0)c->phase=1;
  return -1;
 }
 if(!raw_pressed)return -1;
 unsigned bits=0;int action=-1;
 for(int i=0;i<MZ_REMAP_ACTIONS;i++)
  if(raw_pressed&(1u<<i)){bits++;action=i;}
 if(bits!=1){c->phase=0;return -3;}
 return action;
}
#endif
