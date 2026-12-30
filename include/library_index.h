#ifndef MAIZO_LIBRARY_INDEX_H
#define MAIZO_LIBRARY_INDEX_H
#include <stddef.h>
/* Frente B core: CP-07 incremental indexing, CP-09 duplicates,
 * CP-15 orphan cover-cache cleanup.
 *
 * Pure host-testable logic (no gccore, no FAT): library.c/covers.c
 * own the device I/O and call into here for every decision, so the
 * rules below are exactly what tools/test_frenteB_*.py executes.
 *
 * Duplicate rule (CP-09, documented for the UI): two entries are the
 * same game when they share system AND (a verified 6-char disc ID,
 * or -- with no ID -- the accent/punctuation-folded title). Region
 * IDs differ (RMCE01 != RMCP01), so regional variants are never
 * grouped. Duplicates are only MARKED (dup_of -> primary index);
 * nothing is hidden or deleted, favourites/profiles keep pointing
 * at the copy the user picked. Primary copy = largest file, then
 * USB over SD, then first seen. */
#define MZ_INDEX_SYSTEMS 9 /* matches System count in app.h */

typedef struct {
 int system;
 char path[512], name[112], id[8], product_code[16], region[12];
 char description[96], lookup_title[112];
 char publisher[48], genre[32]; /* CP-10, appended: old lines parse */
 unsigned players;
 unsigned short year;
 unsigned size_kb;
 long long file_size, mtime;
 int hostile_error; /* ES-07 blocking error, persisted with index */
 unsigned cart_flags; /* MZ_CART_* (detail_notes.h), appended G */
} MzIndexEntry;

/* Fresh = safe to reuse the cached entry without re-probing the
 * file. Unknown mtime/size (0) is never fresh: FAT quirks must not
 * resurrect a replaced file as if nothing changed. */
int mz_index_fresh(long long old_size, long long old_mtime,
                   long long size, long long mtime);
/* Honest progress: -1 when the total is unknown (indeterminate),
 * else a clamped 0..100 percentage. Never invent a percentage. */
int mz_progress_percent(int done, int total);
/* FNV-1a over the serialized payload; a truncated/corrupt index
 * fails the checksum and the caller falls back to a full scan. */
unsigned mz_index_checksum(const char *data, size_t len);
unsigned mz_index_checksum_update(unsigned sum, const char *data, size_t len);
/* One escaped TSV line per entry (tab/newline/backslash escaped).
 * Returns bytes written (excluding NUL) or -1 when it does not fit.
 * Parse returns 1 only for a complete, in-range line. */
int mz_index_format_line(const MzIndexEntry *e, char *out, size_t cap);
int mz_index_parse_line(const char *line, MzIndexEntry *e);

void mz_dup_key(int system, const char *id, const char *name,
                char *out, size_t cap);
typedef struct {
 int system;
 const char *id, *name, *path;
 unsigned size_kb;
} MzDupRef;
/* Fills dup_of[i] = primary index or -1; returns duplicate count. */
int mz_dup_mark(const MzDupRef *refs, int n, int *dup_of);

enum { MZ_CACHE_KEEP = 0, MZ_CACHE_ORPHAN = 1, MZ_CACHE_PART = 2 };
/* CP-15 classification of one file inside maizo/covers[/<system>].
 * Only Maizo's own cache files are candidates: an unreferenced
 * .gxt (orphan) or an abandoned .part download. Platform icons and
 * every other extension (user files) are always kept. Referenced
 * stems compare case-insensitively (FAT). */
int mz_cache_classify(const char *filename,
                      const char *const *referenced, int nref);
#endif
