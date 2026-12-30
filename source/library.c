#include "app.h"
#include "wii_id.h"
#include "game_identity.h"
#include "text_fold.h"
#include "library_index.h"
#include "safe_parse.h"
#include "cover_match.h"
#include "hostile_guard.h"
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>
typedef struct { DIR *fd;char path[MAIZO_PATH]; } Dir;
static unsigned view_generation=0; /* bumped when scan (re)orders games */
typedef struct { Dir dirs[MAIZO_DEPTH];
 /* CP-07: preloaded index entries occupy games[0..preloaded);
  * seen[] marks the ones the live scan confirmed still exist. */
 unsigned char seen[MAIZO_MAX_GAMES];
 int preloaded,meta_loaded,usb_scanned,sd_scanned;
} Work;
static const struct { System system;const char *path; } roots[]={
 {SYSTEM_WII,"usb:/wbfs"},{SYSTEM_WII,"sd:/wbfs"},{SYSTEM_WII,"usb:/roms/wii"},{SYSTEM_WII,"sd:/roms/wii"},
 {SYSTEM_GC,"usb:/games"},{SYSTEM_GC,"sd:/games"},{SYSTEM_GC,"usb:/roms/gamecube"},{SYSTEM_GC,"sd:/roms/gamecube"},
 {SYSTEM_SNES,"usb:/snes9xgx/roms"},{SYSTEM_SNES,"sd:/snes9xgx/roms"},{SYSTEM_SNES,"usb:/roms/snes"},{SYSTEM_SNES,"sd:/roms/snes"},
 {SYSTEM_NES,"usb:/fceugx/roms"},{SYSTEM_NES,"sd:/fceugx/roms"},{SYSTEM_NES,"usb:/roms/nes"},{SYSTEM_NES,"sd:/roms/nes"},
 {SYSTEM_GBA,"usb:/vbagx/roms"},{SYSTEM_GBA,"sd:/vbagx/roms"},{SYSTEM_GBA,"usb:/roms/gba"},{SYSTEM_GBA,"sd:/roms/gba"},
 {SYSTEM_GB,"usb:/vbagx/roms"},{SYSTEM_GB,"sd:/vbagx/roms"},{SYSTEM_GB,"usb:/roms/gb"},{SYSTEM_GB,"sd:/roms/gb"},
 {SYSTEM_PS1,"usb:/ps1"},{SYSTEM_PS1,"sd:/ps1"},{SYSTEM_PS1,"usb:/wiisxrx/isos"},{SYSTEM_PS1,"sd:/wiisxrx/isos"},
 {SYSTEM_PS1,"usb:/roms/ps1"},{SYSTEM_PS1,"sd:/roms/ps1"},{SYSTEM_PS1,"usb:/PSXISOS"},{SYSTEM_PS1,"sd:/PSXISOS"},
 {SYSTEM_MEDIA,"usb:/videos"},{SYSTEM_MEDIA,"sd:/videos"},{SYSTEM_MEDIA,"usb:/movies"},{SYSTEM_MEDIA,"sd:/movies"},{SYSTEM_MEDIA,"usb:/music"},{SYSTEM_MEDIA,"sd:/music"},
 {SYSTEM_MEDIA,"usb:/media"},{SYSTEM_MEDIA,"sd:/media"},
  {SYSTEM_HB,"sd:/apps"},{SYSTEM_HB,"usb:/apps"}
};
/* The GameTDB Wii/GC ID->title index is shipped locally. Load it once on
 * library reindex and release memory after sorting; never read it in UI. */
typedef struct {char id[7],title[112];} OfficialTitle;
static OfficialTitle *titles=NULL;static size_t title_count=0;
typedef struct {MzMeta meta;char folded_base[112];} LocalTitle;
/* CP-11: version/source/date of the offline databases actually
 * found on storage, shown in settings; never invented. */
