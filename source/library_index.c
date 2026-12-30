#include "library_index.h"
#include "text_fold.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

int mz_index_fresh(long long old_size, long long old_mtime,
                   long long size, long long mtime){
 return old_size > 0 && old_mtime != 0 &&
        old_size == size && old_mtime == mtime;
}
int mz_progress_percent(int done, int total){
 if(total <= 0) return -1;
 if(done <= 0) return 0;
 if(done >= total) return 100;
 return (int)((long long)done * 100 / total);
}
unsigned mz_index_checksum_update(unsigned h, const char *data, size_t len){
 for(size_t i = 0; i < len; i++){
  h ^= (unsigned char)data[i];
  h *= 16777619u;
 }
 return h;
}
unsigned mz_index_checksum(const char *data, size_t len){
 return mz_index_checksum_update(2166136261u, data, len);
}

/* --- escaped TSV line: sys path name id product region year
 *     size_kb file_size mtime description lookup_title --- */
static int put_escaped(char *out, size_t cap, int n, const char *s){
 for(const char *p = s ? s : ""; *p; p++){
  const char *esc = *p == '\t' ? "\\t" : *p == '\n' ? "\\n" :
                    *p == '\r' ? "\\r" : *p == '\\' ? "\\\\" : NULL;
  if(esc){
   if(n + 2 >= (int)cap) return -1;
   out[n++] = esc[0]; out[n++] = esc[1];
  }else{
   if(n + 1 >= (int)cap) return -1;
   out[n++] = *p;
  }
 }
 return n;
}
static int put_field(char *out, size_t cap, int n, const char *s, int last){
 n = put_escaped(out, cap, n, s);
 if(n < 0 || n + 1 >= (int)cap) return -1;
 out[n++] = last ? '\n' : '\t';
 out[n] = 0;
 return n;
}
int mz_index_format_line(const MzIndexEntry *e, char *out, size_t cap){
 if(!e || !out || cap < 32 || e->system < 0 ||
    e->system >= MZ_INDEX_SYSTEMS || !e->path[0]) return -1;
 char num[96];
 int n = snprintf(out, cap, "%d\t", e->system);
 if(n < 0 || (size_t)n >= cap) return -1;
 n = put_field(out, cap, n, e->path, 0); if(n < 0) return -1;
 n = put_field(out, cap, n, e->name, 0); if(n < 0) return -1;
 n = put_field(out, cap, n, e->id, 0); if(n < 0) return -1;
 n = put_field(out, cap, n, e->product_code, 0); if(n < 0) return -1;
 n = put_field(out, cap, n, e->region, 0); if(n < 0) return -1;
 snprintf(num, sizeof(num), "%u\t%u\t%lld\t%lld\t",
          (unsigned)e->year, e->size_kb, e->file_size, e->mtime);
 size_t nl = strlen(num);
 if((size_t)n + nl >= cap) return -1;
 memcpy(out + n, num, nl); n += (int)nl; out[n] = 0;
 n = put_field(out, cap, n, e->description, 0); if(n < 0) return -1;
 n = put_field(out, cap, n, e->lookup_title, 0); if(n < 0) return -1;
 n = put_field(out, cap, n, e->publisher, 0); if(n < 0) return -1;
 n = put_field(out, cap, n, e->genre, 0); if(n < 0) return -1;
 snprintf(num, sizeof(num), "%u\t%d\t%u\n", e->players,
          e->hostile_error, e->cart_flags);
 nl = strlen(num);
 if((size_t)n + nl >= cap) return -1;
 memcpy(out + n, num, nl); n += (int)nl; out[n] = 0;
 return n;
}
static int get_field(const char **cursor, char *out, size_t cap, int last){
 const char *p = *cursor;
 size_t n = 0;
 while(*p && *p != '\t' && *p != '\n'){
  char c = *p++;
  if(c == '\\' && *p){
   char e = *p++;
   c = e == 't' ? '\t' : e == 'n' ? '\n' : e == 'r' ? '\r' : e;
  }
  if(n + 1 >= cap) return 0; /* overlong field: reject whole line */
  out[n++] = c;
 }
 out[n] = 0;
 if(last){
  if(*p == '\n') p++;
  else if(*p) return 0;
 }else{
  if(*p != '\t') return 0;
  p++;
 }
 *cursor = p;
 return 1;
}
static int get_ll(const char **cursor, long long *value){
 char buf[32];
 if(!get_field(cursor, buf, sizeof(buf), 0) || !buf[0]) return 0;
 char *end = NULL;
 long long v = strtoll(buf, &end, 10);
 if(!end || *end) return 0;
 *value = v;
 return 1;
}
int mz_index_parse_line(const char *line, MzIndexEntry *e){
 if(!line || !e || !line[0]) return 0;
 MzIndexEntry tmp; memset(&tmp, 0, sizeof(tmp));
 const char *p = line;
 long long sys, year, size_kb;
 if(!get_ll(&p, &sys) || sys < 0 || sys >= MZ_INDEX_SYSTEMS) return 0;
 tmp.system = (int)sys;
 if(!get_field(&p, tmp.path, sizeof(tmp.path), 0) || !tmp.path[0])
  return 0;
 if(!get_field(&p, tmp.name, sizeof(tmp.name), 0)) return 0;
 if(!get_field(&p, tmp.id, sizeof(tmp.id), 0)) return 0;
 if(!get_field(&p, tmp.product_code, sizeof(tmp.product_code), 0))
  return 0;
 if(!get_field(&p, tmp.region, sizeof(tmp.region), 0)) return 0;
 if(!get_ll(&p, &year) || year < 0 || year > 2100) return 0;
 if(!get_ll(&p, &size_kb) || size_kb < 0 || size_kb > 0x7fffffffLL)
  return 0;
 tmp.year = (unsigned short)year;
 tmp.size_kb = (unsigned)size_kb;
 if(!get_ll(&p, &tmp.file_size) || tmp.file_size < 0) return 0;
 if(!get_ll(&p, &tmp.mtime)) return 0;
 if(!get_field(&p, tmp.description, sizeof(tmp.description), 0))
  return 0;
 /* Appended fields (CP-10 then ES-07): older lines end earlier and
  * still parse with unknown metadata / hostile_error 0. */
 if(!get_field(&p, tmp.lookup_title, sizeof(tmp.lookup_title), 0)){
  const char *retry = p;
  if(!get_field(&retry, tmp.lookup_title,
                sizeof(tmp.lookup_title), 1)) return 0;
  *e = tmp; return 1;
 }
 if(!get_field(&p, tmp.publisher, sizeof(tmp.publisher), 0)) return 0;
 if(!get_field(&p, tmp.genre, sizeof(tmp.genre), 0)) return 0;
 {
  char buf[16]; const char *q = p;
  if(get_field(&q, buf, sizeof(buf), 1)){
   /* Frente-D line: players is last, no hostile field yet. */
   char *end = NULL; long players = strtol(buf, &end, 10);
   if(!end || *end || players < 0 || players > 8) return 0;
   tmp.players = (unsigned)players; *e = tmp; return 1;
  }
  if(!get_field(&p, buf, sizeof(buf), 0)) return 0;
  char *end = NULL; long players = strtol(buf, &end, 10);
  if(!end || *end || players < 0 || players > 8) return 0;
  tmp.players = (unsigned)players;
  /* ES-07 line ends at hostile_error; frente-G appends cart_flags. */
  const char *r = p;
  if(get_field(&r, buf, sizeof(buf), 1)){
   if(!buf[0]) return 0;
   long hostile = strtol(buf, &end, 10);
   if(!end || *end || hostile < 0 || hostile > 64) return 0;
   tmp.hostile_error = (int)hostile; *e = tmp; return 1;
  }
  if(!get_field(&p, buf, sizeof(buf), 0) || !buf[0]) return 0;
  long hostile = strtol(buf, &end, 10);
  if(!end || *end || hostile < 0 || hostile > 64) return 0;
  tmp.hostile_error = (int)hostile;
  if(!get_field(&p, buf, sizeof(buf), 1) || !buf[0]) return 0;
  long flags = strtol(buf, &end, 10);
  if(!end || *end || flags < 0 || flags > 255) return 0;
  tmp.cart_flags = (unsigned)flags;
 }
 *e = tmp;
 return 1;
}

