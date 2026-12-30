/* WI-04 GXGameSettings.cfg merge. See include/wii_game_options.h.
 * Preservation rule: lines and fields this code does not own are
 * copied byte for byte; only masked fields of the target game's
 * last line are rewritten (or appended to that line / a new line). */
#include "wii_game_options.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static const struct {const char *key;int max;} fields[6]={
 {"video",7},{"language",10},{"ocarina",1},
 {"returnTo",1},{"aspectratio",2},{"deflicker",5}
};
static int opt_value(const MzWiiOpts *o,int i){
 switch(i){
 case 0:return o->video;case 1:return o->language;
 case 2:return o->ocarina;case 3:return o->return_to;
 case 4:return o->aspect;default:return o->deflicker;
 }
}
int mz_wii_opts_validate(const MzWiiOpts *opts,unsigned mask){
 if(!opts||mask&~MZ_WII_OPT_ALL)return 0;
 for(int i=0;i<6;i++){
  if(!(mask&(1u<<i)))continue;
  int v=opt_value(opts,i);
  if(i==3){if(v<0||v>1)return 0;} /* returnTo: no INHERIT */
  else if(v<-1||v>fields[i].max)return 0;
 }
 return 1;
}
void mz_wii_opts_encode(const MzWiiOpts *opts,unsigned mask,
                        unsigned enc[6]){
 for(int i=0;i<6;i++)
  enc[i]=(opts&&(mask&(1u<<i))&&opt_value(opts,i)>=0)?
         (unsigned)opt_value(opts,i)+1u:0u;
}
void mz_wii_opts_decode(const unsigned enc[6],unsigned mask,
                        MzWiiOpts *opts){
 int v[6];
 for(int i=0;i<6;i++)
  v[i]=(enc[i]&&(mask&(1u<<i)))?(int)enc[i]-1:-1;
 opts->video=v[0];opts->language=v[1];opts->ocarina=v[2];
 opts->return_to=v[3];opts->aspect=v[4];opts->deflicker=v[5];
}
unsigned mz_wii_opts_effective_mask(const unsigned enc[6],
                                    unsigned profile_mask){
 unsigned mask=profile_mask&MZ_WII_OPT_ALL;
 for(int i=0;i<6;i++)if(enc[i])mask|=1u<<i;
 /* returnTo has no INHERIT value in the loader: encoded inherit
  * never writes, so a value set in the GX menu itself stands. */
 if(!enc[3])mask&=~MZ_WII_OPT_RETURN;
 return mask;
}
static int id6_ok(const char *id){
 if(!id||strlen(id)!=6)return 0;
 for(int i=0;i<6;i++)if(!isalnum((unsigned char)id[i]))return 0;
 return 1;
}
/* Loader ValidVersion: first "USB Loader GX R<rev>" anywhere in the
 * file decides; rev must be >= 1031 (VALID_CONFIG_REV). */
static int valid_version(const char *in,size_t len){
 static const char tag[]="USB Loader GX R";
 size_t taglen=sizeof(tag)-1;
 for(size_t i=0;i+taglen<=len;i++){
  if(memcmp(in+i,tag,taglen))continue;
  long rev=0;size_t j=i+taglen;int digits=0;
  while(j<len&&isdigit((unsigned char)in[j])){
   rev=rev*10+(in[j]-'0');j++;digits++;
   if(rev>1000000)break;
  }
  return digits&&rev>=1031;
 }
 return 0;
}
/* A game line as the loader's ParseLine sees it: "game:<ID> = ..."
 * (ReadGameID + first '='). Returns 1 and the ID span when the line
 * [start,end) (without newline) is a game line. */
static int game_line_id(const char *line,size_t len,char id[7]){
 size_t i=0;
 while(i<len&&(line[i]==' '||line[i]=='\t'))i++;
 if(len-i<11||strncasecmp(line+i,"game:",5))return 0;
 i+=5;
 size_t start=i;
 while(i<len&&line[i]!=' '&&line[i]!='\t'&&line[i]!='=')i++;
 size_t n=i-start;
 if(n!=6&&n!=4)return 0;
 memcpy(id,line+start,n);id[n]=0;
 return 1;
}
typedef struct {char *out;size_t cap,len;int overflow;} Sink;
static void sink_put(Sink *s,const char *data,size_t n){
 if(s->overflow)return;
 if(n>s->cap-s->len){s->overflow=1;return;}
 memcpy(s->out+s->len,data,n);s->len+=n;
}
static void sink_str(Sink *s,const char *data){
 sink_put(s,data,strlen(data));
}
/* Rewrite one game line: masked fields get new values in place,
 * unmasked/unknown fields keep their exact "key:value;" text,
 * masked fields absent from the line are appended before EOL. */
