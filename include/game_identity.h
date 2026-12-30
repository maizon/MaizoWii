#ifndef MAIZO_GAME_IDENTITY_H
#define MAIZO_GAME_IDENTITY_H
#include <stddef.h>
/* Read-only native ROM/media header probing. Systems match include/app.h.
 * Returns 1 only when a known header validates. Never invent a disc ID.
 * GBA product code isn't a Libretro title index: it is diagnostic metadata. */
int maizo_game_probe_identity(const char *path,int system,
                             char *product,size_t product_cap,
                             char *internal,size_t internal_cap);
/* MZ_CART_* flags (detail_notes.h) from the GB/GBA ROM header:
 * SGB (0x146==0x03), GBC (0x143 CGB flag), GBA RTC family by game
 * code (0xAC). 0 for other systems or an unreadable header. */
unsigned maizo_cart_flags(const char *path,int system);
/* GBA RTC families the VBA GX core enables by game code:
 * Pokemon mainline (AXV/AXP/BPE/BPR/BPG), Boktai (U*),
 * WarioWare Twisted (R*), Drill Dozer (V*). CRC/profile
 * overrides inside the core can still differ. */
int mz_gba_rtc_known(const char *game_code4);
#endif
