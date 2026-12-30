#ifndef MAIZO_UPDATE_CORE_H
#define MAIZO_UPDATE_CORE_H
#include <stddef.h>
/* RD-11/HB-05: safe self/homebrew update core.
 *
 * Trust model, stated plainly: SEM ASSINATURA (no signature scheme
 * exists yet). A manifest is a small key=value document fetched over
 * verified HTTPS from an allowlisted host (download_guard policy);
 * it pins the payload by exact size + SHA-256. That detects a
 * corrupted/truncated/mismatched download and a provider serving
 * something other than what the manifest describes. It does NOT prove
 * authorship beyond the HTTPS origin of the manifest itself, and this
 * code never claims otherwise: a manifest field named "signature" is
 * rejected as unknown instead of being silently trusted.
 *
 * This core never touches the network and never executes what it
 * installs. The caller downloads (through the RD-10 guard) to a staged
 * file beside the target; apply() re-verifies size+hash, keeps the
 * previous file as <target>.maizo-bak, and swaps by rename on the same
 * volume. rollback() swaps the backup back and preserves the displaced
 * file as <target>.maizo-failed. Host-testable with plain files.
 *
 * Manifest (all fields required, no duplicates, no unknown keys):
 *   maizo-update=1
 *   target=maizowii            (slug: [a-z0-9][a-z0-9_-]{0,47})
 *   channel=stable|test
 *   version=1.2.0
 *   url=https://github.com/.../boot.dol
 *   size=1234567               (1024 .. 64 MiB)
 *   sha256=<64 lowercase/uppercase hex>
 * GPL-2.0-or-later. */
#define MAIZO_UPDATE_MAX_MANIFEST 8192
#define MAIZO_UPDATE_MIN_SIZE 1024u
enum { MAIZO_CHANNEL_STABLE=0, MAIZO_CHANNEL_TEST=1 };
enum { MAIZO_UPDATE_REJECT=0, MAIZO_UPDATE_UP_TO_DATE=1,
       MAIZO_UPDATE_AVAILABLE=2 };
typedef struct {
 char target[48];
 char version[24];
 unsigned ver[3];
 int channel;
 char url[1025];
 unsigned long long size;
 char sha256[65];
} MaizoUpdateManifest;
int maizo_update_parse_manifest(const char *text,size_t len,
                                MaizoUpdateManifest *out,
                                char *error,size_t error_cap);
int maizo_update_parse_version(const char *text,unsigned ver[3]);
int maizo_update_version_cmp(const unsigned a[3],const unsigned b[3]);
/* Channel rule: a stable user is never offered a test build; a test
 * user may take stable or test. Downgrades are rejected here --
 * going back is rollback()'s job, with the on-disk backup. */
int maizo_update_decide(const MaizoUpdateManifest *manifest,
                        const char *current_version,int user_channel);
int maizo_update_verify_bytes(const MaizoUpdateManifest *manifest,
                              const void *data,size_t len);
int maizo_update_verify_file(const MaizoUpdateManifest *manifest,
                             const char *path,
                             char *error,size_t error_cap);
int maizo_update_backup_path(const char *target,char *out,size_t cap);
/* staged must sit in the same directory as target (same-volume rename)
 * and target must be a .dol. On any failure the target is untouched. */
int maizo_update_apply(const MaizoUpdateManifest *manifest,
                       const char *staged,const char *target,
                       char *error,size_t error_cap);
int maizo_update_rollback(const char *target,char *error,size_t error_cap);
#endif
