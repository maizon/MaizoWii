/* MD-03 decision + gate (ES-03 registry: docs/REGISTRO_CRASHES.md).
 *
 * The adapted WiiMC (HID) DSI is a known, unmapped crash: no exact
 * ELF was archived, so addr2line cannot resolve the stack today.
 * Decision: the adapted player is REMOVED from the default path.
 * The stable preference (media_player=1, fresh-install default)
 * launches only WiiMC-official, in its browser (no direct autoplay:
 * that was the adapted-only path and silently used the crashing DOL
 * even in "original" mode). If the official DOL is absent the launch
 * fails with an explicit message instead of falling back to the
 * adapted player. The adapted player remains reachable only through
 * the explicit experimental opt-in (media_player=0), labelled as
 * such in settings and in the title detail. Revisit when a stack is
 * mapped on an exact ELF and the same script runs crash-free.
 */
#ifndef MAIZO_MEDIA_GATE_H
#define MAIZO_MEDIA_GATE_H
enum { MZ_MEDIA_NONE=0, MZ_MEDIA_OFFICIAL=1, MZ_MEDIA_ADAPTED=2 };
typedef struct {
 int engine;       /* MZ_MEDIA_* */
 int autoboot;     /* direct playback allowed (adapted only) */
 int experimental; /* engine is the unmapped-DSI adapted player */
 int tv_ignored;   /* forced TV standard the official DOL ignores */
 const char *reason;
} MzMediaDecision;
MzMediaDecision mz_media_gate(unsigned media_player,unsigned media_autoboot,
                              int tv_forced,int official_present,
                              int adapted_present);
#endif
