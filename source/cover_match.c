#include "cover_match.h"
#include "text_fold.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>

/* --- CP-02 declared-tag parsing --- */
static void copy_trim(char *dst, size_t cap, const char *src, size_t len){
 while(len && (src[0]==' '||src[0]=='-'||src[0]=='_')){src++;len--;}
 while(len && (src[len-1]==' '||src[len-1]=='-'||src[len-1]=='_'))len--;
 if(len>=cap)len=cap-1;
 memcpy(dst,src,len);dst[len]=0;
}
static int tag_eq(const char *tag, const char *word){
 return !strcasecmp(tag,word);
}
static const char *region_of(const char *tag){
 static const struct{const char *tag,*name;} map[]={
  {"USA","USA"},{"U","USA"},{"US","USA"},{"NTSC-U","USA"},
  {"NTSC","USA"},{"America","USA"},
  {"Europe","EUROPA"},{"EUR","EUROPA"},{"E","EUROPA"},
  {"PAL","EUROPA"},{"EU","EUROPA"},
  {"Japan","JAPAO"},{"J","JAPAO"},{"JP","JAPAO"},{"NTSC-J","JAPAO"},
  {"Brazil","BRASIL"},{"BR","BRASIL"},
  {"World","MUNDO"},{"W","MUNDO"},
 };
 for(unsigned i=0;i<sizeof(map)/sizeof(map[0]);i++)
  if(tag_eq(tag,map[i].tag))return map[i].name;
 return NULL;
}
/* One parenthesised/bracketed tag, already extracted. Returns 1
 * when the tag is a declared marker we normalize away. */