static void rewrite_line(Sink *s,const char *line,size_t len,
                         const MzWiiOpts *opts,unsigned mask){
 /* find '=' separating id from fields */
 size_t eq=0;
 while(eq<len&&line[eq]!='=')eq++;
 if(eq>=len){sink_put(s,line,len);return;}
 sink_put(s,line,eq+1);
 unsigned done=0;
 size_t i=eq+1;
 while(i<len){
  /* one field: up to ';' inclusive (or rest of line) */
  size_t j=i;
  while(j<len&&line[j]!=';')j++;
  size_t field_end=j<len?j+1:j;
  /* key span inside the field */
  size_t k=i;
  while(k<j&&(line[k]==' '||line[k]=='\t'))k++;
  size_t colon=k;
  while(colon<j&&line[colon]!=':')colon++;
  int replaced=0;
  if(colon<j){
   size_t klen=colon-k;
   while(klen&&(line[k+klen-1]==' '||line[k+klen-1]=='\t'))klen--;
   for(int f=0;f<6;f++){
    if(!(mask&(1u<<f))||done&(1u<<f))continue;
    if(strlen(fields[f].key)!=klen||
       strncasecmp(line+k,fields[f].key,klen))continue;
    char buf[64];
    int n=snprintf(buf,sizeof(buf)," %s:%d;",
                   fields[f].key,opt_value(opts,f));
    if(n>0)sink_put(s,buf,(size_t)n);
    done|=1u<<f;replaced=1;break;
   }
  }
  if(!replaced)sink_put(s,line+i,field_end-i);
  i=field_end;
 }
 for(int f=0;f<6;f++){
  if(!(mask&(1u<<f))||done&(1u<<f))continue;
  char buf[64];
  int n=snprintf(buf,sizeof(buf)," %s:%d;",
                 fields[f].key,opt_value(opts,f));
  if(n>0)sink_put(s,buf,(size_t)n);
 }
}
int mz_gx_game_settings_merge(const char *in,size_t in_len,
                              const char *id6,const MzWiiOpts *opts,
                              unsigned mask,char *out,size_t cap,
                              size_t *out_len){
 if(!out||!cap||!out_len||(in_len&&!in))return MZ_GX_BAD_INPUT;
 *out_len=0;
 if(!id6_ok(id6))return MZ_GX_BAD_ID;
 if(mask&&!mz_wii_opts_validate(opts,mask))return MZ_GX_BAD_OPTS;
 if(!mask){
  if(in_len>cap)return MZ_GX_NO_SPACE;
  if(in_len)memcpy(out,in,in_len);
  *out_len=in_len;return MZ_GX_OK;
 }
 int creating=in_len==0;
 if(!creating&&!valid_version(in,in_len))return MZ_GX_NO_VERSION;
 /* locate the LAST line for this game (loader: last duplicate wins) */
 size_t target_start=(size_t)-1,target_end=0;
 for(size_t pos=0;pos<in_len;){
  size_t eol=pos;
  while(eol<in_len&&in[eol]!='\n')eol++;
  size_t line_len=eol-pos;
  if(line_len&&in[pos+line_len-1]=='\r')line_len--;
  char id[7];
  if(game_line_id(in+pos,line_len,id)&&!strcasecmp(id,id6)){
   target_start=pos;target_end=pos+line_len;
  }
  pos=eol<in_len?eol+1:eol;
 }
 Sink s={out,cap,0,0};
 if(creating){
  /* version.txt of the vendored loader; >= VALID_CONFIG_REV 1031 */
  sink_str(&s,"# USB Loader GX R1283 - Individual game settings file\n"
              "# note: this file is automatically generated\n"
              "# Num Games: 1\n");
 }
 if(target_start==(size_t)-1){
  sink_put(&s,in,in_len);
  if(in_len&&in[in_len-1]!='\n')sink_str(&s,"\n");
  char head[32];
  int n=snprintf(head,sizeof(head),"game:%s =",id6);
  if(n>0)sink_put(&s,head,(size_t)n);
  for(int f=0;f<6;f++){
   if(!(mask&(1u<<f)))continue;
   char buf[64];
   n=snprintf(buf,sizeof(buf)," %s:%d;",
              fields[f].key,opt_value(opts,f));
   if(n>0)sink_put(&s,buf,(size_t)n);
  }
  sink_str(&s,"\n");
 }else{
  sink_put(&s,in,target_start);
  rewrite_line(&s,in+target_start,target_end-target_start,opts,mask);
  sink_put(&s,in+target_end,in_len-target_end);
 }
 if(s.overflow)return MZ_GX_NO_SPACE;
 *out_len=s.len;
 return MZ_GX_OK;
}
