#ifndef MAIZO_SHA256_H
#define MAIZO_SHA256_H
#include <stddef.h>
#include <stdint.h>
/* SHA-256 (FIPS 180-4), self-contained so the update verifier does not
 * depend on a TLS library being linked into every context. Host- and
 * Wii-safe: no allocation, no I/O. GPL-2.0-or-later. */
typedef struct {
 uint32_t state[8];
 uint64_t bits;
 unsigned char block[64];
 size_t used;
} MaizoSha256;
void maizo_sha256_init(MaizoSha256 *ctx);
void maizo_sha256_update(MaizoSha256 *ctx,const void *data,size_t len);
void maizo_sha256_final(MaizoSha256 *ctx,unsigned char out[32]);
int maizo_sha256_hex(const void *data,size_t len,char out[65]);
#endif