static MzDbInfo db_titles_info,db_wiitdb_info;
void maizo_database_info(char*out,size_t cap){
 if(!out||cap<2)return;
 char a[160],b[160];
 mz_db_info_format(&db_titles_info,a,sizeof(a));
 mz_db_info_format(&db_wiitdb_info,b,sizeof(b));
 if(db_titles_info.source[0]&&db_wiitdb_info.source[0])
  snprintf(out,cap,"%s | %s",a,b);
 else if(db_wiitdb_info.source[0])snprintf(out,cap,"%s",b);
 else snprintf(out,cap,"%s",a);
}
static LocalTitle *local_titles=NULL;static size_t local_count=0;
static int by_id(const void*a,const void*b){
 return strncmp(((const OfficialTitle*)a)->id,((const OfficialTitle*)b)->id,6);
}
static void metadata_end(void){
 free(titles);titles=NULL;title_count=0;
 free(local_titles);local_titles=NULL;local_count=0;
}
static void metadata_begin(void){
 metadata_end();
 const char *paths[]={
  "usb:/maizo/database/wiitdb-en.txt",
  "sd:/maizo/database/wiitdb-en.txt"
 };
 FILE *f=NULL;
 for(unsigned i=0;i<sizeof(paths)/sizeof(paths[0])&&!f;i++)f=fopen(paths[i],"rb");
 if(f){
 char first[320];
 long start=ftell(f);
 if(fgets(first,sizeof(first),f)&&
    mz_db_wiitdb_parse(first,&db_wiitdb_info)){
  /* header consumed; records follow */
 }else fseek(f,start,SEEK_SET);
 const size_t max_titles=13000;
 titles=(OfficialTitle*)calloc(max_titles,sizeof(*titles));
 if(titles){
 char line[320];
 while(fgets(line,sizeof(line),f) && title_count<max_titles){
  if(strlen(line)<10||line[6]!=' '||line[7]!='='||line[8]!=' ')continue;
  int valid=1;for(int i=0;i<6;i++)if(!isalnum((unsigned char)line[i]))valid=0;
  if(!valid)continue;
  OfficialTitle *t=&titles[title_count];
  memcpy(t->id,line,6);t->id[6]=0;
  char *label=line+9;label[strcspn(label,"\r\n")]=0;
  if(!*label)continue;
  snprintf(t->title,sizeof(t->title),"%s",label);
  title_count++;
 }
 }
 fclose(f);
 }
 if(titles)qsort(titles,title_count,sizeof(*titles),by_id);
 if(title_count)db_wiitdb_info.records=(int)title_count;
 /* Optional strict per-system aliases generated from No-Intro/Redump XML
  * outside the Wii. No fuzzy matching or large ROM hashing on console. */
 const char *alias_paths[]={"usb:/maizo/database/titles.tsv",
                           "sd:/maizo/database/titles.tsv"};
 FILE*alias=NULL;
 for(unsigned j=0;j<2&&!alias;j++)alias=fopen(alias_paths[j],"rb");
 if(alias){
  const size_t max_aliases=3000;
  local_titles=(LocalTitle*)calloc(max_aliases,sizeof(*local_titles));
  if(local_titles){
   char row[768];
   while(fgets(row,sizeof(row),alias) && local_count<max_aliases){
    if(mz_db_header_parse(row,&db_titles_info))continue;
    MzMeta meta;
    if(!mz_meta_parse_line(row,&meta))continue;
    LocalTitle*entry=&local_titles[local_count++];
    entry->meta=meta;
    /* CP-02: folded base of the database key, precomputed once so
     * per-game matching is a plain strcmp during the scan. */
    MzTitleInfo parsed;mz_title_parse(meta.key,&parsed);
    maizo_fold_text(parsed.base,entry->folded_base,
                    (int)sizeof(entry->folded_base));
   }
   if(local_count&&!db_titles_info.records)
    db_titles_info.records=(int)local_count;
   if(local_count&&!db_titles_info.source[0])
    snprintf(db_titles_info.source,sizeof(db_titles_info.source),
             "titles.tsv local");
  }
  fclose(alias);
 }
}
static const char *official_title(const char *id){
 if(!titles||strlen(id)!=6)return NULL;
 OfficialTitle key={0};memcpy(key.id,id,6);
 OfficialTitle *found=bsearch(&key,titles,title_count,sizeof(*titles),by_id);
 return found?found->title:NULL;
}
static void metadata_apply(Game*g){
 const char*official=NULL;
 char stem[112];snprintf(stem,sizeof(stem),"%s",g->name);
 if((g->system==SYSTEM_WII||g->system==SYSTEM_GC)&&strlen(g->id)==6){
  official=official_title(g->id);
  if(official)snprintf(g->name,sizeof(g->name),"%s",official);
  char code=g->id[3];
  const char *region=code=='E'?"USA":code=='J'?"JAPAO":
    (code=='P'||code=='D'||code=='F'||code=='I'||code=='S')?"EUROPA":NULL;
  if(region)snprintf(g->region,sizeof(g->region),"%s",region);
 }
 const MzMeta*hit=NULL;
 for(size_t n=0;n<local_count&&!hit;n++){
  const MzMeta*t=&local_titles[n].meta;
  if(t->system!=(int)g->system)continue;
  /* Exact ID6 or exact original file/folder stem first. */
  if(!strcmp(t->key,g->id)||!strcasecmp(t->key,stem))hit=t;
 }
 if(!hit&&local_count&&(int)g->system<=SYSTEM_GB){
  /* CP-02: declared-tag normalization (region/revision/disc/hack)
   * against the database keys of this system. Ambiguous or
   * disc-mismatched candidates apply NOTHING -- the clean ROM
   * name stays, never a guessed official title. */
  static const char*keys[3000];
  static int owner[3000];
  int nkeys=0;
  MzTitleInfo rom;mz_title_parse(stem,&rom);
  char folded[112];
  maizo_fold_text(rom.base,folded,(int)sizeof(folded));
  for(size_t n=0;n<local_count&&nkeys<3000;n++){
   if(local_titles[n].meta.system!=(int)g->system)continue;
   if(strcmp(local_titles[n].folded_base,folded))continue;
   keys[nkeys]=local_titles[n].meta.key;
   owner[nkeys++]=(int)n;
  }
  if(nkeys){
   int score=0;char why[96];
   int best=mz_cover_match_best(stem,keys,nkeys,&score,
                                why,sizeof(why));
   if(best>=0&&score>=60)hit=&local_titles[owner[best]].meta;
  }
 }
 if(hit){
  if(!official)snprintf(g->name,sizeof(g->name),"%s",hit->title);
  if(hit->region[0])snprintf(g->region,sizeof(g->region),"%s",hit->region);
  if(hit->year)g->year=hit->year;
  /* CP-10 complete metadata, only from the offline database. */
  if(hit->publisher[0])
   snprintf(g->publisher,sizeof(g->publisher),"%s",hit->publisher);
  if(hit->genre[0])snprintf(g->genre,sizeof(g->genre),"%s",hit->genre);
  if(hit->players)g->players=hit->players;
  if(hit->description[0]&&!g->description[0])
   snprintf(g->description,sizeof(g->description),"%.95s",
            hit->description);
 }
}
static int ext(const char*s,const char*e){const char*d=strrchr(s,'.');return d&&!strcasecmp(d,e);}
static int allowed(System s,const char*n){
  if(s==SYSTEM_HB)return !strcasecmp(n,"boot.dol");
 if(s==SYSTEM_WII)return ext(n,".wbfs")||ext(n,".iso");
 if(s==SYSTEM_GC)return ext(n,".iso")||ext(n,".gcm")||ext(n,".ciso");
 if(s==SYSTEM_SNES)return ext(n,".sfc")||ext(n,".smc")||ext(n,".fig")||ext(n,".zip");
 if(s==SYSTEM_NES)return ext(n,".nes")||ext(n,".fds")||ext(n,".unf")||ext(n,".zip");
 if(s==SYSTEM_GBA)return ext(n,".gba");
 if(s==SYSTEM_GB)return ext(n,".gb")||ext(n,".gbc")||ext(n,".sgb");
 /* CHD/M3U are rejected by WiiSX/WiiSXRX autoboot (launch_args.c);
  * listing them as playable only to block them frustrates (PS-03). */
 if(s==SYSTEM_PS1)return ext(n,".cue")||ext(n,".pbp")||ext(n,".iso")||ext(n,".img")||ext(n,".bin");
 const char*e[]={".avi",".mp4",".mkv",".m4v",".mov",".flv",".mpg",".mpeg",".vob",".iso",".wmv",".mp3",".ogg",".flac",".wav",".aac",".m4a"};
 for(unsigned i=0;i<sizeof(e)/sizeof(e[0]);i++)if(ext(n,e[i]))return 1;return 0;
}

