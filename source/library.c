#include "app.h"
#include "wii_id.h"
#include "game_identity.h"
#include "text_fold.h"
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <ctype.h>
typedef struct { DIR *fd;char path[MAIZO_PATH]; } Dir;
typedef struct { Dir dirs[MAIZO_DEPTH]; } Work;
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
typedef struct {System sys;char key[112],title[112],region[12];unsigned short year;} LocalTitle;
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
   char row[384];
   while(fgets(row,sizeof(row),alias) && local_count<max_aliases){
    if(row[0]=='#'||row[0]=='\n')continue;
    char *save=NULL;
    char *sys=strtok_r(row,"\t\r\n",&save);
    char *key=strtok_r(NULL,"\t\r\n",&save);
    char *title=strtok_r(NULL,"\t\r\n",&save);
    char *year=strtok_r(NULL,"\t\r\n",&save);
    char *region=strtok_r(NULL,"\t\r\n",&save);
    if(!sys||!key||!title||!key[0]||!title[0])continue;
    static const char*systems[]={"WII","GC","PS1","SNES","NES","GBA","GB"};
    for(int system=0;system<7;system++)if(!strcmp(sys,systems[system])){
     LocalTitle*entry=&local_titles[local_count++];
     entry->sys=(System)system;
     snprintf(entry->key,sizeof(entry->key),"%s",key);
     snprintf(entry->title,sizeof(entry->title),"%s",title);
     if(year){
      unsigned y=(unsigned)strtoul(year,NULL,10);
      if(y>=1970&&y<=2100)entry->year=(unsigned short)y;
     }
     if(region)snprintf(entry->region,sizeof(entry->region),"%s",region);
     break;
    }
   }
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
 if((g->system==SYSTEM_WII||g->system==SYSTEM_GC)&&strlen(g->id)==6){
  official=official_title(g->id);
  if(official)snprintf(g->name,sizeof(g->name),"%s",official);
  char code=g->id[3];
  const char *region=code=='E'?"USA":code=='J'?"JAPAO":
    (code=='P'||code=='D'||code=='F'||code=='I'||code=='S')?"EUROPA":NULL;
  if(region)snprintf(g->region,sizeof(g->region),"%s",region);
 }
 for(size_t n=0;n<local_count;n++){
  const LocalTitle*t=&local_titles[n];
  if(t->sys!=g->system)continue;
  /* Match by exact ID6 or exact original file/folder stem. */
  if(strcmp(t->key,g->id)&&strcasecmp(t->key,g->name))continue;
  if(!official)snprintf(g->name,sizeof(g->name),"%s",t->title);
  if(t->region[0])snprintf(g->region,sizeof(g->region),"%s",t->region);
  if(t->year)g->year=t->year;
  break;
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
static void insert(Library*l,System sys,const char*path,const char*filename,const char*parent,long long file_size) {
 if(l->count>=MAIZO_MAX_GAMES)return;
 if(sys==SYSTEM_PS1&&ext(filename,".bin")){
  char p[MAIZO_PATH];snprintf(p,sizeof(p),"%s",path);
  char*d=strrchr(p,'.');
  if(d){
   strcpy(d,".cue");FILE*f=fopen(p,"rb");
   if(!f){strcpy(d,".CUE");f=fopen(p,"rb");}
   if(f){fclose(f);return;}
  }
 }
 for(int i=0;i<l->count;i++)if(!strcasecmp(path,l->games[i].path))return;
 Game*g=&l->games[l->count++];memset(g,0,sizeof(*g));g->system=sys;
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
      char xml[4097];size_t got=fread(xml,1,sizeof(xml)-1,fp);fclose(fp);xml[got]=0;
      char *start=strstr(xml,"<name>"),*end=start?strstr(start+6,"</name>"):NULL;
      if(start&&end&&end>start+6){
       size_t len=(size_t)(end-(start+6));
       if(len<sizeof(g->name)){memcpy(g->name,start+6,len);g->name[len]=0;}
      }
      /* Parse optional Homebrew Channel description only during indexing. */
      /* Author/version complete the HB identity (HB-02). */
      {char extra[96]={0};size_t used=0;
       const char*tags[2]={"<author>","<version>"};
       for(int ti=0;ti<2;ti++){
        char*ts=strstr(xml,tags[ti]);
        char*te=ts?strstr(ts,ti?"</version>":"</author>"):NULL;
        if(ts&&te&&te>ts+(ti?9:8)){
         size_t len=(size_t)(te-(ts+(ti?9:8)));
         if(len>40)len=40;
         int w=snprintf(extra+used,sizeof(extra)-used,"%s%.*s",
                        used?" · ":"",(int)len,ts+(ti?9:8));
         if(w>0)used+=(size_t)w<sizeof(extra)-used?(size_t)w:sizeof(extra)-used-1;
        }
       }
       if(extra[0])snprintf(g->description,sizeof(g->description),"%s",extra);
      }
      start=strstr(xml,"<short_description>");
      end=start?strstr(start+19,"</short_description>"):NULL;
      if(start&&end&&end>start+19){
       const char *value=start+19;
       while(value<end&&(*value==' '||*value=='\n'||*value=='\r'||*value=='\t'))value++;
       size_t len=(size_t)(end-value);
       size_t used=strlen(g->description);
       if(used&&used+3<sizeof(g->description)){
        memcpy(g->description+used," - ",3);used+=3;
       }
       if(len>=sizeof(g->description)-used)len=sizeof(g->description)-used-1;
       memcpy(g->description+used,value,len);g->description[used+len]=0;
       for(size_t j=0;j<len;j++)
        if(g->description[j]=='\n'||g->description[j]=='\r'||g->description[j]=='\t')
         g->description[j]=' ';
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
void library_begin(Library*l){library_end(l);metadata_begin();memset(l,0,sizeof(*l));l->work=calloc(1,sizeof(Work));l->scanning=l->work!=NULL;snprintf(l->status,sizeof(l->status),"Procurando arquivos...");}
static int open_root(Library*l){Work*w=(Work*)l->work;
 while(l->root<(int)(sizeof(roots)/sizeof(roots[0]))){int n=l->root++;DIR*d=opendir(roots[n].path);if(!d)continue;
 l->depth=1;w->dirs[0].fd=d;snprintf(w->dirs[0].path,sizeof(w->dirs[0].path),"%s",roots[n].path);
 snprintf(l->status,sizeof(l->status),"Lendo %s",roots[n].path);return 1;}return 0;}
void library_step(Library*l,int budget){if(!l->scanning||!l->work)return;Work*w=(Work*)l->work;
 while(budget-->0){
  if(!l->depth){if(!open_root(l)){l->scanning=0;favorites_load(l);recents_load(l);qsort(l->games,l->count,sizeof(Game),sort_games);metadata_end();snprintf(l->status,sizeof(l->status),"%d arquivos encontrados",l->count);free(l->work);l->work=NULL;return;}continue;}
  Dir*top=&w->dirs[l->depth-1];struct dirent*d=readdir(top->fd);
  if(!d){closedir(top->fd);top->fd=NULL;l->depth--;continue;}
  if(d->d_name[0]=='.')continue;l->entries++;
  char full[MAIZO_PATH];if(snprintf(full,sizeof(full),"%s/%s",top->path,d->d_name)>=(int)sizeof(full))continue;
  struct stat st;if(stat(full,&st))continue;
  if(S_ISDIR(st.st_mode)){if(l->depth==MAIZO_DEPTH)continue;DIR*sub=opendir(full);if(!sub)continue;Dir*child=&w->dirs[l->depth++];child->fd=sub;snprintf(child->path,sizeof(child->path),"%s",full);continue;}
  System sys=roots[l->root-1].system;
  if(S_ISREG(st.st_mode)&&allowed(sys,d->d_name) && (sys!=SYSTEM_HB||l->depth==2)){const char*p=strrchr(top->path,'/');insert(l,sys,full,d->d_name,p?p+1:top->path,(long long)st.st_size);}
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
 const Library*lib;System sys;int fav,count,fav_sum,total;
 char query[40];int index[MAIZO_MAX_GAMES];
} view_cache={0};
static const int*view_build(const Library*l,System sys,const char*q,int fav,int*total){
 if(!q)q="";
 int fav_sum=0;for(int i=0;i<l->count;i++)fav_sum+=l->games[i].favorite?(i+1):0;
 if(view_cache.lib==l&&view_cache.sys==sys&&view_cache.fav==fav&&
    view_cache.count==l->count&&view_cache.fav_sum==fav_sum&&
    !strcmp(view_cache.query,q)){*total=view_cache.total;return view_cache.index;}
 int n=0;
 for(int i=0;i<l->count;i++){const Game*g=&l->games[i];
  if((sys>=SYSTEM_COUNT||g->system==sys)&&(!fav||g->favorite)&&match(g->name,q))
   view_cache.index[n++]=i;}
 view_cache.lib=l;view_cache.sys=sys;view_cache.fav=fav;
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
