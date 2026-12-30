#ifndef MAIZO_SAFE_PARSE_H
#define MAIZO_SAFE_PARSE_H
#include <stddef.h>
/* ES-14: bounded, allocation-free parsers for the file formats Maizo
 * reads from removable media (homebrew meta.xml, PS1 CUE sheets,
 * settings/profile key=value). Every parser takes (text,len), never
 * reads past len, never writes past the caller's buffers, and treats
 * malformed input as "reject/skip", never as a crash. Fuzzed in
 * tools/test_frenteC_update_download_fuzz.py. GPL-2.0-or-later. */

/* Homebrew Channel meta.xml identity fields. <coder> is accepted as
 * the author (that is the tag HBC actually uses). Basic entities are
 * decoded; a field containing raw markup, control bytes or an unknown
 * entity is dropped, not half-copied. Returns 1 when a name was found. */
typedef struct {
 char name[112],author[64],version[48],short_description[160];
} MaizoMeta;
int maizo_parse_meta_xml(const char *text,size_t len,MaizoMeta *out);

/* One CUE track filename: relative, no drive/absolute prefix, no ".."
 * component, no control bytes. Subdirectories beside the cue are OK. */
int maizo_cue_track_name_ok(const char *name);
/* Collect FILE track names (backslash normalized to '/'). Returns the
 * count, or -1 when the sheet is invalid (no FILE, bad name,
 * unterminated quote, more tracks than cap/64). */
int maizo_parse_cue_tracks(const char *text,size_t len,
                           char names[][128],int cap);

/* settings.ini / game-profile key=value iterator. Strict unsigned
 * values: no sign, no trailing junk, no overflow; malformed lines are
 * skipped and counted in it->errors instead of being half-parsed.
 * Blank lines and '#' comments are ignored without counting as errors. */
typedef struct {
 const char *p,*end;
 unsigned errors;
} MaizoKvIter;
void maizo_kv_init(MaizoKvIter *it,const char *text,size_t len);
int maizo_kv_next(MaizoKvIter *it,char *key,size_t key_cap,unsigned *value);
#endif