/* PS1 .cue size: the sheet is tiny; the real size is the referenced
 * FILE tracks (.bin/.img) beside it. Parse bounded, scan-time only. */
static unsigned cue_total_kb(const char*cue_path,unsigned sheet_kb){
 FILE*f=fopen(cue_path,"rb");if(!f)return sheet_kb;
 char dir[MAIZO_PATH];snprintf(dir,sizeof(dir),"%s",cue_path);
 char*slash=strrchr(dir,'/');if(slash)*slash=0;else dir[0]=0;
 unsigned total=sheet_kb;char line[512];int tracks=0;
 while(tracks<32&&fgets(line,sizeof(line),f)){
  char*p=line;while(*p==' '||*p=='\t')p++;
  if(strncasecmp(p,"FILE",4))continue;
  char*q1=strchr(p,'"');if(!q1)continue;
  char*q2=strchr(q1+1,'"');if(!q2||q2==q1+1)continue;
  *q2=0;const char*name=q1+1;
  const char*base=strrchr(name,'/');if(base)name=base+1;
  base=strrchr(name,'\\');if(base)name=base+1;
  char full[MAIZO_PATH];
  if(snprintf(full,sizeof(full),"%s/%s",dir,name)>=(int)sizeof(full))continue;
  struct stat st;if(stat(full,&st)==0&&st.st_size>0){
   total+=(unsigned)((st.st_size+1023)/1024);tracks++;
  }
 }
 fclose(f);return total;
}
static void fill_game(Library*l,Game*g,System sys,const char*path,const char*filename,const char*parent,long long file_size,long long mtime);
static void insert(Library*l,System sys,const char*path,const char*filename,const char*parent,long long file_size,long long mtime) {
 Work*w=(Work*)l->work;
 if(sys==SYSTEM_PS1&&ext(filename,".bin")){
  char p[MAIZO_PATH];snprintf(p,sizeof(p),"%s",path);
  char*d=strrchr(p,'.');
  if(d){
   strcpy(d,".cue");FILE*f=fopen(p,"rb");
   if(!f){strcpy(d,".CUE");f=fopen(p,"rb");}
   if(f){fclose(f);return;}
  }
 }
 for(int i=0;i<l->count;i++)if(!strcasecmp(path,l->games[i].path)){
  if(!w||w->seen[i])return; /* already confirmed this scan */
  w->seen[i]=1;
  Game*old=&l->games[i];
  if(old->system==sys&&mz_index_fresh(old->scan_size,old->scan_mtime,
                                      file_size,mtime)){
   l->index_reused++;return; /* CP-07: no probe, no metadata */
  }
  l->index_changed++;
  fill_game(l,old,sys,path,filename,parent,file_size,mtime);
  return;
 }
 if(l->count>=MAIZO_MAX_GAMES)return;
 if(w)w->seen[l->count]=1;
 l->index_new++;
 fill_game(l,&l->games[l->count++],sys,path,filename,parent,file_size,mtime);
}
static void fill_game(Library*l,Game*g,System sys,const char*path,const char*filename,const char*parent,long long file_size,long long mtime) {
 Work*w=(Work*)l->work;
 if(w&&!w->meta_loaded){metadata_begin();w->meta_loaded=1;}
 memset(g,0,sizeof(*g));g->system=sys;g->dup_of=-1;
 g->scan_size=file_size;g->scan_mtime=mtime;
 snprintf(g->path,sizeof(g->path),"%s",path);
 const char*n=sys==SYSTEM_HB?parent:(!strcasecmp(filename,"game.iso")||!strcasecmp(filename,"disc2.iso"))?parent:filename;
 snprintf(g->name,sizeof(g->name),"%s",n);
 /* Own package apps are identified, never disguised as games (HB-04). */
 if(sys==SYSTEM_HB&&(!strcasecmp(parent,"maizo")||!strcasecmp(parent,"MaizoWii")||
    !strcasecmp(parent,"maizo-forwarder")||!strcasecmp(parent,"maizo-installer"))){
  char marked[112];snprintf(marked,sizeof(marked),"[MAIZO] %s",g->name);
  snprintf(g->name,sizeof(g->name),"%s",marked);
 }
 char*d=strrchr(g->name,'.');if(d)*d=0;
 for(d=g->name;*d;d++)if(*d=='_')*d=' ';
 if(sys==SYSTEM_HB){
   /* Read a bounded name from meta.xml once, not during rendering. */
   char meta[MAIZO_PATH];
   if(snprintf(meta,sizeof(meta),"%s",path)<(int)sizeof(meta)){
    char *slash=strrchr(meta,'/');
    if(slash){
     snprintf(slash+1,(size_t)(meta+sizeof(meta)-(slash+1)),"meta.xml");
     FILE *fp=fopen(meta,"rb");
     if(fp){
      char xml[4097];size_t got=fread(xml,1,sizeof(xml)-1,fp);fclose(fp);
      /* ES-14: bounded meta.xml parser (entities decoded, malformed
       * fields dropped). Author/version complete HB identity (HB-02);
       * <coder> is the tag Homebrew Channel actually writes. */
      MaizoMeta parsed;
      maizo_parse_meta_xml(xml,got,&parsed);
      if(parsed.name[0])
       snprintf(g->name,sizeof(g->name),"%s",parsed.name);
      {char extra[96]={0};
       if(parsed.author[0]&&parsed.version[0])
        snprintf(extra,sizeof(extra),"%.40s \xc2\xb7 %.40s",
                 parsed.author,parsed.version);
       else if(parsed.author[0])
        snprintf(extra,sizeof(extra),"%.40s",parsed.author);
       else if(parsed.version[0])
        snprintf(extra,sizeof(extra),"%.40s",parsed.version);
       if(extra[0])snprintf(g->description,sizeof(g->description),
                            "%s",extra);
      }
      if(parsed.short_description[0]){
       size_t used=strlen(g->description);
       if(used&&used+3<sizeof(g->description)){
        memcpy(g->description+used," - ",3);used+=3;
       }
       snprintf(g->description+used,sizeof(g->description)-used,
                "%s",parsed.short_description);
      }
     }
    }
   }
  }
  if(sys==SYSTEM_WII){
  const char*b=strrchr(parent,'[');const char*end=b?strchr(b,']'):NULL;
  if(b&&end&&end-b==7){int valid=1;for(int j=1;j<=6;j++)if(!isalnum((unsigned char)b[j]))valid=0;
   if(valid){memcpy(g->id,b+1,6);g->id[6]=0;}}
  if(!g->id[0]&&strlen(filename)>=10&&filename[6]=='.'){int valid=1;for(int j=0;j<6;j++)if(!isalnum((unsigned char)filename[j]))valid=0;
   if(valid){memcpy(g->id,filename,6);g->id[6]=0;}}
  /* Wii backups often use pretty folder/file names without [ID6].
   * WBFS embeds its real disc header at 0x200; ISO starts at zero.
   * Do not confuse a friendly title with a valid USB Loader GX ID. */
  if(!g->id[0])maizo_wii_id_from_file(path,g->id);
 }
 /* Verify Wii/GC disc identifiers against the actual native header,
  * not merely an editable USB folder name. For classic cartridges, retain
  * native header title/product code as an additional No-Intro lookup hint. */
 char product[16]={0},internal[112]={0};
 int verified=maizo_game_probe_identity(path,(int)sys,product,sizeof(product),
                                         internal,sizeof(internal));
 if(sys==SYSTEM_WII||sys==SYSTEM_GC){
  /* CISO headers and invalid ISO data must never be used as GameTDB IDs.
   * On a verifiable ISO, the physical header always outranks filename ID. */
  g->id[0]=0;
  if(verified&&strlen(product)==6)
   snprintf(g->id,sizeof(g->id),"%s",product);
 }else if(verified){
  snprintf(g->product_code,sizeof(g->product_code),"%s",product);
 }
 if(verified&&internal[0])
  snprintf(g->lookup_title,sizeof(g->lookup_title),"%s",internal);
 /* Size comes from the scan stat (one stat per file, not two);
  * a PS1 .cue adds its referenced tracks. */
 if(file_size>0)g->size_kb=(unsigned)((file_size+1023)/1024);
 if(sys==SYSTEM_PS1&&ext(filename,".cue"))g->size_kb=cue_total_kb(path,g->size_kb);
 /* ES-07: hostile/corrupt item is recorded, never fatal to the
  * scan. Only blocking errors stick to the entry (launch guard in
  * main.c); a bad meta.xml/cover must not condemn the game. */
 {MzHostileReport hostile;
  if(!mz_hostile_probe_file(path,(int)sys,&hostile)&&hostile.blocking){
   g->hostile_error=hostile.error;
   if(!g->description[0])
    snprintf(g->description,sizeof(g->description),
             "ARQUIVO COM ERRO: %s",hostile.message);
  }}
 /* GB-04/GBA-04: SGB/GBC/RTC declaration flags from the ROM
  * header itself, persisted in the index (cart_flags). */
 g->cart_flags=maizo_cart_flags(path,(int)sys);
 metadata_apply(g);
}
static unsigned library_sort_mode=0;
static int sort_games(const void*a,const void*b){
 const Game*x=a,*y=b;
 if(x->system!=y->system)return (int)x->system-(int)y->system;
 if(library_sort_mode==1&&x->favorite!=y->favorite)
  return x->favorite?-1:1; /* favorites first */
 if(library_sort_mode==3&&x->recent_rank!=y->recent_rank){
  if(!x->recent_rank)return 1; /* never played last */
  if(!y->recent_rank)return -1;
  return (int)x->recent_rank-(int)y->recent_rank;
 }
 if(library_sort_mode==4){
  int by_region=strcasecmp(x->region,y->region);
  if(by_region)return by_region;
 }
 if(library_sort_mode==2&&x->year!=y->year){
  if(!x->year)return 1; /* unknown year last */
  if(!y->year)return -1;
  return (int)x->year-(int)y->year;
 }
 int by_name=strcasecmp(x->name,y->name);
 return by_name?by_name:strcmp(x->path,y->path);
}
void library_set_sort(unsigned mode){library_sort_mode=mode%5;}
/* Re-sort in place after the user changes ordering/favorites.
 * Only safe between scans; main calls it when not scanning. */
