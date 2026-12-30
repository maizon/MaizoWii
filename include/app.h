#ifndef MAIZO_APP_H
#define MAIZO_APP_H
#include <gccore.h>
#include <stddef.h>
#include "wiimc_options.h"
#include "input_remap.h"
#include "hid_wizard.h"
#include "i18n.h"
#include "notice.h"
#define MAIZO_MAX_GAMES 1500
#define MAIZO_PATH 512
#define MAIZO_DEPTH 8
typedef enum { SYSTEM_WII=0, SYSTEM_GC, SYSTEM_PS1, SYSTEM_SNES, SYSTEM_NES, SYSTEM_GBA, SYSTEM_GB, SYSTEM_MEDIA, SYSTEM_HB, SYSTEM_COUNT } System;
typedef enum { PAGE_HOME=0, PAGE_LIBRARY, PAGE_DETAIL, PAGE_SEARCH, PAGE_SETTINGS, PAGE_INFO, PAGE_HID, PAGE_CALIBRATION, PAGE_COVERS, PAGE_COVER_PICK, PAGE_WELCOME, PAGE_MENU, PAGE_REMAP, PAGE_HID_WIZARD } Page;
typedef enum { UI_SFX_NAVIGATE=0, UI_SFX_CONFIRM, UI_SFX_BACK, UI_SFX_ERROR, UI_SFX_DOWNLOAD } UiSfxEvent;
typedef struct { System system; char path[MAIZO_PATH],name[112],id[8],description[96],region[12],product_code[16],lookup_title[112];unsigned short year;unsigned favorite;unsigned recent_rank;unsigned size_kb;
char publisher[48],genre[32];unsigned players; /* CP-10 offline metadata, 0/empty = unknown */
int dup_of; /* CP-09: primary copy index, -1 = primary/unique; never hidden */
int hostile_error; /* ES-07: MzHostileReport.error when blocking, else 0 */
unsigned cart_flags; /* MZ_CART_* ROM-header flags (GB SGB/GBC, GBA RTC) */
long long scan_size,scan_mtime; /* CP-07 incremental index fingerprint */ } Game;
typedef struct { Game games[MAIZO_MAX_GAMES];int count,scanning,root,depth,entries;char status[128];void *work;
int index_reused,index_new,index_removed,index_changed,dup_count,scan_cancelled,hostile_bad; } Library;
typedef struct { unsigned theme,layout,ui_sounds,cover_source,cover_art,cover_region,wii_ios,wii_usb_port,gc_memcard,gc_wide,gc_cheats,gc_skip_ipl,gc_video,gc_mc_multi,gc_native_si,gc_rem_limit,ps1_interpreter,ps1_frameskip,ps1_audio,media_volume,ps1_engine,ps1_native,ps1_video,ps1_aspect,ps1_deflicker,ps1_dither,ps1_fps,ps1_limit,gc_scale,gc_offset,video_x,video_y,video_w,video_h,media_player,media_autoboot,frontend_video_mode,video_backend,game_x240,game_x480,game_w240,game_w480;unsigned wiimc_opts[MAIZO_WIIMC_OPTION_COUNT],wiimc_apply,force_vi704;unsigned tv_global,tv_module[SYSTEM_COUNT];unsigned cover_transport;unsigned offline_mode; /* RD-12 */
unsigned sort_mode,hide_empty_systems,reduce_motion,language,input_repeat_delay,input_repeat_rate,input_deadzone,ui_sound_volume;
/* WI-04 per-game Wii options for GXGameSettings.cfg, encoded
 * 0=inherit else loader value+1 (wii_game_options.h order:
 * video,language,ocarina,return,aspect,deflicker). wii_opts_set
 * is the per-game profile mask (runtime only, never global). */
unsigned wii_video,wii_language,wii_ocarina,wii_return,wii_aspect,wii_deflicker,wii_opts_set;
/* IN-08 remap layers: global + per-system (mask bit = layer present)
 * in settings.ini; per-game layer in the game profile file. */
MzRemap remap_global,remap_system[SYSTEM_COUNT],remap_game;
unsigned remap_system_mask,remap_game_set; } Config;
typedef struct { Page page;System system;int selected,scroll,home_selected[SYSTEM_COUNT],settings_row,calibration_row,detail,search_index,favorites,frame,settings_for_game;Page info_return,settings_return;int storage_usb,storage_sd,video_preview_frames,settings_global,in_system;unsigned covers_mask;int covers_row,covers_update,covers_mode,covers_single;
int covers_total[SYSTEM_COUNT],covers_ready[SYSTEM_COUNT];int covers_lock_state; /* CP-14 cached: -1 sem jogo, 0 livre, 1 travada */int menu_row,menu_return_page,reset_armed,welcome_row;
int home_row,home_card,search_global;int cache_clean_armed;
int gc_restore_armed; /* GC-05: DOWN twice in GC detail restores */
int hid_row,remap_row,remap_scope,remap_capturing,remap_target;
MzRemap remap_edit;MzWiz wiz;unsigned wiz_seq;
char remap_msg[128],wiz_msg[128];
/* AC-08/AC-11: recent notices + redundant feedback pill state. */
MzNoticeHistory notices;int feedback_kind,feedback_active;unsigned feedback_frame;char feedback_text[64]; /* home_row 0=games 1=cards; search_global=all systems */unsigned video_previous_mode,video_previous_tv;int tv_preview_pending;Config game_config;char search[40],info[160]; } State;
/* device: 0 wiimote, 1 classic/nunchuk, 2 gamecube, 3 usb hid, 4 keyboard */
typedef struct { int up,down,left,right,accept,back,search,settings,tab_prev,tab_next,refresh,favorite;
int home,page_up,page_down,hid_present,device;char typed;
/* Raw pre-remap action masks: capture screens must see the physical
 * button's default action, not the remapped result. */
unsigned raw_held,raw_pressed; } Input;
typedef struct {
 unsigned vid,pid,reports,read_errors,last_report_id;
 unsigned endpoint,packet_size,multiin,connected_ports;
 unsigned held[4];
 int stick_x[4],stick_y[4];
 int connected,profile_loaded; /* 0=unknown, 1=controller.ini, 2=HID descriptor */
 int keyboard_connected;unsigned keyboard_vid,keyboard_pid,keyboard_reports;
 int last_device;unsigned wpad_held,pad_held,keyboard_held;
 unsigned raw_len,raw_seq,raw_vid,raw_pid;int raw_capture_armed;
} HidDiagnostics;
void library_begin(Library*);void library_step(Library*,int);void library_end(Library*);
/* CP-07: cancel an in-progress scan; partial list stays usable,
 * nothing is compacted away and the saved index is untouched. */
