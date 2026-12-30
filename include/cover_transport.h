#ifndef MAIZO_COVER_TRANSPORT_H
#define MAIZO_COVER_TRANSPORT_H
#include <stddef.h>
/* Modes: 0 auto HTTPS with image-only compatibility on cert error;
 * 1 HTTPS verified only; 2 USB Loader GX HTTP images, HTTPS for Libretro. */
int maizo_cover_gametdb_http(const char *secure,char *out,size_t cap);
int maizo_cover_allow_legacy_retry(unsigned mode,int curl_error,const char *url);
/* RD-05: HTTP legado so com opt-in explicito (mode 2), rotulado na
 * tela e no resultado, nunca no AUTO (0) nem no HTTPS (1) -- nem
 * depois de erro de certificado. Modo invalido cai para AUTO. */
int mz_cover_transport_allows_http(unsigned mode,const char *secure_url);
const char *mz_cover_transport_label(unsigned mode);
void mz_cover_result_text(int downloaded,int legacy_downloads,int failed,
                          char *out,size_t cap);
#endif