void library_resort(Library*l){
 if(l&&!l->scanning&&l->count>1)
  qsort(l->games,l->count,sizeof(Game),sort_games);
}
void library_end(Library*l){metadata_end();Work*w=(Work*)l->work;if(w){for(int i=0;i<l->depth;i++)if(w->dirs[i].fd)closedir(w->dirs[i].fd);free(w);}l->work=NULL;l->depth=0;l->scanning=0;}
/* CP-07 persisted index: usb:/maizo/library-index.tsv (sd fallback).
 * Header carries entry count + FNV checksum of the payload; any
 * mismatch (truncated write, hand edit, old format) rejects the
 * whole file and the scan simply probes everything, as before. */
static int index_load(Library*l,Work*w){
 static const char*paths[2]={"usb:/maizo/library-index.tsv",
                             "sd:/maizo/library-index.tsv"};
 for(int d=0;d<2;d++){
  FILE*f=fopen(paths[d],"rb");if(!f)continue;
  char line[1700];
  int want=-1;unsigned want_sum=0;
  if(!fgets(line,sizeof(line),f)||
     sscanf(line,"MZIDX1 %d %x",&want,&want_sum)!=2||want<0){
   fclose(f);continue;
  }
  /* Pass 1: verify count+checksum before trusting any entry. */
  unsigned sum=2166136261u;int lines=0,ok=1;
  long payload=ftell(f);
  while(fgets(line,sizeof(line),f)){
   size_t len=strlen(line);
   if(!len||line[len-1]!='\n'){ok=0;break;} /* truncated tail */
   sum=mz_index_checksum_update(sum,line,len);
   lines++;
  }
  if(!ok||lines!=want||sum!=want_sum){fclose(f);continue;}
  if(fseek(f,payload,SEEK_SET)){fclose(f);continue;}
  int loaded=0;
  while(loaded<MAIZO_MAX_GAMES&&fgets(line,sizeof(line),f)){
   MzIndexEntry e;
   if(!mz_index_parse_line(line,&e))continue;
   Game*g=&l->games[loaded];memset(g,0,sizeof(*g));
   g->system=(System)e.system;g->dup_of=-1;
   snprintf(g->path,sizeof(g->path),"%s",e.path);
   snprintf(g->name,sizeof(g->name),"%s",e.name);
   snprintf(g->id,sizeof(g->id),"%s",e.id);
   snprintf(g->product_code,sizeof(g->product_code),"%s",e.product_code);
   snprintf(g->region,sizeof(g->region),"%s",e.region);
   snprintf(g->description,sizeof(g->description),"%s",e.description);
   snprintf(g->lookup_title,sizeof(g->lookup_title),"%s",e.lookup_title);
   snprintf(g->publisher,sizeof(g->publisher),"%s",e.publisher);
   snprintf(g->genre,sizeof(g->genre),"%s",e.genre);
   g->players=e.players;g->hostile_error=e.hostile_error;
   g->cart_flags=e.cart_flags;
   g->year=e.year;g->size_kb=e.size_kb;
   g->scan_size=e.file_size;g->scan_mtime=e.mtime;
   loaded++;
  }
  fclose(f);
  l->count=loaded;w->preloaded=loaded;
  return loaded;
 }
 return 0;
}
static void game_to_entry(const Game*g,MzIndexEntry*e){
 memset(e,0,sizeof(*e));e->system=(int)g->system;
 snprintf(e->path,sizeof(e->path),"%s",g->path);
 snprintf(e->name,sizeof(e->name),"%s",g->name);
 snprintf(e->id,sizeof(e->id),"%s",g->id);
 snprintf(e->product_code,sizeof(e->product_code),"%s",g->product_code);
 snprintf(e->region,sizeof(e->region),"%s",g->region);
 snprintf(e->description,sizeof(e->description),"%s",g->description);
 snprintf(e->lookup_title,sizeof(e->lookup_title),"%s",g->lookup_title);
 snprintf(e->publisher,sizeof(e->publisher),"%s",g->publisher);
 snprintf(e->genre,sizeof(e->genre),"%s",g->genre);
 e->players=g->players;
 e->year=g->year;e->size_kb=g->size_kb;
 e->file_size=g->scan_size;e->mtime=g->scan_mtime;
 e->hostile_error=g->hostile_error;
 e->cart_flags=g->cart_flags;
}
static void index_save(Library*l,Work*w){
 /* Save on a device that was actually scanned this run; writing a
  * partial list over the only index of an absent device would
  * erase its entries. */
 const char*dev=w->usb_scanned?"usb":w->sd_scanned?"sd":NULL;
 if(!dev)return;
 char dir[64],tmp[96],dest[96],bak[96];
 snprintf(dir,sizeof(dir),"%s:/maizo",dev);mkdir(dir,0777);
 snprintf(tmp,sizeof(tmp),"%s:/maizo/library-index.tmp",dev);
 snprintf(dest,sizeof(dest),"%s:/maizo/library-index.tsv",dev);
 snprintf(bak,sizeof(bak),"%s:/maizo/library-index.bak",dev);
 /* Deterministic formatting: checksum pass, then write pass. */
 unsigned sum=2166136261u;int count=0;char line[1700];
 for(int i=0;i<l->count;i++){
  MzIndexEntry e;game_to_entry(&l->games[i],&e);
  int n=mz_index_format_line(&e,line,sizeof(line));
  if(n<=0)continue;
  sum=mz_index_checksum_update(sum,line,(size_t)n);
  count++;
 }
 FILE*f=fopen(tmp,"wb");if(!f)return;
 int ok=fprintf(f,"MZIDX1 %d %08x\n",count,sum)>=0;
 for(int i=0;ok&&i<l->count;i++){
  MzIndexEntry e;game_to_entry(&l->games[i],&e);
  int n=mz_index_format_line(&e,line,sizeof(line));
  if(n>0&&fwrite(line,1,(size_t)n,f)!=(size_t)n)ok=0;
 }
 if(fclose(f))ok=0;
 if(!ok){remove(tmp);return;}
 /* Same bak-dance as config.c commit_file: FAT rename over an
  * existing file is not reliable. */
 remove(bak);
 if(rename(dest,bak)!=0){ /* no previous index: fine */ }
 if(rename(tmp,dest)==0)remove(bak);
 else{rename(bak,dest);remove(tmp);}
}
static void mark_duplicates(Library*l){
 static MzDupRef refs[MAIZO_MAX_GAMES];
 static int dup_of[MAIZO_MAX_GAMES];
 for(int i=0;i<l->count;i++){
  refs[i].system=(int)l->games[i].system;
  refs[i].id=l->games[i].id;refs[i].name=l->games[i].name;
  refs[i].path=l->games[i].path;refs[i].size_kb=l->games[i].size_kb;
 }
 l->dup_count=mz_dup_mark(refs,l->count,dup_of);
 for(int i=0;i<l->count;i++)l->games[i].dup_of=dup_of[i];
}
static void finish_scan(Library*l,int cancelled){
 Work*w=(Work*)l->work;
 l->scanning=0;l->scan_cancelled=cancelled;view_generation++;
 if(w)for(int i=0;i<l->depth;i++)if(w->dirs[i].fd)closedir(w->dirs[i].fd);
 l->depth=0;
 if(!cancelled&&w){
  /* Only a complete scan may drop preloaded entries whose files
   * vanished; a cancelled scan keeps the partial list honest. */
  int kept=0;
  for(int i=0;i<l->count;i++){
   if(i<w->preloaded&&!w->seen[i]){l->index_removed++;continue;}
   if(kept!=i)l->games[kept]=l->games[i];
   kept++;
  }
  l->count=kept;
 }
 l->hostile_bad=0;
 for(int i=0;i<l->count;i++)if(l->games[i].hostile_error)l->hostile_bad++;
 favorites_load(l);recents_load(l);
 qsort(l->games,l->count,sizeof(Game),sort_games);
 metadata_end();
 mark_duplicates(l); /* after sort: dup_of indexes the final order */
 if(cancelled)
  snprintf(l->status,sizeof(l->status),
   "Indexacao cancelada: %d arquivos (lista parcial, nada apagado)",
   l->count);
 else{
  if(w)index_save(l,w);
  snprintf(l->status,sizeof(l->status),
   "%d arquivos (%d reaproveitados, %d novos, %d alterados, %d removidos, %d duplicados, %d com erro)",
   l->count,l->index_reused,l->index_new,l->index_changed,
   l->index_removed,l->dup_count,l->hostile_bad);
 }
 free(l->work);l->work=NULL;
}
void library_cancel(Library*l){
 if(l&&l->scanning&&l->work)finish_scan(l,1);
}
void library_begin(Library*l){
 library_end(l);memset(l,0,sizeof(*l));view_generation++;
 Work*w=(Work*)calloc(1,sizeof(Work));l->work=w;
 l->scanning=w!=NULL;
 if(w&&index_load(l,w)>0)
  snprintf(l->status,sizeof(l->status),
   "Indice anterior: %d arquivos, conferindo mudancas... (B cancela)",
   l->count);
 else snprintf(l->status,sizeof(l->status),"Procurando arquivos... (B cancela)");
}
static int open_root(Library*l){Work*w=(Work*)l->work;
 int total=(int)(sizeof(roots)/sizeof(roots[0]));
 while(l->root<total){int n=l->root++;DIR*d=opendir(roots[n].path);if(!d)continue;
 if(!strncmp(roots[n].path,"usb:",4))w->usb_scanned=1;else w->sd_scanned=1;
 l->depth=1;w->dirs[0].fd=d;snprintf(w->dirs[0].path,sizeof(w->dirs[0].path),"%s",roots[n].path);
 /* Honest progress: folders done/total (mz_progress_percent),
  * never a guessed time. */
 snprintf(l->status,sizeof(l->status),"Lendo %s (%d/%d pastas, %d%%, %d jogos) - B cancela",
  roots[n].path,n+1,total,mz_progress_percent(n+1,total),l->count);
 return 1;}return 0;}
