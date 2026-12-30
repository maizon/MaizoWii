/* RD-04/RD-12: CA bundle trust + network privacy/offline policy.
 * Portable core (no libogc): host-tested in
 * tools/test_frenteH_rede_privacidade_crash.py.
 *
 * RD-04: the embedded Mozilla bundle is pinned below (date, cert
 * count, SHA-256 of data/cacert.pem). Updating it is reproducible:
 * replace data/cacert.pem with the official curl.se bundle, run
 * `python3 tools/ca_bundle.py --pin data/cacert.pem` and paste the
 * printed constants here; the frente H test fails while file and pin
 * disagree. A user-supplied maizo/cacert.pem is only trusted after
 * mz_ca_pem_validate + mz_ca_user_trusted pass; anything else is
 * ignored and downloads keep using the embedded bundle (an invalid
 * PEM must never break downloads, and never silently replace trust).
 */
#ifndef MAIZO_NET_TRUST_H
#define MAIZO_NET_TRUST_H
#include <stddef.h>

#define MZ_CA_MAX_BYTES (1024u*1024u)
/* A bundle replacing the embedded Mozilla roots must look like one:
 * a single (possibly hostile) root is structurally valid PEM but is
 * not trusted as a bundle replacement. */
#define MZ_CA_MIN_CERTS_TRUST 50u
/* Mozilla bundles age: warn once the pinned data is ~18 months old. */
#define MZ_CA_STALE_DAYS 548L

/* Pin of data/cacert.pem (tools/ca_bundle.py --pin regenerates). */
#define MZ_CA_EMBEDDED_DATE "2024-09-24"
#define MZ_CA_EMBEDDED_DAYS 19990L
#define MZ_CA_EMBEDDED_CERTS 151
#define MZ_CA_EMBEDDED_SHA256 "189d3cf6d103185fba06d76c1af915263c6d42225481a1759e853b33ac857540"

enum {
 MZ_CA_OK=0, MZ_CA_EMPTY, MZ_CA_TOO_BIG, MZ_CA_NO_CERT,
 MZ_CA_TRUNCATED, MZ_CA_BAD_BASE64, MZ_CA_BAD_DER, MZ_CA_FOREIGN_BLOCK
};
typedef struct {
 int valid;          /* structurally sound PEM bundle */
 unsigned certs;     /* complete CERTIFICATE blocks */
 unsigned bytes;     /* input length */
 long bundle_days;   /* Mozilla header date, epoch days; -1 unknown */
 int error;          /* MZ_CA_* */
} MzCaReport;

/* Strict structural validation: only CERTIFICATE blocks, strict
 * base64, DER SEQUENCE whose declared length equals the decoded
 * length, sane per-cert size. Text outside blocks (Mozilla labels,
 * ## comments) is ignored, as curl does. This proves the file is a
 * complete bundle, not that its roots are honest -- that is what the
 * cert-count floor + pinned embedded fallback are for. */
int mz_ca_pem_validate(const char *buf,size_t len,MzCaReport *out);
int mz_ca_user_trusted(const MzCaReport *r);
const char *mz_ca_error_text(int error);
/* Stale = older than MZ_CA_STALE_DAYS, undated, or dated absurdly in
 * the future. A Wii clock a few days behind the bundle is not stale. */
int mz_ca_is_stale(long bundle_days,long now_days);

/* RD-12: offline mode is a hard gate, not a hint. Local artwork
 * (media poster / homebrew icon) is not network and stays available
 * offline, so refusing downloads costs the user nothing else. */
int mz_net_may_use_network(int offline_mode,int local_only);
const char *mz_net_privacy_text(void);
#endif
