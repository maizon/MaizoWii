#ifndef MAIZO_DETAIL_NOTES_H
#define MAIZO_DETAIL_NOTES_H
#include <stddef.h>
/* Honest per-system declarations for the game detail screen
 * (WI-04/GC-05/PS-03/SN-03/GBA-04/GB-04): what the frontend really
 * controls, what only the core/menu controls, and what is not
 * supported at all. Pure text builder, host-testable.
 * system mirrors include/app.h System. GPL-2.0-or-later. */
enum {
 MZ_CART_SGB=1u<<0,    /* GB header 0x146 == 0x03 */
 MZ_CART_GBC=1u<<1,    /* GB header 0x143 CGB flag */
 MZ_CART_GBA_RTC=1u<<2 /* GBA game code in a known RTC family */
};
typedef struct {
 int system;
 const char *path;
 const char *id;       /* ID6 when known */
 unsigned cart_flags;  /* MZ_CART_* from the ROM header at scan */
 int ps1_engine;       /* 0=WiiSXRX, 1=WiiSX 4.2.2 */
 int gc_multi;         /* GC memory-card multi mode */
} MzDetailCtx;
/* 1 + one declaration line in out, or 0 when there is nothing
 * honest to declare (media/homebrew keep their own lines). */
int mz_detail_note(const MzDetailCtx *ctx,char *out,size_t cap);
#endif
