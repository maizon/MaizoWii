/* RD-11/HB-05 update core. SEM ASSINATURA: hash pinning over an
 * HTTPS-fetched manifest only; see include/update_core.h for the
 * exact trust model. No network, no execution of installed files. */
#include "update_core.h"
#include "download_guard.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

static int fail(char *error,size_t cap,const char *msg){
 if(error&&cap)snprintf(error,cap,"%s",msg);
 return 0;
}
int maizo_update_parse_version(const char *text,unsigned ver[3]){
 if(!text||!ver)return 0;
 const char *p=text;
 for(int i=0;i<3;i++){
  if(*p<'0'||*p>'9')return 0;
  unsigned long long acc=0;
  int digits=0;
  while(*p>='0'&&*p<='9'){
   acc=acc*10+(unsigned)(*p-'0');
   if(acc>99999)return 0;
   p++;digits++;
  }
  if(!digits||digits>5)return 0;
  ver[i]=(unsigned)acc;
  if(i<2){if(*p!='.')return 0;p++;}
 }
 return *p==0;
}
int maizo_update_version_cmp(const unsigned a[3],const unsigned b[3]){
 for(int i=0;i<3;i++){
  if(a[i]!=b[i])return a[i]>b[i]?1:-1;
 }
 return 0;
}
static int target_ok(const char *s){
 size_t n=strlen(s);
 if(!n||n>=48)return 0;
 if(!((s[0]>='a'&&s[0]<='z')||(s[0]>='0'&&s[0]<='9')))return 0;
 for(size_t i=1;i<n;i++){
  char c=s[i];
  if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return 0;
 }
 return 1;
}
static int sha_ok(const char *s){
 if(strlen(s)!=64)return 0;
 for(int i=0;i<64;i++){
  char c=s[i];
  if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return 0;
 }
 return 1;
}
int maizo_update_parse_manifest(const char *text,size_t len,
                                MaizoUpdateManifest *out,
                                char *error,size_t error_cap){
 if(!text||!out||!len||len>MAIZO_UPDATE_MAX_MANIFEST)
  return fail(error,error_cap,"manifesto vazio ou grande demais");
 if(memchr(text,0,len))
  return fail(error,error_cap,"manifesto com byte NUL");
 memset(out,0,sizeof(*out));
 unsigned seen=0; /* bit per required field */
 size_t pos=0;
 while(pos<len){
  size_t eol=pos;
  while(eol<len&&text[eol]!='\n')eol++;
  size_t n=eol-pos;
  if(n&&text[pos+n-1]=='\r')n--;
  if(n>1200)return fail(error,error_cap,"linha do manifesto longa demais");
  char line[1201];
  memcpy(line,text+pos,n);line[n]=0;
  pos=eol+1;
  if(!n||line[0]=='#')continue;
  char *eq=strchr(line,'=');
  if(!eq||eq==line)return fail(error,error_cap,"linha sem chave=valor");
  *eq=0;
  const char *key=line,*value=eq+1;
  if(!*value)return fail(error,error_cap,"valor vazio no manifesto");
  for(const char *p=value;*p;p++)
   if((unsigned char)*p<=32||(unsigned char)*p==127)
    return fail(error,error_cap,"espaco/controle em valor do manifesto");
  int field;
  if(!strcmp(key,"maizo-update"))field=0;
  else if(!strcmp(key,"target"))field=1;
  else if(!strcmp(key,"channel"))field=2;
  else if(!strcmp(key,"version"))field=3;
  else if(!strcmp(key,"url"))field=4;
  else if(!strcmp(key,"size"))field=5;
  else if(!strcmp(key,"sha256"))field=6;
  else return fail(error,error_cap,"chave desconhecida no manifesto");
  if(seen&(1u<<field))
   return fail(error,error_cap,"chave duplicada no manifesto");
  seen|=1u<<field;
  switch(field){
  case 0:
   if(strcmp(value,"1"))
    return fail(error,error_cap,"formato de manifesto nao suportado");
   break;
  case 1:
   if(!target_ok(value))return fail(error,error_cap,"target invalido");
   snprintf(out->target,sizeof(out->target),"%s",value);
   break;
  case 2:
   if(!strcmp(value,"stable"))out->channel=MAIZO_CHANNEL_STABLE;
   else if(!strcmp(value,"test"))out->channel=MAIZO_CHANNEL_TEST;
   else return fail(error,error_cap,"canal desconhecido");
   break;
  case 3:
   if(strlen(value)>=sizeof(out->version)||
      !maizo_update_parse_version(value,out->ver))
    return fail(error,error_cap,"versao invalida");
   snprintf(out->version,sizeof(out->version),"%s",value);
   break;
  case 4:
   if(strlen(value)>=sizeof(out->url)||
      !maizo_dl_url_ok(value,maizo_dl_update_policy()))
    return fail(error,error_cap,"url fora da politica HTTPS/host");
   snprintf(out->url,sizeof(out->url),"%s",value);
   break;
  case 5: {
   unsigned long long acc=0;
   for(const char *p=value;*p;p++){
    if(*p<'0'||*p>'9')return fail(error,error_cap,"size invalido");
    acc=acc*10+(unsigned)(*p-'0');
    if(acc>maizo_dl_update_policy()->max_bytes)
     return fail(error,error_cap,"size acima do limite");
   }
   if(acc<MAIZO_UPDATE_MIN_SIZE)
    return fail(error,error_cap,"size pequeno demais");
   out->size=acc;
   break;
  }
  case 6:
   if(!sha_ok(value))return fail(error,error_cap,"sha256 invalido");
   for(int i=0;i<64;i++){
    char c=value[i];
    out->sha256[i]=(c>='A'&&c<='F')?(char)(c-'A'+'a'):c;
   }
   out->sha256[64]=0;
   break;
  }
 }
 if(seen!=0x7fu)return fail(error,error_cap,"manifesto incompleto");
 return 1;
}
int maizo_update_decide(const MaizoUpdateManifest *manifest,
                        const char *current_version,int user_channel){
 if(!manifest||!current_version)return MAIZO_UPDATE_REJECT;
 if(user_channel!=MAIZO_CHANNEL_STABLE&&user_channel!=MAIZO_CHANNEL_TEST)
  return MAIZO_UPDATE_REJECT;
 if(user_channel==MAIZO_CHANNEL_STABLE&&
    manifest->channel!=MAIZO_CHANNEL_STABLE)
  return MAIZO_UPDATE_REJECT;
 unsigned current[3];
 if(!maizo_update_parse_version(current_version,current))
  return MAIZO_UPDATE_REJECT;
 int cmp=maizo_update_version_cmp(manifest->ver,current);
 if(cmp>0)return MAIZO_UPDATE_AVAILABLE;
 if(cmp==0)return MAIZO_UPDATE_UP_TO_DATE;
 return MAIZO_UPDATE_REJECT; /* downgrade: use rollback, not update */
}
int maizo_update_verify_bytes(const MaizoUpdateManifest *manifest,
                              const void *data,size_t len){
 if(!manifest||!data)return 0;
 if((unsigned long long)len!=manifest->size)return 0;
 char hex[65];
 return maizo_sha256_hex(data,len,hex)&&!strcmp(hex,manifest->sha256);
}
int maizo_update_verify_file(const MaizoUpdateManifest *manifest,
                             const char *path,
                             char *error,size_t error_cap){
 if(!manifest||!path)return fail(error,error_cap,"arquivo ausente");
 FILE *f=fopen(path,"rb");
 if(!f)return fail(error,error_cap,"nao abriu arquivo baixado");
 MaizoSha256 ctx;
 maizo_sha256_init(&ctx);
 unsigned char buf[8192];
 unsigned long long total=0;
 size_t got;
 while((got=fread(buf,1,sizeof(buf),f))>0){
  total+=got;
  if(total>manifest->size){fclose(f);
   return fail(error,error_cap,"arquivo maior que o manifesto");}
  maizo_sha256_update(&ctx,buf,got);
 }
 int bad=ferror(f);
 fclose(f);
 if(bad)return fail(error,error_cap,"falha de leitura do arquivo");
 if(total!=manifest->size)
  return fail(error,error_cap,"tamanho difere do manifesto");
 unsigned char digest[32];
 maizo_sha256_final(&ctx,digest);
 static const char hexd[]="0123456789abcdef";
 char hex[65];
 for(int i=0;i<32;i++){
  hex[i*2]=hexd[digest[i]>>4];hex[i*2+1]=hexd[digest[i]&15];
 }
 hex[64]=0;
 if(strcmp(hex,manifest->sha256))
  return fail(error,error_cap,"sha256 difere do manifesto");
 return 1;
}
static int derived_path(const char *target,const char *suffix,
                        char *out,size_t cap){
 if(!target||!out)return 0;
 int n=snprintf(out,cap,"%s%s",target,suffix);
 return n>0&&(size_t)n<cap;
}
int maizo_update_backup_path(const char *target,char *out,size_t cap){
 return derived_path(target,".maizo-bak",out,cap);
}
static int same_directory(const char *a,const char *b){
 const char *sa=strrchr(a,'/'),*sb=strrchr(b,'/');
 if(!sa||!sb)return sa==sb;
 size_t na=(size_t)(sa-a),nb=(size_t)(sb-b);
 return na==nb&&!strncmp(a,b,na);
}
static int target_path_ok(const char *target){
 if(!target||!target[0])return 0;
 size_t n=strlen(target);
 if(n<5||strcasecmp(target+n-4,".dol"))return 0;
 for(size_t i=0;i<n;i++)
  if((unsigned char)target[i]<32)return 0;
 /* No ".." component in the install path. */
 const char *seg=target;
 for(size_t i=0;i<=n;i++){
  if(target[i]=='/'||target[i]==0){
   if(i-(size_t)(seg-target)==2&&seg[0]=='.'&&seg[1]=='.')return 0;
   seg=target+i+1;
  }
 }
 return 1;
}
int maizo_update_apply(const MaizoUpdateManifest *manifest,
                       const char *staged,const char *target,
                       char *error,size_t error_cap){
 if(!manifest||!staged||!target_path_ok(target))
  return fail(error,error_cap,"alvo de atualizacao invalido");
 if(!same_directory(staged,target))
  return fail(error,error_cap,"arquivo baixado fora da pasta do alvo");
 if(!strcmp(staged,target))
  return fail(error,error_cap,"arquivo baixado e o proprio alvo");
 /* Verify BEFORE touching anything: a bad download changes nothing. */
 if(!maizo_update_verify_file(manifest,staged,error,error_cap))return 0;
 char backup[560];
 if(!maizo_update_backup_path(target,backup,sizeof(backup)))
  return fail(error,error_cap,"caminho longo demais");
 FILE *probe=fopen(target,"rb");
 int target_exists=probe!=NULL;
 if(probe)fclose(probe);
 if(target_exists){
  remove(backup);
  if(rename(target,backup)!=0)
   return fail(error,error_cap,"nao guardou backup da versao atual");
 }
 if(rename(staged,target)!=0){
  if(target_exists)rename(backup,target); /* put the old one back */
  return fail(error,error_cap,"nao instalou a nova versao");
 }
 return 1;
}
int maizo_update_rollback(const char *target,char *error,size_t error_cap){
 if(!target_path_ok(target))
  return fail(error,error_cap,"alvo de rollback invalido");
 char backup[560],failed[560];
 if(!maizo_update_backup_path(target,backup,sizeof(backup))||
    !derived_path(target,".maizo-failed",failed,sizeof(failed)))
  return fail(error,error_cap,"caminho longo demais");
 FILE *probe=fopen(backup,"rb");
 if(!probe)return fail(error,error_cap,"sem backup para rollback");
 fclose(probe);
 probe=fopen(target,"rb");
 int target_exists=probe!=NULL;
 if(probe)fclose(probe);
 if(target_exists){
  remove(failed);
  if(rename(target,failed)!=0)
   return fail(error,error_cap,"nao preservou versao atual");
 }
 if(rename(backup,target)!=0){
  if(target_exists)rename(failed,target);
  return fail(error,error_cap,"rollback falhou");
 }
 return 1;
}
