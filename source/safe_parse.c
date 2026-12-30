/* ES-14 bounded parsers. See include/safe_parse.h. */
#include "safe_parse.h"
#include <string.h>
#include <strings.h>

/* ---------- meta.xml ---------- */
static const char *find_tag(const char *text,size_t len,const char *tag,
                            size_t *value_len){
 /* tag like "name"; searches <tag>...</tag> within text[0..len). */
 size_t tlen=strlen(tag);
 for(size_t i=0;i+2+tlen<=len;i++){
  if(text[i]!='<'||memcmp(text+i+1,tag,tlen)||text[i+1+tlen]!='>')
   continue;
  const char *value=text+i+2+tlen;
  size_t rest=len-(i+2+tlen);
  for(size_t j=0;j+3+tlen<=rest;j++){
   if(value[j]=='<'&&value[j+1]=='/'&&
      !memcmp(value+j+2,tag,tlen)&&value[j+2+tlen]=='>'){
    *value_len=j;
    return value;
   }
  }
  return NULL; /* open tag without close: malformed, do not guess */
 }
 return NULL;
}
static int decode_field(const char *value,size_t len,char *out,size_t cap){
 size_t o=0;
 while(len&&(*value==' '||*value=='\t'||*value=='\r'||*value=='\n')){
  value++;len--;
 }
 while(len&&(value[len-1]==' '||value[len-1]=='\t'||
             value[len-1]=='\r'||value[len-1]=='\n'))len--;
 if(!len||cap<2)return 0;
 for(size_t i=0;i<len;i++){
  unsigned char c=(unsigned char)value[i];
  if(c<32||c==127||c=='<')return 0;
  if(c=='&'){
   static const struct{const char *ent;char ch;} ents[]={
    {"amp;",'&'},{"lt;",'<'},{"gt;",'>'},{"quot;",'"'},{"apos;",'\''}};
   int matched=0;
   for(unsigned e=0;e<sizeof(ents)/sizeof(ents[0]);e++){
    size_t el=strlen(ents[e].ent);
    if(i+1+el<=len&&!memcmp(value+i+1,ents[e].ent,el)){
     c=(unsigned char)ents[e].ch;i+=el;matched=1;break;
    }
   }
   if(!matched)return 0;
  }
  if(o+1<cap)out[o++]=(char)c; /* truncate, never overflow */
 }
 out[o]=0;
 return o>0;
}
static void meta_field(const char *text,size_t len,const char *tag,
                       char *out,size_t cap){
 size_t vlen=0;
 const char *value=find_tag(text,len,tag,&vlen);
 out[0]=0;
 if(value)decode_field(value,vlen,out,cap);
}
int maizo_parse_meta_xml(const char *text,size_t len,MaizoMeta *out){
 if(!out)return 0;
 memset(out,0,sizeof(*out));
 if(!text||!len||len>1024u*1024u)return 0;
 if(memchr(text,0,len))return 0;
 meta_field(text,len,"name",out->name,sizeof(out->name));
 meta_field(text,len,"author",out->author,sizeof(out->author));
 if(!out->author[0])
  meta_field(text,len,"coder",out->author,sizeof(out->author));
 meta_field(text,len,"version",out->version,sizeof(out->version));
 meta_field(text,len,"short_description",out->short_description,
            sizeof(out->short_description));
 return out->name[0]!=0;
}

