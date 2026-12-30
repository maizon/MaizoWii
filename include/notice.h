#ifndef MAIZO_NOTICE_H
#define MAIZO_NOTICE_H
/* AC-08/AC-11: redundant feedback and notice history.
 *
 * Every event is perceptible through at least two channels: sound
 * (when enabled), a visual pill with a distinct icon/colour, text,
 * and an entry in the recent-notices history. Turning sound off or
 * reduce-motion on never drops an event to a single channel.
 * Important notices (errors) stay until dismissed; the rest get a
 * reading time proportional to their length and remain in history.
 * Pure C, no libogc: host tests execute the real logic. */
#include <stddef.h>

typedef enum {
 MZ_NOTICE_INFO=0, MZ_NOTICE_SUCCESS, MZ_NOTICE_BACK, MZ_NOTICE_ERROR,
 MZ_NOTICE_DOWNLOAD_DONE, MZ_NOTICE_WARNING, MZ_NOTICE_COUNT
} MzNoticeKind;

#define MZ_NOTICE_HISTORY_MAX 12
#define MZ_NOTICE_TEXT_MAX 128

typedef struct {
 int kind;
 unsigned seq;
 unsigned frame;
 int seen;
 char text[MZ_NOTICE_TEXT_MAX];
} MzNotice;

typedef struct {
 MzNotice entries[MZ_NOTICE_HISTORY_MAX];
 int count;
 int head;            /* index of the oldest entry */
 unsigned next_seq;
} MzNoticeHistory;

void mz_notice_init(MzNoticeHistory *h);
/* Push (newest first via mz_notice_get). A consecutive duplicate of
 * the newest entry refreshes it instead of flooding the history.
 * Text is truncated on a UTF-8 boundary; newlines become spaces.
 * Returns the entry sequence number, 0 when rejected. */
int mz_notice_push(MzNoticeHistory *h, int kind, const char *text,
                   unsigned frame);
const MzNotice *mz_notice_get(const MzNoticeHistory *h, int newest_index);
int mz_notice_unseen(const MzNoticeHistory *h);
void mz_notice_mark_seen(MzNoticeHistory *h);
/* Reading time in ms; 0 means sticky (stays until dismissed). */
unsigned mz_notice_read_ms(int kind, const char *text);
int mz_notice_expired(int kind, const char *text, unsigned elapsed_ms);
/* One "kind<TAB>escaped-text" line per entry, oldest first, for
 * avisos.txt persistence. Parse ignores malformed lines. */
int mz_notice_serialize(const MzNoticeHistory *h, char *out, size_t cap);
int mz_notice_parse(MzNoticeHistory *h, const char *text, size_t len);

#define MZ_FEEDBACK_SOUND   1u
#define MZ_FEEDBACK_VISUAL  2u
#define MZ_FEEDBACK_TEXT    4u
#define MZ_FEEDBACK_HISTORY 8u

typedef struct {
 unsigned channels;   /* MZ_FEEDBACK_* mask, always >= 2 bits */
 int sfx;             /* UiSfxEvent value to play when sound is on */
 const char *icon;    /* short ASCII mark, distinct per kind */
 int color_role;      /* distinct colour role per kind */
 unsigned visual_ms;  /* pill lifetime; sticky kinds use 0 + sticky */
 int sticky;
} MzFeedback;

MzFeedback mz_feedback_plan(int kind, int sounds_enabled, int reduce_motion);
#endif
