#ifndef MAIZO_LAUNCH_WATCHDOG_H
#define MAIZO_LAUNCH_WATCHDOG_H
#include <stddef.h>
#include <stdint.h>
/* ES-09: watchdog / black-screen recovery around module launch.
 *
 * Honest architecture: once the bootstub hands off, the frontend no
 * longer exists, so no in-process watchdog can supervise the child
 * DOL. What CAN be guaranteed host-side, and is implemented here:
 *  1. every pre-handoff stage is checkpointed against a deadline;
 *     a stage that overruns or fails returns to a known info page
 *     with the module, stage and error named -- never a silent
 *     black screen from the frontend itself;
 *  2. before handoff a breadcrumb (maizo/launch-pending.txt) is
 *     written; if the module hangs and the user comes back via
 *     HOME/RESET/HBC, the next frontend boot finds the breadcrumb,
 *     explains what was launched and that the return path worked,
 *     and clears it -- the known way back, stated before launch
 *     on the "ABRINDO..." screen as well.
 * Clock is caller-supplied milliseconds (wrap-safe u32 deltas), so
 * host tests drive it deterministically. GPL-2.0-or-later. */
enum {
 MZ_WD_IDLE=0, MZ_WD_ARMED, MZ_WD_READ_DOL, MZ_WD_VALIDATE,
 MZ_WD_WRITE_RECORD, MZ_WD_HANDOFF, MZ_WD_DONE, MZ_WD_FAILED,
 MZ_WD_TIMEOUT
};
enum { MZ_WD_ACT_NONE=0, MZ_WD_ACT_SHOW_RECOVERY, MZ_WD_ACT_RETURN_INFO };
enum { MZ_WD_BOOT_CLEAR_SILENT=0, MZ_WD_BOOT_SHOW_NOTICE };
typedef struct {
 int stage,system;
 uint32_t started_ms,deadline_ms,last_checkpoint_ms,timeout_ms;
 char game[112],module[64],error[128];
} MzWatchdog;
void mz_wd_arm(MzWatchdog *w,uint32_t now_ms,uint32_t timeout_ms,
               int system,const char *game,const char *module);
/* Returns 0 (and latches TIMEOUT) when the deadline already passed. */
int mz_wd_checkpoint(MzWatchdog *w,int stage,uint32_t now_ms);
void mz_wd_fail(MzWatchdog *w,const char *error);
int mz_wd_tick(MzWatchdog *w,uint32_t now_ms); /* -> MZ_WD_ACT_* */
const char *mz_wd_stage_text(int stage);
/* User-facing recovery message: module, stage/error, way back. */
void mz_wd_recovery_text(const MzWatchdog *w,char *buf,size_t cap);
/* Breadcrumb persisted before handoff; fields sanitised to one line. */
int mz_wd_breadcrumb_format(const MzWatchdog *w,char *buf,size_t cap);
int mz_wd_breadcrumb_parse(const char *text,size_t len,MzWatchdog *out);
int mz_wd_boot_decision(int breadcrumb_present,int breadcrumb_parsed);
#endif
