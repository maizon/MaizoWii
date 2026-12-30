/* RD-04/RD-12 portable core. See include/net_trust.h. */
#include "net_trust.h"
#include <string.h>

static long days_from_civil(int y,unsigned m,unsigned d){
 y-=m<=2;
 long era=(y>=0?y:y-399)/400;
 unsigned yoe=(unsigned)(y-era*400);
 unsigned doy=(153u*(m+(m>2?-3:9))+2u)/5u+d-1u;
 unsigned doe=yoe*365u+yoe/4u-yoe/100u+doy;
 return era*146097L+(long)doe-719468L;
}
static long bundle_date_days(const char *buf,size_t len){
 static const char tag[]="Certificate data from Mozilla as of:";
 static const char *const months[]={"Jan","Feb","Mar","Apr","May","Jun",
                                    "Jul","Aug","Sep","Oct","Nov","Dec"};
 const char *end=buf+len;
 for(const char *p=buf;p+sizeof(tag)-1<=end;p++){
  if(memcmp(p,tag,sizeof(tag)-1))continue;
  p+=sizeof(tag)-1;
  /* " Tue Sep 24 03:12:04 2024 GMT" -- scan the next 40 bytes for a
   * month name, then read day and year as plain numbers. */
  const char *limit=p+40<end?p+40:end;
  int month=0;
  for(const char *q=p;q+3<=limit&&!month;q++)
   for(int i=0;i<12;i++)
    if(!memcmp(q,months[i],3)){month=i+1;p=q+3;break;}
  if(!month)return -1;
  int nums[2]={0,0},found=0;
  for(const char *q=p;q<limit&&found<2;q++){
   if(*q>='0'&&*q<='9'){
    int v=0;while(q<limit&&*q>='0'&&*q<='9')v=v*10+(*q++-'0');
    q--;
    if(found==0&&v>=1&&v<=31)nums[found++]=v;
    else if(found==1&&v>=2000&&v<=2100)nums[found++]=v;
   }
  }
  if(found<2)return -1;
  return days_from_civil(nums[1],(unsigned)month,(unsigned)nums[0]);
 }
 return -1;
}

static int b64_value(char c){
 if(c>='A'&&c<='Z')return c-'A';
 if(c>='a'&&c<='z')return c-'a'+26;
 if(c>='0'&&c<='9')return c-'0'+52;
 if(c=='+')return 62;
 if(c=='/')return 63;
 return -1;
}
/* Validate one base64 body [begin,end): strict alphabet/padding and a
 * DER SEQUENCE header whose declared length is the decoded length.
 * Only the first bytes are materialised; the rest is counted. */
static int der_body_ok(const char *begin,const char *end){
 unsigned char head[8];size_t decoded=0;
 unsigned acc=0;int acc_bits=0,padding=0;
 for(const char *p=begin;p<end;p++){
  char c=*p;
  if(c==' '||c=='\t'||c=='\r'||c=='\n')continue;
  if(c=='='){padding++;continue;}
  if(padding)return 0;                 /* data after padding */
  int v=b64_value(c);
  if(v<0)return 0;
  acc=((acc<<6)|(unsigned)v)&0x3fffu;acc_bits+=6;
  if(acc_bits>=8){
   acc_bits-=8;
   if(decoded<sizeof(head))head[decoded]=(unsigned char)(acc>>acc_bits);
   decoded++;
  }
 }
 if(padding>2)return 0;
 if(decoded<200||decoded>64u*1024u)return 0;
 if(head[0]!=0x30)return 0;             /* SEQUENCE */
 size_t declared,header;
 if(head[1]<0x80){declared=head[1];header=2;}
 else if(head[1]==0x81){declared=head[2];header=3;}
 else if(head[1]==0x82){declared=((size_t)head[2]<<8)|head[3];header=4;}
 else if(head[1]==0x83){
  declared=((size_t)head[2]<<16)|((size_t)head[3]<<8)|head[4];header=5;
 }else return 0;
 return header+declared==decoded;
}

