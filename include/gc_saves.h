#ifndef MAIZO_GC_SAVES_H
#define MAIZO_GC_SAVES_H
#include <stddef.h>
/* GC-05: manageable GameCube emulated memory-card saves.
 *
 * Where the engine puts them (MaizoGameCube/Nintendont loader
 * main.c + kernel GCNCard.c): <device>:/saves/<name>.raw with
 * name = <GAMEID4> per game, or ninmem / ninmemj (JP/KR) in multi
 * mode; slot B appends _B (per-game) or b (multi). Card images are
 * MEM_CARD_SIZE(x)=1<<(x+19) bytes for x=0..5 (512 KiB..16 MiB,
 * 59..2043 blocks; default x=2, 2 MiB, 251 blocks) with a
 * big-endian card_header whose size field (Mbits, offset 0x22) and
 * header checksum (0x1FC/0x1FE, MemCard.c doChecksum) can be
 * verified before anything is backed up or restored.
 *
 * Safety contract: backup/restore never modify the live card in
 * place. Backup copies to <backup_dir>/<name>.<seq>.bak via a temp
 * file, verifies SHA-256 of the copy against the source, and only
 * then appends a manifest line. Restore verifies the backup's
 * header and (when given) expected hash BEFORE touching the live
 * card, keeps a .pre-restore safety copy of the current card, then
 * swaps via temp+rename and re-verifies the hash. A corrupt or
 * truncated image is refused, never blessed. Nothing is deleted.
 * Host-testable with plain paths; the frontend supplies device
 * paths. GPL-2.0-or-later. */
enum { MZ_GC_SAVE_PER_GAME=1, MZ_GC_SAVE_MULTI=2 };
enum {
 MZ_GC_CARD_OK=0, MZ_GC_CARD_BAD_SIZE, MZ_GC_CARD_TRUNCATED,
 MZ_GC_CARD_SIZE_MISMATCH, MZ_GC_CARD_BAD_CHECKSUM,
 MZ_GC_CARD_BAD_ENCODING
};
typedef struct {
 int kind;          /* MZ_GC_SAVE_* */
 int slot;          /* 0=A, 1=B */
 int japan;         /* multi JP/KR card */
 char game_id[5];   /* per-game ID4, else empty */
} MzGcSaveInfo;
typedef struct {
 int error;                 /* MZ_GC_CARD_* */
 unsigned size_mbit,encoding,blocks;
} MzGcCardReport;
/* Classify a bare filename (no directories/traversal). */
int mz_gc_save_classify(const char *filename,MzGcSaveInfo *info);
/* Expected slot-A filename for a game ID6 (multi honours JP/KR). */
int mz_gc_save_name(const char *id6,int multi,char *out,size_t cap);
int mz_gc_card_size_ok(unsigned long long size);
unsigned mz_gc_card_blocks(unsigned long long size);
/* Validate header bytes (first 0x200) against the real file size. */
int mz_gc_card_validate(const unsigned char *header,size_t header_len,
                        unsigned long long file_size,
                        MzGcCardReport *report);
int mz_gc_file_sha256(const char *path,char hash_out[65],
                      unsigned long long *size_out);
/* Backup file name inside the backup dir: <name>.<seq>.bak, seq>=1. */
int mz_gc_backup_name(const char *save_name,unsigned seq,
                      char *out,size_t cap);
/* Manifest line: name<TAB>seq<TAB>size<TAB>sha256hex */
int mz_gc_manifest_format(const char *name,unsigned seq,
                          unsigned long long size,const char *hash,
                          char *out,size_t cap);
int mz_gc_manifest_parse(const char *line,char *name,size_t name_cap,
                         unsigned *seq,unsigned long long *size,
                         char hash_out[65]);
/* Copy src card to backup_dir (must exist) as seq backup, verify
 * hash, append manifest.tsv. Refuses invalid cards. */
int mz_gc_save_backup(const char *src,const char *backup_dir,
                      unsigned seq,char *dst_out,size_t dst_cap,
                      char hash_out[65],
                      unsigned long long *size_out);
/* Restore backup over dst. expected_hash may be NULL. Keeps the
 * previous dst as <dst>.pre-restore (path in safety_out). */
int mz_gc_save_restore(const char *backup,const char *dst,
                       const char *expected_hash,
                       char *safety_out,size_t safety_cap);
#endif
