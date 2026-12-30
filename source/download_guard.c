/* RD-10 download guard. See include/download_guard.h. */
#include "download_guard.h"
#include <stdint.h>
#include <string.h>
#include <strings.h>

static const char *const cover_hosts[]={
 "art.gametdb.com","thumbnails.libretro.com","raw.githubusercontent.com"};
static const MaizoDlPolicy cover_policy={
 cover_hosts,3,3u*1024u*1024u,3};
static const char *const update_hosts[]={
 "github.com","objects.githubusercontent.com",
 "release-assets.githubusercontent.com","raw.githubusercontent.com"};
static const MaizoDlPolicy update_policy={
 update_hosts,4,64u*1024u*1024u,3};
const MaizoDlPolicy *maizo_dl_cover_policy(void){return &cover_policy;}
const MaizoDlPolicy *maizo_dl_update_policy(void){return &update_policy;}

static int hexval(char c){
 if(c>='0'&&c<='9')return c-'0';
 if(c>='a'&&c<='f')return c-'a'+10;
 if(c>='A'&&c<='F')return c-'A'+10;
 return -1;
}
/* One path segment, percent-decoded for the traversal check only. */
static int segment_ok(const char *s,size_t n){
 if(n==2&&s[0]=='.'&&s[1]=='.')return 0;
 /* %2e%2e, .%2e, %2e. and friends */
 char dec[8];size_t d=0;
 for(size_t i=0;i<n&&d<sizeof(dec);i++){
  if(s[i]=='%'&&i+2<n&&hexval(s[i+1])>=0&&hexval(s[i+2])>=0){
   dec[d++]=(char)(hexval(s[i+1])*16+hexval(s[i+2]));i+=2;
  }else dec[d++]=s[i];
 }
 if(d==2&&dec[0]=='.'&&dec[1]=='.')return 0;
 return 1;
}
int maizo_dl_url_ok(const char *url,const MaizoDlPolicy *policy){
 if(!url||!policy||!policy->hosts||!policy->host_count)return 0;
 size_t len=strlen(url);
 if(len<16||len>1024)return 0;
 for(size_t i=0;i<len;i++){
  unsigned char c=(unsigned char)url[i];
  if(c<=32||c==127||c=='\\'||c=='#'||c=='"'||c=='<'||c=='>')return 0;
 }
 if(strncasecmp(url,"https://",8))return 0;
 const char *host=url+8;
 const char *slash=strchr(host,'/');
 if(!slash||slash==host||!slash[1])return 0; /* need a real path */
 if(memchr(host,'@',(size_t)(slash-host)))return 0; /* no userinfo */
 /* Optional :443 only. */
 const char *colon=memchr(host,':',(size_t)(slash-host));
 size_t host_len=colon?(size_t)(colon-host):(size_t)(slash-host);
 if(colon){
  if((size_t)(slash-colon)!=4||strncmp(colon,":443",4))return 0;
 }
 if(!host_len||host[host_len-1]=='.'||host[0]=='.')return 0;
 int allowed=0;
 for(unsigned i=0;i<policy->host_count;i++){
  const char *h=policy->hosts[i];
  if(strlen(h)==host_len&&!strncasecmp(host,h,host_len))allowed=1;
 }
 if(!allowed)return 0;
 /* Path (query allowed, fragment already rejected): no traversal. */
 const char *p=slash;
 while(*p&&*p!='?'){
  const char *seg=p+1;
  const char *end=seg;
  while(*end&&*end!='/'&&*end!='?')end++;
  if(!segment_ok(seg,(size_t)(end-seg)))return 0;
  p=end;
 }
 return 1;
}
int maizo_dl_redirect_ok(const char *from,const char *to,unsigned hop,
                         const MaizoDlPolicy *policy){
 if(!policy||hop<1||hop>policy->max_redirects)return 0;
 return maizo_dl_url_ok(from,policy)&&maizo_dl_url_ok(to,policy);
}
void maizo_dl_budget_init(MaizoDlBudget *budget,size_t limit){
 if(!budget)return;
 budget->limit=limit;budget->total=0;budget->failed=limit==0;
}
int maizo_dl_budget_feed(MaizoDlBudget *budget,size_t chunk){
 if(!budget||budget->failed)return 0;
 if(chunk>budget->limit-budget->total){budget->failed=1;return 0;}
 budget->total+=chunk;
 return 1;
}
int maizo_dl_content_length_ok(long long length,size_t limit){
 if(length<0)return 1;
 return length>0&&(unsigned long long)length<=(unsigned long long)limit;
}
static uint32_t be32(const unsigned char *p){
 return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|
        ((uint32_t)p[2]<<8)|(uint32_t)p[3];
}
static uint32_t crc32_png(const unsigned char *p,size_t n){
 uint32_t crc=0xFFFFFFFFu;
 for(size_t i=0;i<n;i++){
  crc^=p[i];
  for(int k=0;k<8;k++)crc=(crc>>1)^(0xEDB88320u&(0u-(crc&1u)));
 }
 return crc^0xFFFFFFFFu;
}
int maizo_dl_png_ok(const unsigned char *data,size_t len,
                    unsigned *width,unsigned *height){
 static const unsigned char sig[8]={0x89,'P','N','G',13,10,26,10};
 if(!data||len<8+25+12)return 0;
 if(memcmp(data,sig,8))return 0;
 size_t off=8;
 int seen_ihdr=0,seen_idat=0,seen_iend=0;
 unsigned w=0,h=0;
 while(off<len){
  if(len-off<12)return 0;
  uint32_t clen=be32(data+off);
  const unsigned char *type=data+off+4;
  for(int i=0;i<4;i++)
   if(!((type[i]>='A'&&type[i]<='Z')||(type[i]>='a'&&type[i]<='z')))
    return 0;
  if((uint64_t)clen>(uint64_t)(len-off-12))return 0;
  const unsigned char *body=type+4;
  if(crc32_png(type,(size_t)clen+4)!=be32(body+clen))return 0;
  if(!seen_ihdr){
   if(memcmp(type,"IHDR",4)||clen!=13)return 0;
   w=be32(body);h=be32(body+4);
   unsigned depth=body[8],color=body[9];
   if(!w||!h||w>2048||h>2048||(uint64_t)w*h>1024u*1024u)return 0;
   if(body[10]||body[11]||body[12]>1)return 0;
   int depth_ok=depth==1||depth==2||depth==4||depth==8||depth==16;
   if(!depth_ok)return 0;
   if(color==0){/* gray: any depth */}
   else if(color==2||color==4||color==6){if(depth!=8&&depth!=16)return 0;}
   else if(color==3){if(depth==16)return 0;}
   else return 0;
   seen_ihdr=1;
  }else if(!memcmp(type,"IHDR",4))return 0;
  else if(!memcmp(type,"IDAT",4))seen_idat=1;
  else if(!memcmp(type,"IEND",4)){
   if(clen!=0)return 0;
   seen_iend=1;
   off+=12+(size_t)clen;
   break;
  }
  off+=12+(size_t)clen;
 }
 if(!seen_ihdr||!seen_idat||!seen_iend||off!=len)return 0;
 if(width)*width=w;
 if(height)*height=h;
 return 1;
}
