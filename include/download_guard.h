#ifndef MAIZO_DOWNLOAD_GUARD_H
#define MAIZO_DOWNLOAD_GUARD_H
#include <stddef.h>
/* RD-10: download limits enforced BEFORE anything is written to disk.
 * A public provider can change and start returning HTML, a redirect to
 * somewhere else, or a gigantic body; every layer below rejects that
 * without touching the destination file.
 *
 * Policy = exact host allowlist + byte cap + redirect cap. URLs must be
 * HTTPS (the one legacy GameTDB HTTP cover mode stays in
 * cover_transport.c, opt-in and cover-only; it is NOT accepted here).
 * No userinfo, no non-443 port, no fragment, no backslash/control/
 * space, no ".." path segment (raw or %2e-encoded), no trailing-dot
 * host. Redirects must stay HTTPS on an allowlisted host.
 * Host-testable, no I/O, no allocation. GPL-2.0-or-later. */
typedef struct {
 const char *const *hosts;
 unsigned host_count;
 size_t max_bytes;
 unsigned max_redirects;
} MaizoDlPolicy;
/* Covers: GameTDB + Libretro thumbnails + its GitHub raw mirror, 3 MiB. */
const MaizoDlPolicy *maizo_dl_cover_policy(void);
/* Updates: GitHub release hosts only, 64 MiB (a boot.dol is far below
 * this; the cap exists so a broken/hostile response cannot fill FAT). */
const MaizoDlPolicy *maizo_dl_update_policy(void);
int maizo_dl_url_ok(const char *url,const MaizoDlPolicy *policy);
/* hop is 1-based: the first redirect followed is hop 1. */
int maizo_dl_redirect_ok(const char *from,const char *to,unsigned hop,
                         const MaizoDlPolicy *policy);
/* Streaming byte budget for a write callback. Once exceeded the
 * failure is sticky: further feeds keep returning 0. */
typedef struct { size_t limit,total; int failed; } MaizoDlBudget;
void maizo_dl_budget_init(MaizoDlBudget *budget,size_t limit);
int maizo_dl_budget_feed(MaizoDlBudget *budget,size_t chunk);
/* Content-Length precheck: -1 (unknown) passes because the streaming
 * budget still enforces the cap; 0 and anything over the cap fail. */
int maizo_dl_content_length_ok(long long length,size_t limit);
/* Structural PNG validation: signature, IHDR first with valid CRC,
 * 1..2048 per side, <= 1M pixels (same caps as the cover decoder),
 * legal depth/color, bounded chunk walk, IDAT present, IEND last with
 * no trailing bytes. Rejects HTML error pages and truncated bodies. */
int maizo_dl_png_ok(const unsigned char *data,size_t len,
                    unsigned *width,unsigned *height);
#endif