void library_step(Library*l,int budget){if(!l->scanning||!l->work)return;Work*w=(Work*)l->work;
 while(budget-->0){
  if(!l->depth){if(!open_root(l)){finish_scan(l,0);return;}continue;}
  Dir*top=&w->dirs[l->depth-1];struct dirent*d=readdir(top->fd);
  if(!d){closedir(top->fd);top->fd=NULL;l->depth--;continue;}
  if(d->d_name[0]=='.')continue;l->entries++;
  char full[MAIZO_PATH];if(snprintf(full,sizeof(full),"%s/%s",top->path,d->d_name)>=(int)sizeof(full))continue;
  struct stat st;if(stat(full,&st))continue;
  if(S_ISDIR(st.st_mode)){if(l->depth==MAIZO_DEPTH)continue;DIR*sub=opendir(full);if(!sub)continue;Dir*child=&w->dirs[l->depth++];child->fd=sub;snprintf(child->path,sizeof(child->path),"%s",full);continue;}
  System sys=roots[l->root-1].system;
  if(S_ISREG(st.st_mode)&&allowed(sys,d->d_name) && (sys!=SYSTEM_HB||l->depth==2)){const char*p=strrchr(top->path,'/');insert(l,sys,full,d->d_name,p?p+1:top->path,(long long)st.st_size,(long long)st.st_mtime);}
 }}