static int apply_tag(MzTitleInfo *t, const char *tag){
 const char *region=region_of(tag);
 if(region){if(!t->region[0])snprintf(t->region,sizeof(t->region),"%s",region);return 1;}
 if(!strncasecmp(tag,"Disc ",5)||!strncasecmp(tag,"Disk ",5)||
    !strncasecmp(tag,"CD ",3)){
  const char *p=tag+strlen(tag)-1;
  if(*p>='1'&&*p<='9'){t->disc=*p-'0';return 1;}
 }
 if(!strncasecmp(tag,"CD",2)&&tag[2]>='1'&&tag[2]<='9'&&!tag[3]){
  t->disc=tag[2]-'0';return 1;
 }
 if(!strncasecmp(tag,"Rev ",4)||!strncasecmp(tag,"Revision ",9)){
  const char *p=strchr(tag,' ')+1;
  snprintf(t->revision,sizeof(t->revision),"%s",p);return 1;
 }
 if((tag[0]=='v'||tag[0]=='V')&&isdigit((unsigned char)tag[1])){
  snprintf(t->revision,sizeof(t->revision),"%s",tag+1);return 1;
 }
 if(tag_eq(tag,"Beta")){t->flags|=MZ_TF_BETA;return 1;}
 if(tag_eq(tag,"Demo")||tag_eq(tag,"Sample")){t->flags|=MZ_TF_DEMO;return 1;}
 if(tag_eq(tag,"Proto")||tag_eq(tag,"Prototype")){t->flags|=MZ_TF_PROTO;return 1;}
 if(tag_eq(tag,"Hack")||tag_eq(tag,"Hacked")||
    (tag[0]=='h'&&isdigit((unsigned char)tag[1]))){
  t->flags|=MZ_TF_HACK;return 1;
 }
 if(!strncasecmp(tag,"T+",2)||!strncasecmp(tag,"T-",2)||
    tag_eq(tag,"Traducao")||tag_eq(tag,"Traduzido")||
    tag_eq(tag,"Translation")||tag_eq(tag,"PTBR")||tag_eq(tag,"PT-BR")){
  t->flags|=MZ_TF_TRANSLATION;return 1;
 }
 if(tag_eq(tag,"!")||tag_eq(tag,"b")||tag_eq(tag,"a")||
    tag_eq(tag,"o")||tag_eq(tag,"f")||tag_eq(tag,"p")||
    tag_eq(tag,"Unl")||tag_eq(tag,"Unlicensed"))return 1; /* dump flags */
 /* Language list "(En,Fr,De)": 2-letter codes separated by commas. */
 if(strlen(tag)>=2&&strlen(tag)%3==2){
  int lang=1;
  for(size_t i=0;tag[i];i++)
   if(i%3==2){if(tag[i]!=',')lang=0;}
   else if(!isalpha((unsigned char)tag[i]))lang=0;
  if(lang)return 1;
 }
 /* Year "(1990)" is metadata, not part of the provider title. */
 if(strlen(tag)==4&&isdigit((unsigned char)tag[0])&&
    isdigit((unsigned char)tag[3]))return 1;
 return 0;
}
void mz_title_parse(const char *stem, MzTitleInfo *out){
 memset(out,0,sizeof(*out));
 if(!stem)return;
 char work[224];
 snprintf(work,sizeof(work),"%s",stem);
 /* Extract (...) and [...] groups; unknown groups stay in base. */
 char base[224];size_t bn=0;
 for(size_t i=0;work[i]&&bn+1<sizeof(base);){
  if(work[i]=='('||work[i]=='['){
   char close=work[i]=='('?')':']';
   char *end=strchr(work+i,close);
   if(end){
    char tag[80];size_t len=(size_t)(end-(work+i)-1);
    if(len<sizeof(tag)){
     memcpy(tag,work+i+1,len);tag[len]=0;
     /* "[T+Por_CBT]": translator credit after '_' is not title. */
     char *credit=strchr(tag,'_');if(credit&&tag[0]=='T')*credit=0;
     if(apply_tag(out,tag)){i=(size_t)(end-work)+1;continue;}
    }
   }
  }
  base[bn++]=work[i++];
 }
 base[bn]=0;
 /* Collapse the spaces left where tags were removed. */
 char clean[224];size_t cn=0;int space=0;
 for(size_t i=0;base[i];i++){
  char c=base[i]=='_'?' ':base[i];
  if(c==' '){space=cn>0;continue;}
  if(space&&cn+1<sizeof(clean))clean[cn++]=' ';
  space=0;
  if(cn+1<sizeof(clean))clean[cn++]=c;
 }
 clean[cn]=0;
 /* Trailing "- CD1" / "- Disc 2" without parentheses (checked
  * after bracket tags, so "Jogo - CD1 [NTSC-U]" still parses). */
 char *dash=strstr(clean," - ");
 if(dash&&apply_tag(out,dash+3)&&out->disc)*dash=0;
 copy_trim(out->base,sizeof(out->base),clean,strlen(clean));
}
static const char *region_label(const char *region){
 if(!strcmp(region,"EUROPA"))return "Europe";
 if(!strcmp(region,"JAPAO"))return "Japan";
 if(!strcmp(region,"BRASIL"))return "Brazil";
 if(!strcmp(region,"MUNDO"))return "World";
 return "USA";
}
static void add_candidate(char out[][160], int max, int *n,
                          const char *text){
 if(!text[0]||*n>=max)return;
 for(int i=0;i<*n;i++)if(!strcmp(out[i],text))return;
 snprintf(out[*n],160,"%s",text);(*n)++;
}
int mz_title_candidates(const char *stem, char out[][160], int max){
 if(!stem||!out||max<1)return 0;
 MzTitleInfo t;mz_title_parse(stem,&t);
 int n=0;char buf[160];
 add_candidate(out,max,&n,stem);
 if(!t.base[0])return n;
 /* Declared region first (with disc, then without), then the
  * other provider regions, then the bare base title. */
 /* Provider regions only; BRASIL/MUNDO enter via `first` when
  * declared, so the bare base always fits in a 10-slot list. */
 static const char *order[]={"USA","EUROPA","JAPAO"};
 const char *first=t.region[0]?t.region:"USA";
 for(int pass=0;pass<2;pass++){
  for(unsigned i=0;i<sizeof(order)/sizeof(order[0]);i++){
   const char *region=pass==0?first:order[i];
   if(pass==1&&!strcmp(region,first))continue;
   if(pass==0&&i>0)break;
   if(t.disc){
    snprintf(buf,sizeof(buf),"%s (%s) (Disc %d)",t.base,
             region_label(region),t.disc);
    add_candidate(out,max,&n,buf);
   }
   snprintf(buf,sizeof(buf),"%s (%s)",t.base,region_label(region));
   add_candidate(out,max,&n,buf);
  }
 }
 if(t.disc){
  snprintf(buf,sizeof(buf),"%s (Disc %d)",t.base,t.disc);
  add_candidate(out,max,&n,buf);
 }
 add_candidate(out,max,&n,t.base);
 return n;
}
static void set_why(char *why, size_t cap, const char *text){
 if(why&&cap)snprintf(why,cap,"%s",text);
}
int mz_cover_match_best(const char *stem,
                        const char *const *candidates, int n,
                        int *score_out, char *why, size_t why_cap){
 if(score_out)*score_out=0;
 if(!stem||!candidates||n<1){
  set_why(why,why_cap,"sem candidatos do provedor");return -1;
 }
 MzTitleInfo rom;mz_title_parse(stem,&rom);
 char rom_fold[160];
 maizo_fold_text(rom.base,rom_fold,(int)sizeof(rom_fold));
 int best=-1,best_score=0,tied=0,disc_blocked=0;
 for(int i=0;i<n;i++){
  if(!candidates[i])continue;
  if(!strcmp(candidates[i],stem)){ /* exact provider name wins */
   if(score_out)*score_out=100;
   set_why(why,why_cap,"nome exato do provedor");
   return i;
  }
  MzTitleInfo c;mz_title_parse(candidates[i],&c);
  char fold[160];
  maizo_fold_text(c.base,fold,(int)sizeof(fold));
  if(strcmp(fold,rom_fold))continue;
  if(rom.disc&&c.disc&&rom.disc!=c.disc){disc_blocked=1;continue;}
  int score=60;
  if(rom.region[0]&&c.region[0])
   score+=!strcmp(rom.region,c.region)?30:5;
  else if(c.region[0])score+=15;
  if(rom.disc&&c.disc==rom.disc)score+=10;
  if(rom.revision[0]&&c.revision[0]&&
     strcasecmp(rom.revision,c.revision))score-=5;
  if(score>best_score){best=i;best_score=score;tied=0;}
  else if(score==best_score&&score>0)tied=1;
 }
 if(best<0){
  set_why(why,why_cap,disc_blocked?
   "so existe capa de outro disco (disco declarado difere)":
   "titulo base nao encontrado no provedor");
  return -1;
 }
 if(tied){
  set_why(why,why_cap,"ambiguo: dois candidatos igualmente bons");
  return -1;
 }
 if(score_out)*score_out=best_score;
 if(rom.flags&MZ_TF_TRANSLATION)
  set_why(why,why_cap,"traducao declarada: capa do original");
 else if(rom.flags&MZ_TF_HACK)
  set_why(why,why_cap,"hack declarado: capa do original");
 else
  set_why(why,why_cap,"titulo/regiao/disco normalizados");
 return best;
}