/* --- CP-09 duplicates --- */
void mz_dup_key(int system, const char *id, const char *name,
                char *out, size_t cap){
 if(!out || cap < 8) return;
 out[0] = 0;
 if(system < 0 || system >= MZ_INDEX_SYSTEMS) return;
 if(id && strlen(id) == 6){
  snprintf(out, cap, "%d#%s", system, id);
  return;
 }
 char folded[112];
 if(!name || !maizo_fold_text(name, folded, (int)sizeof(folded)))
  return; /* no identity: never grouped */
 snprintf(out, cap, "%d~%s", system, folded);
}
static int better_primary(const MzDupRef *a, const MzDupRef *b){
 /* 1 when a should be primary over b */
 if(a->size_kb != b->size_kb) return a->size_kb > b->size_kb;
 int a_usb = a->path && !strncmp(a->path, "usb:/", 5);
 int b_usb = b->path && !strncmp(b->path, "usb:/", 5);
 if(a_usb != b_usb) return a_usb;
 return 0; /* tie: first seen stays primary */
}
int mz_dup_mark(const MzDupRef *refs, int n, int *dup_of){
 if(!refs || !dup_of || n <= 0) return 0;
 for(int i = 0; i < n; i++) dup_of[i] = -1;
 /* Precompute keys once: n <= MAIZO_MAX_GAMES (1500), so the
  * pairwise compare below is plain strcmp, once per scan. */
 char (*keys)[160] = (char(*)[160])calloc((size_t)n, sizeof(*keys));
 if(!keys) return 0;
 for(int i = 0; i < n; i++)
  mz_dup_key(refs[i].system, refs[i].id, refs[i].name,
             keys[i], sizeof(keys[i]));
 int dups = 0;
 for(int i = 0; i < n; i++){
  if(!keys[i][0]) continue;
  int primary = i;
  for(int j = 0; j < n; j++){
   if(j == i || strcmp(keys[i], keys[j])) continue;
   if(better_primary(&refs[j], &refs[primary]) ||
      (primary == i && j < i &&
       !better_primary(&refs[i], &refs[j])))
    primary = j;
  }
  if(primary != i){ dup_of[i] = primary; dups++; }
 }
 free(keys);
 return dups;
}