void library_cancel(Library*);
/* sys==SYSTEM_COUNT searches every system (global search). */
int library_visible(const Library*,System,const char*,int,int);int library_total(const Library*,System,const char*,int);
void library_set_sort(unsigned mode); /* 0 name, 1 favorites, 2 year, 3 recents */
void library_resort(Library*);
const char* system_title(System);
int settings_count(System);const char*settings_label(System,int);
const char*settings_category(System,int);
void settings_value(const Config*,System,int,char*,size_t);
int settings_change(Config*,System,int,int);
int settings_is_tv_standard(System,int);
/* 0=value row, 1=covers, 2=calibration, 3=hid, 4=reindex, 5=info, 6=reset, 7=back */
int settings_action(System,int);
#define MAIZO_MENU_COUNT 11
const char*menu_label(int row,int favorites_only);
void config_defaults(Config*);void config_load(Config*);int config_save(const Config*);int config_has_settings(void);
int config_recovery_requested(void);void maizo_log(const char*stage,const char*detail);int config_recovered_from_backup(void);
void config_game_load(Config*,const Config*,const Game*);int config_game_save(const Config*,const Game*);
void favorites_load(Library*);int favorites_save(const Library*);
/* Launch history (recents.txt, most recent first, capped). Recorded
 * before the bootstub handoff, which never returns on success;
 * forgotten again if the launch comes back with an error. */
void recents_load(Library*);int recents_record(Library*,const Game*);
int recents_forget(Library*,const Game*);
/* AC-11: notice history persisted in maizo/avisos.txt. */
void notices_load(MzNoticeHistory*);int notices_save(const MzNoticeHistory*);
void input_init(void);void input_poll(Input*);void input_shutdown(void);
void input_set_tuning(unsigned repeat_delay,unsigned repeat_rate,unsigned deadzone);
void input_storage_ready(int);
void input_hid_diagnostics(HidDiagnostics*);
void input_set_remap(const MzRemap*);
/* IN-14: raw HID report capture for the assisted profile wizard. */
void input_hid_raw_capture_arm(int);
void input_hid_reattach(void);
int input_hid_raw_snapshot(unsigned char*,size_t,int*,unsigned*,unsigned*,unsigned*);
void config_remap_effective(const Config*,System,int,MzRemap*,int*);
int hid_profile_save(unsigned,unsigned,const char*,char*,size_t);
void module_refresh_available(void);
int cover_draw(const Game*,float,float,float,float);
int cover_draw_fill(const Game*,float,float,float,float);
int cover_draw_tilted(const Game*,float,float,float,float,float);
int cover_draw_fill_alpha(const Game*,float,float,float,float,unsigned);
int cover_draw_icon(const Game*,float,float,float,float);
void cover_prefetch(const Game*);
void cover_reset(void);void cover_cache_migrate(void);
/* CP-15: report counts orphan .gxt/.part in maizo/covers without
 * deleting; clean deletes ONLY those, after user confirmation,
 * and reports bytes actually freed. User files are never touched. */
int cover_orphan_report(const Library*,unsigned *bytes_out);
int cover_orphan_clean(const Library*,unsigned *bytes_out);
int cover_destination(const Game*,char*,size_t);
/* CP-14: per-game cover lock (maizo/covers/locked.tsv). Batch
 * downloads never overwrite a locked cover. */
int cover_locked(const Game*);
int cover_lock_set(const Game*,const char *source);
int cover_lock_clear(const Game*);
/* CP-11: visible offline-database version/source/date line. */
void maizo_database_info(char*,size_t);
int cover_on_disk(const Game*);
void cover_forget(const Game*);
unsigned cover_tint(const Game*);
int ui_init(void);void ui_boot_message(const char*);
void ui_draw(const State*,const Library*,const Config*,int);void ui_shutdown(void);
void ui_sfx_event(const Config*,UiSfxEvent);
void frontend_release_resources(void);
void maizo_video_set_calibration(int,int,unsigned,unsigned);
void maizo_video_force_vi704(int enabled);
void maizo_video_frontend_tv_select(unsigned standard);
int module_launch(const Game*,const Config*,char*,size_t);
/* ES-09: 1 + notice when a previous launch breadcrumb is found at
 * boot (module hung / user returned via HOME/RESET); clears it. */
int launch_pending_notice(char*,size_t);
int module_sync_maizogamecube(const Config*,const Game*);int module_available(System);int ps1_bios_present(void);int module_variant_available(System,const Config*);
/* WI-04: merge effective per-game Wii options into the loader's
 * GXGameSettings.cfg. 1 = applied or nothing to apply; 0 + error
 * when the user set an option that cannot reach the loader. */
int wii_game_options_sync(const Game*,const Config*,char*,size_t);
const char* module_name(System);
#endif
