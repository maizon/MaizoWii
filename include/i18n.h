#ifndef MAIZO_I18N_H
#define MAIZO_I18N_H
/* AC-04/AC-05/AC-09: interface languages (pt-BR, en, es), accented
 * text that the embedded font can really render, layout budgets so a
 * longer translation never overflows its slot, and plain-language
 * errors (probable cause + next step, technical code only as a
 * suffix). Pure C, no libogc: host tests execute the real tables. */
#include <stddef.h>

typedef enum { MZ_LANG_PT=0, MZ_LANG_EN=1, MZ_LANG_ES=2,
               MZ_LANG_COUNT=3 } MzLang;

typedef enum {
 MZ_STR_SETTINGS_GENERAL=0, MZ_STR_SETTINGS_SYSTEM, MZ_STR_GAME_OPTIONS,
 MZ_STR_BACK, MZ_STR_OPEN, MZ_STR_SEARCH, MZ_STR_SEARCH_ALL,
 MZ_STR_TYPE_NAME, MZ_STR_NO_RESULTS, MZ_STR_ERASE_HINT, MZ_STR_RESULTS,
 MZ_STR_LANGUAGE, MZ_STR_NOTICE, MZ_STR_PRESS_AB_BACK,
 MZ_STR_RECENT_NOTICES, MZ_STR_YES, MZ_STR_NO, MZ_STR_ON, MZ_STR_OFF,
 MZ_STR_CONFIRM, MZ_STR_CANCEL, MZ_STR_START, MZ_STR_DETAILS,
 MZ_STR_FAVORITE, MZ_STR_FAVORITES, MZ_STR_ALL_GAMES, MZ_STR_LIBRARY,
 MZ_STR_MENU, MZ_STR_WELCOME, MZ_STR_CONTINUE, MZ_STR_THEME,
 MZ_STR_LAYOUT, MZ_STR_RENDERER, MZ_STR_UI_SOUND, MZ_STR_SORT_LIBRARY,
 MZ_STR_HIDE_EMPTY, MZ_STR_COVER_SOURCE, MZ_STR_COVER_ART,
 MZ_STR_COVER_REGION, MZ_STR_ACCESSIBILITY, MZ_STR_DIAGNOSTICS,
 MZ_STR_MANAGE_COVERS, MZ_STR_CALIBRATE, MZ_STR_REINDEX, MZ_STR_ABOUT,
 MZ_STR_RESET_DEFAULTS, MZ_STR_APPEARANCE, MZ_STR_COVERS,
 MZ_STR_CONTROLS, MZ_STR_TOOLS, MZ_STR_DOWNLOAD_DONE,
 MZ_STR_DOWNLOAD_COVERS, MZ_STR_SELECT, MZ_STR_CHANGE, MZ_STR_APPLY,
 MZ_STR_ENTER, MZ_STR_SYSTEMS, MZ_STR_CATEGORIES, MZ_STR_GAMES,
 MZ_STR_WRITE, MZ_STR_ERASE, MZ_STR_CLOSE_GUIDE, MZ_STR_SHOW_ALL,
 MZ_STR_SHOW_FAV_ONLY, MZ_STR_GENERAL_OPTIONS, MZ_STR_SYSTEM_OPTIONS,
 MZ_STR_COVER_CENTER, MZ_STR_CALIBRATE_CRT, MZ_STR_CLEAN_ORPHAN,
 MZ_STR_GRAPHICS_RENDERER, MZ_STR_TV_STANDARD, MZ_STR_FORCE_VI704,
 MZ_STR_REPEAT_DELAY, MZ_STR_REPEAT_RATE, MZ_STR_DEADZONE,
 MZ_STR_NORMAL, MZ_STR_CALM, MZ_STR_CALM_BIG, MZ_STR_NAME_AZ,
 MZ_STR_FAV_FIRST, MZ_STR_YEAR_NAME, MZ_STR_RECENT_FIRST,
 MZ_STR_REGION_NAME, MZ_STR_INHERIT, MZ_STR_PREPARING, MZ_STR_YOUR_WII,
 MZ_STR_OPEN_HOME, MZ_STR_COUNT
} MzStr;

int mz_lang_sanitize(unsigned value);          /* invalid -> pt-BR */
const char *mz_lang_code(int lang);            /* "pt-BR" / "en" / "es" */
const char *mz_lang_name(int lang);            /* autonym, any UI lang */
int mz_lang_parse(const char *text);           /* -1 when unknown */
int mz_lang_cycle(int lang, int dir);
void mz_i18n_set_lang(int lang);
int mz_i18n_lang(void);
const char *mz_str_lang(int lang, int id);
const char *mz_str(int id);                    /* current language */
/* Character budget of the layout slot for this string; every shipped
 * translation fits it (host-tested), so switching language cannot
 * push text out of its row/pill. 0 for an unknown id. */
int mz_str_budget(int id);

/* UTF-8 helpers for accented UI text. */
int mz_text_chars(const char *s);              /* codepoints, -1 invalid */
/* 1 when every codepoint has a glyph in the embedded UI font
 * (ASCII, Latin-1 letters/punctuation, dashes/quotes/bullet/ellipsis). */
int mz_text_renderable(const char *s);
/* Copy at most max_chars codepoints, ellipsis when truncated, never
 * splitting a UTF-8 sequence. Returns chars written. */
int mz_text_truncate(const char *in, char *out, size_t cap, int max_chars);
/* Word-wrap one line of at most max_chars codepoints from *cursor
 * (advanced past the line and following spaces). 0 at end of text. */
int mz_text_wrap(const char **cursor, char *out, size_t cap, int max_chars);

/* Accent-insensitive search: "ACAO" finds "Ação" and "ação" finds
 * "Acao" (UTF-8, raw Latin-1 and combining marks all fold). */
int mz_search_match(const char *name, const char *query);

/* AC-09 plain-language errors. */
typedef enum {
 MZ_ERR_NONE=0, MZ_ERR_STORAGE, MZ_ERR_SAVE, MZ_ERR_GAME_MISSING,
 MZ_ERR_MODULE_MISSING, MZ_ERR_DOL_INVALID, MZ_ERR_NETWORK,
 MZ_ERR_TLS_CLOCK, MZ_ERR_TLS_CERT, MZ_ERR_TIMEOUT,
 MZ_ERR_HTTP_NOT_FOUND, MZ_ERR_HTTP_SERVER, MZ_ERR_COVER_NOT_FOUND,
 MZ_ERR_GX_FALLBACK, MZ_ERR_UNKNOWN, MZ_ERR_COUNT
} MzErr;

/* Classify a raw technical message ("CURL 60: ...", "DOL invalido")
 * into a plain-language category. Accent/case insensitive. */
int mz_error_classify(const char *raw);
/* Two simple sentences: what happened + what to do next. The raw
 * technical code, when given, is appended as "(codigo X)" only. */
int mz_error_text(int lang, int err, const char *code,
                  char *out, size_t cap);
#endif