/* ---------- CUE ---------- */
int maizo_cue_track_name_ok(const char *name){
 if(!name||!name[0])return 0;
 size_t len=strlen(name);
 if(len>=512)return 0;
 if(name[0]=='/'||name[0]=='\\')return 0;
 if(len>=2&&name[1]==':')return 0; /* drive prefix */
 const char *seg=name;
 for(size_t i=0;i<=len;i++){
  unsigned char c=(unsigned char)name[i];
  if(c&&c<32)return 0;
  if(c=='/'||c=='\\'||c==0){
   size_t n=(size_t)(name+i-seg);
   if(!n)return 0; /* empty component: // or trailing slash */
   if(n==2&&seg[0]=='.'&&seg[1]=='.')return 0;
   if(n==1&&seg[0]=='.')return 0;
   seg=name+i+1;
  }
 }
 return 1;
}
int maizo_parse_cue_tracks(const char *text,size_t len,
                           char names[][128],int cap){
 if(!text||!names||cap<1||cap>64||len>1024u*1024u)return -1;
 if(len&&memchr(text,0,len))return -1;
 int count=0;
 size_t pos=0;
 while(pos<len){
  size_t line_end=pos;
  while(line_end<len&&text[line_end]!='\n')line_end++;
  size_t n=line_end-pos;
  if(n&&text[pos+n-1]=='\r')n--;
  if(n>1024)return -1;
  char line[1025];
  memcpy(line,text+pos,n);line[n]=0;
  pos=line_end+1;
  char *p=line;
  while(*p==' '||*p=='\t')p++;
  if(strncasecmp(p,"FILE",4)||(p[4]!=' '&&p[4]!='\t'))continue;
  p+=4;while(*p==' '||*p=='\t')p++;
  char name[128];size_t used=0;
  int quoted=*p=='"';
  if(quoted)p++;
  while(*p){
   if(quoted?*p=='"':(*p==' '||*p=='\t'))break;
   if(used+1>=sizeof(name))return -1;
   name[used++]=*p=='\\'?'/':*p;
   p++;
  }
  name[used]=0;
  if(quoted&&*p!='"')return -1;
  if(!maizo_cue_track_name_ok(name))return -1;
  if(count>=cap)return -1;
  memcpy(names[count],name,used+1);
  count++;
 }
 return count?count:-1;
}

/* ---------- key=value ---------- */
void maizo_kv_init(MaizoKvIter *it,const char *text,size_t len){
 if(!it)return;
 it->p=text;it->end=text?text+len:text;it->errors=0;
 if(!text)it->p=it->end=NULL;
}
int maizo_kv_next(MaizoKvIter *it,char *key,size_t key_cap,unsigned *value){
 if(!it||!key||key_cap<2||!value)return 0;
 while(it->p&&it->p<it->end){
  const char *line=it->p;
  const char *eol=line;
  while(eol<it->end&&*eol!='\n')eol++;
  it->p=eol<it->end?eol+1:eol;
  size_t n=(size_t)(eol-line);
  if(n&&line[n-1]=='\r')n--;
  if(n>512){it->errors++;continue;}
  char buf[513];
  memcpy(buf,line,n);buf[n]=0;
  char *p=buf;
  while(*p==' '||*p=='\t')p++;
  if(!*p||*p=='#'||*p==';')continue;
  char *eq=strchr(p,'=');
  if(!eq||eq==p){it->errors++;continue;}
  *eq=0;
  /* Trim trailing space on the key; key charset is [A-Za-z0-9_]. */
  char *kend=eq;
  while(kend>p&&(kend[-1]==' '||kend[-1]=='\t'))*--kend=0;
  int key_ok=(size_t)(kend-p)<key_cap;
  for(char *q=p;*q&&key_ok;q++){
   char c=*q;
   if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||
        (c>='0'&&c<='9')||c=='_'))key_ok=0;
  }
  if(!key_ok){it->errors++;continue;}
  char *v=eq+1;
  while(*v==' '||*v=='\t')v++;
  if(!*v){it->errors++;continue;}
  unsigned long long acc=0;
  int digits=0;
  while(*v>='0'&&*v<='9'){
   acc=acc*10+(unsigned)(*v-'0');
   if(acc>0xFFFFFFFFull){acc=0x100000000ull;break;}
   v++;digits++;
  }
  while(*v==' '||*v=='\t')v++;
  if(!digits||*v||acc>0xFFFFFFFFull){it->errors++;continue;}
  memcpy(key,p,(size_t)(kend-p)+1);
  *value=(unsigned)acc;
  return 1;
 }
 return 0;
}
