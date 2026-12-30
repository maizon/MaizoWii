#ifndef MAIZO_COVER_MATCH_H
#define MAIZO_COVER_MATCH_H
#include <stddef.h>
/* Frente D core: CP-02 classic cover matching, CP-03 local art
 * (media poster / homebrew icon.png / user sidecar), CP-10/CP-11
 * offline metadata + versioned database, CP-14 per-game cover lock.
 *
 * Pure host-testable logic (no gccore, no FAT, no network):
 * library.c/covers.c/cover_download.c own the device I/O and call
 * into here for every decision, so the rules below are exactly
 * what tools/test_frenteD_*.py executes.
 *
 * Matching rule (CP-02, documented for the UI): only DECLARED tags
 * are normalized -- region, revision, disc N and hack/translation
 * markers written in the ROM name itself. Nothing is guessed from
 * similarity: the folded base title must be identical, a declared
 * disc never matches a different declared disc, and a tie between
 * equally good candidates is reported as ambiguous instead of
 * picking one silently. Every outcome carries a short reason. */
#define MZ_TF_HACK        1u
#define MZ_TF_TRANSLATION 2u
#define MZ_TF_BETA        4u
#define MZ_TF_DEMO        8u
#define MZ_TF_PROTO       16u

typedef struct {
 char base[112];      /* title with declared tags removed */
 char region[12];     /* USA/EUROPA/JAPAO/BRASIL/MUNDO or "" */
 char revision[16];   /* "1", "A", "1.1" or "" */
 int disc;            /* 0 = undeclared, else 1..9 */
 unsigned flags;      /* MZ_TF_* */
} MzTitleInfo;
void mz_title_parse(const char *stem, MzTitleInfo *out);
/* Ordered provider-name candidates for one ROM stem: exact name,
 * declared region (+disc), other regions, bare base. Deduplicated.
 * Returns count written (<= max). */
int mz_title_candidates(const char *stem, char out[][160], int max);
/* Best provider candidate for a ROM stem, or -1 with the reason in
 * `why` (disco diferente / ambiguo / sem correspondencia...).
 * Score 0..100; hack/translation ROMs may match the retail cover
 * but score lower and say so in `why`. */
int mz_cover_match_best(const char *stem,
                        const char *const *candidates, int n,
                        int *score_out, char *why, size_t why_cap);

/* CP-03: ordered local artwork paths for one library entry.
 * system uses app.h numbering (7=media, 8=homebrew). Homebrew:
 * the app's own icon.png first. Media: sidecar poster next to the
 * file. Games: user sidecar art next to the ROM. PNG only -- the
 * frontend has no JPEG decoder and must not pretend otherwise. */
int mz_local_art_candidates(int system, const char *path,
                            char out[][512], int max);

/* CP-10/CP-11: one titles.tsv record. v1 = 5 columns
 * (SYSTEM KEY TITLE YEAR REGION); v2 adds PUBLISHER GENRE PLAYERS
 * DESCRIPTION. Both parse through here; a malformed line is
 * rejected whole, never half-applied. */
typedef struct {
 int system; /* app.h numbering, 0..6 in the database */
 char key[112], title[112], region[12];
 char publisher[48], genre[32], description[160];
 unsigned short year;
 unsigned players; /* 0 = unknown */
} MzMeta;
int mz_meta_parse_line(const char *line, MzMeta *out);

typedef struct {
 int version;        /* database format version, 0 = unknown */
 int records;        /* declared record count, 0 = unknown */
 char source[64];    /* e.g. "No-Intro SNES", "GameTDB Wii/GC" */
 char date[16];      /* YYYY-MM-DD or "" when not declared */
} MzDbInfo;
/* "#MAIZODB2<TAB>version=2<TAB>source=...<TAB>date=...<TAB>records=N" */
int mz_db_header_parse(const char *line, MzDbInfo *out);
/* GameTDB wiitdb first line: "TITLES = ... version: YYYYMMDDHHMMSS" */
int mz_db_wiitdb_parse(const char *line, MzDbInfo *out);
/* Visible one-liner for settings; honest when no database exists. */
void mz_db_info_format(const MzDbInfo *db, char *out, size_t cap);

/* CP-14: per-game cover lock registry (maizo/covers/locked.tsv,
 * one "SYSTEM<TAB>KEY<TAB>SOURCE" line per locked cover). A batch
 * download/update NEVER overwrites a locked cover; only the
 * explicit single-game choice may replace it (and re-locks). */
typedef struct { int system; char key[120], source[24]; } MzCoverLock;
enum { MZ_LOCK_ALLOW = 0, MZ_LOCK_SKIP = 1 };
int mz_lock_decision(int locked, int single_explicit, int update);
int mz_lock_parse_line(const char *line, MzCoverLock *out);
int mz_lock_format_line(const MzCoverLock *lock, char *out, size_t cap);
int mz_lock_contains(const MzCoverLock *locks, int n,
                     int system, const char *key);
#endif