/* --- CP-15 orphan cache --- */
static int ends_with_ci(const char *s, const char *suffix){
 size_t a = strlen(s), b = strlen(suffix);
 return a > b && !strcasecmp(s + a - b, suffix);
}
int mz_cache_classify(const char *filename,
                      const char *const *referenced, int nref){
 if(!filename || !filename[0] || filename[0] == '.')
  return MZ_CACHE_KEEP;
 if(ends_with_ci(filename, ".part")) return MZ_CACHE_PART;
 if(!ends_with_ci(filename, ".gxt")) return MZ_CACHE_KEEP;
 char stem[128];
 size_t len = strlen(filename) - 4;
 if(len == 0 || len >= sizeof(stem)) return MZ_CACHE_KEEP;
 memcpy(stem, filename, len); stem[len] = 0;
 /* Platform icons (and their T variants) are package art, not
  * per-game covers: keep even when no game references them. */
 static const char *icons[] = {
  "IWII", "IGC2", "IPS1", "ISNES", "INES", "IGBA", "IGB",
  "IMEDIA", "IHB", "TWII", "TGC2", "TPS1", "TSNES", "TNES",
  "TGBA", "TGB", "TMEDIA", "THB"
 };
 for(unsigned i = 0; i < sizeof(icons) / sizeof(icons[0]); i++)
  if(!strcasecmp(stem, icons[i])) return MZ_CACHE_KEEP;
 for(int i = 0; i < nref; i++)
  if(referenced && referenced[i] && !strcasecmp(stem, referenced[i]))
   return MZ_CACHE_KEEP;
 return MZ_CACHE_ORPHAN;
}
