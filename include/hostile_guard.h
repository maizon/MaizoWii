#ifndef MAIZO_HOSTILE_GUARD_H
#define MAIZO_HOSTILE_GUARD_H
#include <stddef.h>
#include <stdint.h>
/* ES-07: hostile/corrupt library files must never crash indexing or
 * launching. Bounded, allocation-light probing: at most a 64 KiB
 * header (plus a bounded ZIP central directory / CUE / meta read) is
 * ever read, declared sizes are checked against the real file size
 * with 64-bit arithmetic, and every failure is a per-item error the
 * scan records and moves past. `blocking` marks errors that must
 * also stop a launch (empty disc, bad disc magic, ZIP bomb, broken
 * CUE, invalid DOL); a giant meta.xml or a bad cover never blocks
 * the game itself. Host-testable, no gccore. GPL-2.0-or-later. */
enum {
 MZ_HOSTILE_UNKNOWN=0, MZ_HOSTILE_WII_ISO, MZ_HOSTILE_WBFS,
 MZ_HOSTILE_GC_ISO, MZ_HOSTILE_CISO, MZ_HOSTILE_PS1_DISC,
 MZ_HOSTILE_ZIP, MZ_HOSTILE_META_XML, MZ_HOSTILE_COVER_GXT,
 MZ_HOSTILE_COVER_PNG, MZ_HOSTILE_CUE, MZ_HOSTILE_DOL, MZ_HOSTILE_ROM,
 /* PS-03 appended: PBP (PSP EBOOT container, WiiSX rearmed only)
  * and IMG (raw sector image, both PS1 cores). */
 MZ_HOSTILE_PS1_PBP, MZ_HOSTILE_PS1_IMG
};
enum {
 MZ_HOSTILE_OK=0, MZ_HOSTILE_EMPTY, MZ_HOSTILE_TOO_SMALL,
 MZ_HOSTILE_TOO_LARGE, MZ_HOSTILE_BAD_MAGIC, MZ_HOSTILE_TRUNCATED,
 MZ_HOSTILE_ZIP_BOMB, MZ_HOSTILE_ZIP_ENTRIES, MZ_HOSTILE_BAD_HEADER,
 MZ_HOSTILE_BAD_TRACK, MZ_HOSTILE_UNREADABLE
};
typedef struct {
 int kind,error,blocking;
 unsigned long long file_size,declared_size;
 unsigned entries;
 char message[96];
} MzHostileReport;
typedef struct {
 int total,ok,bad,blocking;
 int by_error[MZ_HOSTILE_UNREADABLE+1];
} MzHostileSummary;

/* system_hint mirrors app.h System (-1 = unknown). */
int mz_hostile_kind_for_path(const char *path,int system_hint);
const char *mz_hostile_error_text(int error);
/* data/len = bounded header bytes actually read; file_size = real
 * size from stat (may be far larger than len for discs). */
int mz_hostile_probe_mem(int kind,const unsigned char *data,size_t len,
                         unsigned long long file_size,MzHostileReport *out);
int mz_hostile_probe_file(const char *path,int system_hint,
                          MzHostileReport *out);
/* Scan a list, recording per-item errors; never stops at the first
 * bad file. Returns the number of bad items. */
int mz_hostile_scan_paths(const char *const *paths,int count,
                          int system_hint,MzHostileSummary *summary);

/* DOL validation shared by launch.c and tools/module_budget.py's
 * contract: big-endian header parsed byte-wise (host-safe), section
 * file ranges checked against the real file size, load ranges
 * checked against MEM1/MEM2 with wrap-safe arithmetic, entry must
 * land inside a text section. */
typedef struct {
 uint32_t entry;
 int sections,range_count;
 unsigned long long text_bytes,data_bytes,bss_bytes;
 unsigned long long mem1_bytes,mem2_bytes,file_bytes;
 uint32_t ranges[19][2]; /* load addr,size per section + bss */
} MzDolInfo;
int mz_dol_parse(const unsigned char *data,size_t len,
                 unsigned long long file_size,
                 MzDolInfo *info,MzHostileReport *report);
int mz_dol_check_reserved(const MzDolInfo *info,uint32_t base,uint32_t size);
#endif