int mz_ca_pem_validate(const char *buf,size_t len,MzCaReport *out){
 MzCaReport r;memset(&r,0,sizeof(r));
 r.bytes=(unsigned)len;r.bundle_days=-1;
 if(!buf||!len)r.error=MZ_CA_EMPTY;
 else if(len>MZ_CA_MAX_BYTES)r.error=MZ_CA_TOO_BIG;
 if(r.error){if(out)*out=r;
   return 0;}
 r.bundle_days=bundle_date_days(buf,len);
 static const char begin[]="-----BEGIN ";
 static const char cert[]="CERTIFICATE-----";
 static const char endmark[]="-----END CERTIFICATE-----";
 const char *p=buf,*limit=buf+len;
 while(p<limit){
  const char *hit=NULL;
  for(const char *q=p;q+sizeof(begin)-1<=limit;q++)
   if(!memcmp(q,begin,sizeof(begin)-1)){hit=q;break;}
  if(!hit)break;
  const char *kind=hit+sizeof(begin)-1;
  if(kind+sizeof(cert)-1>limit||memcmp(kind,cert,sizeof(cert)-1)){
   r.error=MZ_CA_FOREIGN_BLOCK;         /* PRIVATE KEY etc: refuse all */
   if(out)*out=r;
   return 0;
  }
  const char *body=kind+sizeof(cert)-1;
  const char *close=NULL;
  for(const char *q=body;q+sizeof(endmark)-1<=limit;q++)
   if(!memcmp(q,endmark,sizeof(endmark)-1)){close=q;break;}
  if(!close){r.error=MZ_CA_TRUNCATED;if(out)*out=r;
   return 0;}
  /* A nested BEGIN before END means the first block never closed. */
  for(const char *q=body;q+sizeof(begin)-1<=close;q++)
   if(!memcmp(q,begin,sizeof(begin)-1)){
    r.error=MZ_CA_TRUNCATED;if(out)*out=r;
   return 0;
   }
  if(!der_body_ok(body,close)){
   /* Distinguish garbage alphabet from a well-formed non-cert. */
   r.error=MZ_CA_BAD_DER;
   for(const char *q=body;q<close;q++){
    char c=*q;
    if(c==' '||c=='\t'||c=='\r'||c=='\n'||c=='=')continue;
    if(b64_value(c)<0){r.error=MZ_CA_BAD_BASE64;break;}
   }
   if(out)*out=r;
   return 0;
  }
  r.certs++;
  p=close+sizeof(endmark)-1;
 }
 if(!r.certs)r.error=MZ_CA_NO_CERT;
 else r.valid=1;
 if(out)*out=r;
 return r.valid;
}
int mz_ca_user_trusted(const MzCaReport *r){
 return r&&r->valid&&r->certs>=MZ_CA_MIN_CERTS_TRUST;
}
const char *mz_ca_error_text(int error){
 switch(error){
  case MZ_CA_OK:return "OK";
  case MZ_CA_EMPTY:return "CACERT VAZIO";
  case MZ_CA_TOO_BIG:return "CACERT GRANDE DEMAIS";
  case MZ_CA_NO_CERT:return "CACERT SEM CERTIFICADOS";
  case MZ_CA_TRUNCATED:return "CACERT TRUNCADO";
  case MZ_CA_BAD_BASE64:return "CACERT BASE64 INVALIDO";
  case MZ_CA_BAD_DER:return "CACERT CERTIFICADO INVALIDO";
  case MZ_CA_FOREIGN_BLOCK:return "CACERT COM BLOCO ESTRANHO";
  default:return "CACERT INVALIDO";
 }
}
int mz_ca_is_stale(long bundle_days,long now_days){
 if(bundle_days<0)return 1;
 if(bundle_days>now_days+31)return 1;   /* future-dated: clock or forgery */
 return now_days-bundle_days>MZ_CA_STALE_DAYS;
}

int mz_net_may_use_network(int offline_mode,int local_only){
 if(local_only)return 1;
 return !offline_mode;
}
const char *mz_net_privacy_text(void){
 return "PRIVACIDADE: BAIXAR CAPA ENVIA SO O ID6/TITULO DO JOGO AO "
        "GAMETDB, LIBRETRO OU GITHUB. MODO OFFLINE: NADA SAI DO WII; "
        "JOGOS E CAPAS LOCAIS FUNCIONAM SEM REDE.";
}