/* Accent/punctuation-folded substring search: typing ACAO or
 * POKEMON on the A-Z keyboard finds "Ação"/"Pokémon" (UI-11). */
static int match(const char*s,const char*q){return maizo_text_match(s,q);}
/* SYSTEM_COUNT is the global-search wildcard: PS5/Xbox-style search
 * across every system, not just the shelf in focus. */
/* Filtered view-model cache: ui_draw asks total/visible many times
 * per frame; rebuilding the filtered index list once per
 * (library,sys,query,fav) turns per-frame O(n) text matching into
 * O(1) lookups. Key includes count + favorite checksum so scan
 * growth and favorite toggles invalidate naturally. */
static struct {
 const Library*lib;System sys;int fav,count,fav_sum,total;unsigned gen;
 char query[40];int index[MAIZO_MAX_GAMES];
} view_cache={0};
static const int*view_build(const Library*l,System sys,const char*q,int fav,int*total){
 if(!q)q="";
 int fav_sum=0;for(int i=0;i<l->count;i++)fav_sum+=l->games[i].favorite?(i+1):0;
 if(view_cache.lib==l&&view_cache.gen==view_generation&&
    view_cache.sys==sys&&view_cache.fav==fav&&
    view_cache.count==l->count&&view_cache.fav_sum==fav_sum&&
    !strcmp(view_cache.query,q)){*total=view_cache.total;return view_cache.index;}
 int n=0;
 for(int i=0;i<l->count;i++){const Game*g=&l->games[i];
  if((sys>=SYSTEM_COUNT||g->system==sys)&&(!fav||g->favorite)&&match(g->name,q))
   view_cache.index[n++]=i;}
 view_cache.lib=l;view_cache.gen=view_generation;
 view_cache.sys=sys;view_cache.fav=fav;
 view_cache.count=l->count;view_cache.fav_sum=fav_sum;view_cache.total=n;
 snprintf(view_cache.query,sizeof(view_cache.query),"%s",q);
 *total=n;return view_cache.index;
}
int library_visible(const Library*l,System sys,const char*q,int fav,int idx){
 if(idx<0)return -1;int total;const int*index=view_build(l,sys,q,fav,&total);
 return idx<total?index[idx]:-1;
}
int library_total(const Library*l,System sys,const char*q,int fav){
 int total;view_build(l,sys,q,fav,&total);return total;
}