/* --- CP-03 local artwork --- */
static int add_path(char out[][512], int max, int *n,
                    const char *dir, const char *name){
 if(*n>=max)return 0;
 int written=snprintf(out[*n],512,"%s/%s",dir,name);
 if(written<1||written>=512)return 0;
 (*n)++;return 1;
}
int mz_local_art_candidates(int system, const char *path,
                            char out[][512], int max){
 if(system<0||system>8||!path||!out||max<1)return 0;
 const char *slash=strrchr(path,'/');
 if(!slash||slash==path)return 0;
 char dir[512];size_t dlen=(size_t)(slash-path);
 if(dlen>=sizeof(dir))return 0;
 memcpy(dir,path,dlen);dir[dlen]=0;
 const char *file=slash+1;
 char stem[256];snprintf(stem,sizeof(stem),"%s",file);
 char *dot=strrchr(stem,'.');if(dot)*dot=0;
 int n=0;char name[288];
 if(system==8){ /* homebrew: the app's own icon first */
  add_path(out,max,&n,dir,"icon.png");
  add_path(out,max,&n,dir,"cover.png");
  return n;
 }
 snprintf(name,sizeof(name),"%s.png",stem);
 add_path(out,max,&n,dir,name);
 if(system==7){ /* media poster conventions */
  snprintf(name,sizeof(name),"%s-poster.png",stem);
  add_path(out,max,&n,dir,name);
  add_path(out,max,&n,dir,"poster.png");
  add_path(out,max,&n,dir,"folder.png");
  add_path(out,max,&n,dir,"cover.png");
 }
 return n;
}

