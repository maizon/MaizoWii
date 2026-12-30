#ifndef MAIZO_WII_GAME_OPTIONS_H
#define MAIZO_WII_GAME_OPTIONS_H
#include <stddef.h>
/* WI-04: per-game Wii options the USB Loader GX actually consumes.
 *
 * The loader's argv parser (vendor/usbloader_gx/source/
 * StartUpProcess.cpp ParseArguments) accepts ONLY the game ID,
 * -ios=, -bootios=, -usbport= and -sdmode=. Video mode, language,
 * ocarina/cheats, return-to, aspect ratio and deflicker are NOT argv
 * options: they live in GXGameSettings.cfg beside the loader
 * (settings/CGameSettings.cpp), one "game:<ID6> = key:value; ..."
 * line per game, loaded before quick-boot. Exposing them in the
 * frontend is only honest if the frontend merges them into that
 * file, preserving every other game and every field it does not own.
 *
 * Loader semantics mirrored here (SettingsEnums.h / CGameSettings):
 *  - INHERIT = -1 for video/language/ocarina/aspect/deflicker.
 *  - returnTo is ON/OFF with default ON; it has NO inherit value,
 *    so a masked return_to must be 0 or 1, never -1.
 *  - Duplicate game lines: AddGame replaces, so the LAST line wins;
 *    the merge updates the last occurrence and preserves the rest.
 *  - ValidVersion: a file without a "# USB Loader GX R<rev>" line
 *    with rev >= 1031 is ignored wholesale by the loader. Creating
 *    a file therefore writes the header; an existing file without a
 *    valid version is REFUSED (MZ_GX_NO_VERSION) instead of silently
 *    activating entries the loader was ignoring.
 * Ranges: video 0..7 (VIDEO_MODE_*), language 0..10, ocarina 0..1,
 * return_to 0..1, aspectratio 0..2, deflicker 0..5.
 * Host-testable, no gccore. GPL-2.0-or-later. */
enum {
 MZ_WII_OPT_VIDEO=1u<<0, MZ_WII_OPT_LANGUAGE=1u<<1,
 MZ_WII_OPT_OCARINA=1u<<2, MZ_WII_OPT_RETURN=1u<<3,
 MZ_WII_OPT_ASPECT=1u<<4, MZ_WII_OPT_DEFLICKER=1u<<5,
 MZ_WII_OPT_ALL=0x3fu
};
enum {
 MZ_GX_OK=0, MZ_GX_BAD_ID, MZ_GX_BAD_OPTS, MZ_GX_NO_VERSION,
 MZ_GX_NO_SPACE, MZ_GX_BAD_INPUT
};
typedef struct {
 int video,language,ocarina,return_to,aspect,deflicker; /* -1=inherit */
} MzWiiOpts;
/* 1 when every masked field is inside the loader's enum range. */
int mz_wii_opts_validate(const MzWiiOpts *opts,unsigned mask);
/* Merge masked fields for id6 into GXGameSettings.cfg text.
 * in may be empty (new file: valid header is written). mask==0 is a
 * byte-identical no-op. On any error nothing is written to out.
 * Returns MZ_GX_*; *out_len receives the result length on MZ_GX_OK. */
int mz_gx_game_settings_merge(const char *in,size_t in_len,
                              const char *id6,const MzWiiOpts *opts,
                              unsigned mask,char *out,size_t cap,
                              size_t *out_len);
/* Frontend config encoding: enc[i]=0 means inherit, else value+1.
 * Order: video, language, ocarina, return_to, aspect, deflicker.
 * Unmasked fields encode as inherit. */
void mz_wii_opts_encode(const MzWiiOpts *opts,unsigned mask,
                        unsigned enc[6]);
void mz_wii_opts_decode(const unsigned enc[6],unsigned mask,
                        MzWiiOpts *opts);
/* Fields that must reach the loader at launch: explicitly set in the
 * per-game profile (profile_mask) or carrying a non-inherit value
 * (global default). Everything else leaves the loader's own
 * per-game settings untouched. */
unsigned mz_wii_opts_effective_mask(const unsigned enc[6],
                                    unsigned profile_mask);
#endif