/* --- CP-10/CP-11 metadata + database version --- */
static int split_tabs(char *work, char *fields[], int max_fields){
 int n=0;char *p=work;
 while(n<max_fields){
  fields[n++]=p;
  char *tab=strchr(p,'\t');
  if(!tab)break;
  *tab=0;p=tab+1;
 }
 return n;
}
static void strip_eol(char *s){
 size_t n=strlen(s);
 while(n&&(s[n-1]=='\n'||s[n-1]=='\r'))s[--n]=0;
}
int mz_meta_parse_line(const char *line, MzMeta *out){
 if(!line||!out||line[0]=='#'||line[0]=='\n'||!line[0])return 0;
 char work[768];snprintf(work,sizeof(work),"%s",line);
 strip_eol(work);
 char *f[9];int n=split_tabs(work,f,9);
 if(n<3)return 0;
 static const char *systems[]={"WII","GC","PS1","SNES","NES","GBA","GB"};
 MzMeta m;memset(&m,0,sizeof(m));m.system=-1;
 for(int i=0;i<7;i++)if(!strcmp(f[0],systems[i]))m.system=i;
 if(m.system<0||!f[1][0]||!f[2][0])return 0;
 if(strlen(f[1])>=sizeof(m.key)||strlen(f[2])>=sizeof(m.title))return 0;
 snprintf(m.key,sizeof(m.key),"%s",f[1]);
 snprintf(m.title,sizeof(m.title),"%s",f[2]);
 if(n>3&&f[3][0]){
  char *end=NULL;long y=strtol(f[3],&end,10);
  if(!end||*end||y<1970||y>2100)return 0;
  m.year=(unsigned short)y;
 }
 if(n>4)snprintf(m.region,sizeof(m.region),"%s",f[4]);
 if(n>5)snprintf(m.publisher,sizeof(m.publisher),"%s",f[5]);
 if(n>6)snprintf(m.genre,sizeof(m.genre),"%s",f[6]);
 if(n>7&&f[7][0]){
  char *end=NULL;long p=strtol(f[7],&end,10);
  if(!end||*end||p<0||p>8)return 0;
  m.players=(unsigned)p;
 }
 if(n>8)snprintf(m.description,sizeof(m.description),"%s",f[8]);
 *out=m;return 1;
}
int mz_db_header_parse(const char *line, MzDbInfo *out){
 if(!line||!out||strncmp(line,"#MAIZODB",8))return 0;
 char work[512];snprintf(work,sizeof(work),"%s",line);
 strip_eol(work);
 MzDbInfo db;memset(&db,0,sizeof(db));
 db.version=atoi(work+8);
 char *f[8];int n=split_tabs(work,f,8);
 for(int i=1;i<n;i++){
  if(!strncmp(f[i],"version=",8))db.version=atoi(f[i]+8);
  else if(!strncmp(f[i],"source=",7))
   snprintf(db.source,sizeof(db.source),"%s",f[i]+7);
  else if(!strncmp(f[i],"date=",5))
   snprintf(db.date,sizeof(db.date),"%s",f[i]+5);
  else if(!strncmp(f[i],"records=",8))db.records=atoi(f[i]+8);
 }
 if(db.version<1)return 0;
 *out=db;return 1;
}
int mz_db_wiitdb_parse(const char *line, MzDbInfo *out){
 if(!line||!out||strncmp(line,"TITLES",6))return 0;
 const char *v=strstr(line,"version:");
 if(!v)return 0;
 v+=8;while(*v==' ')v++;
 if(strlen(v)<8)return 0;
 for(int i=0;i<8;i++)if(!isdigit((unsigned char)v[i]))return 0;
 MzDbInfo db;memset(&db,0,sizeof(db));
 db.version=1;
 snprintf(db.source,sizeof(db.source),"GameTDB Wii/GC");
 snprintf(db.date,sizeof(db.date),"%.4s-%.2s-%.2s",v,v+4,v+6);
 *out=db;return 1;
}
void mz_db_info_format(const MzDbInfo *db, char *out, size_t cap){
 if(!out||cap<2)return;
 if(!db||(!db->source[0]&&!db->version)){
  snprintf(out,cap,"DATABASE: sem database offline instalada");
  return;
 }
 snprintf(out,cap,"DATABASE: %s%s%s%s v%d%s%d registros",
  db->source[0]?db->source:"offline",
  db->date[0]?" (":"",db->date,db->date[0]?")":"",
  db->version,db->records?" - ":"",db->records);
}

/* --- CP-14 cover lock --- */
int mz_lock_decision(int locked, int single_explicit, int update){
 (void)update; /* "atualizar existentes" never beats a lock */
 if(locked&&!single_explicit)return MZ_LOCK_SKIP;
 return MZ_LOCK_ALLOW;
}
int mz_lock_parse_line(const char *line, MzCoverLock *out){
 if(!line||!out||line[0]=='#'||!line[0])return 0;
 char work[320];snprintf(work,sizeof(work),"%s",line);
 strip_eol(work);
 char *f[3];int n=split_tabs(work,f,3);
 if(n<2||!f[1][0])return 0;
 char *end=NULL;long sys=strtol(f[0],&end,10);
 if(!end||*end||sys<0||sys>8)return 0;
 if(strlen(f[1])>=sizeof(out->key))return 0;
 memset(out,0,sizeof(*out));
 out->system=(int)sys;
 snprintf(out->key,sizeof(out->key),"%s",f[1]);
 if(n>2)snprintf(out->source,sizeof(out->source),"%s",f[2]);
 return 1;
}
int mz_lock_format_line(const MzCoverLock *lock, char *out, size_t cap){
 if(!lock||!out||lock->system<0||lock->system>8||!lock->key[0])
  return -1;
 int n=snprintf(out,cap,"%d\t%s\t%s\n",lock->system,lock->key,
                lock->source[0]?lock->source:"manual");
 return n>0&&(size_t)n<cap?n:-1;
}
int mz_lock_contains(const MzCoverLock *locks, int n,
                     int system, const char *key){
 if(!locks||!key)return 0;
 for(int i=0;i<n;i++)
  if(locks[i].system==system&&!strcasecmp(locks[i].key,key))return 1;
 return 0;
}
