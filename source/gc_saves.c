/* GC-05 emulated memory-card save management.
 * See include/gc_saves.h for the safety contract. */
#include "gc_saves.h"
#include "sha256.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static int alnum4(const char *s){
 for(int i=0;i<4;i++)if(!isalnum((unsigned char)s[i]))return 0;
 return 1;
}
int mz_gc_save_classify(const char *filename,MzGcSaveInfo *info){
 if(!filename||!info)return 0;
 memset(info,0,sizeof(*info));
 if(strchr(filename,'/')||strchr(filename,'\\')||
    strchr(filename,':'))return 0;
 size_t n=strlen(filename);
 if(n<5||strcasecmp(filename+n-4,".raw"))return 0;
 size_t base=n-4;
 if(base==6&&!strncasecmp(filename,"ninmem",6)){
  info->kind=MZ_GC_SAVE_MULTI;return 1;
 }
 if(base==7&&!strncasecmp(filename,"ninmem",6)&&
    (filename[6]=='j'||filename[6]=='J')){
  info->kind=MZ_GC_SAVE_MULTI;info->japan=1;return 1;
 }
 if(base==7&&!strncasecmp(filename,"ninmem",6)&&
    (filename[6]=='b'||filename[6]=='B')){
  info->kind=MZ_GC_SAVE_MULTI;info->slot=1;return 1;
 }
 if(base==8&&!strncasecmp(filename,"ninmem",6)&&
    (filename[6]=='j'||filename[6]=='J')&&
    (filename[7]=='b'||filename[7]=='B')){
  info->kind=MZ_GC_SAVE_MULTI;info->japan=1;info->slot=1;return 1;
 }
 if(base==4&&alnum4(filename)){
  info->kind=MZ_GC_SAVE_PER_GAME;
  memcpy(info->game_id,filename,4);info->game_id[4]=0;
  return 1;
 }
 if(base==6&&alnum4(filename)&&filename[4]=='_'&&
    (filename[5]=='B'||filename[5]=='b')){
  info->kind=MZ_GC_SAVE_PER_GAME;info->slot=1;
  memcpy(info->game_id,filename,4);info->game_id[4]=0;
  return 1;
 }
 return 0;
}
int mz_gc_save_name(const char *id6,int multi,char *out,size_t cap){
 if(!id6||strlen(id6)!=6||!alnum4(id6)||!out||cap<16)return 0;
 int n;
 if(multi){
  int jp=id6[3]=='J'||id6[3]=='K';
  n=snprintf(out,cap,"ninmem%s.raw",jp?"j":"");
 }else n=snprintf(out,cap,"%.4s.raw",id6);
 return n>0&&(size_t)n<cap;
}
int mz_gc_card_size_ok(unsigned long long size){
 for(int x=0;x<=5;x++)
  if(size==(1ull<<(x+19)))return 1;
 return 0;
}
unsigned mz_gc_card_blocks(unsigned long long size){
 for(int x=0;x<=5;x++)
  if(size==(1ull<<(x+19)))return (unsigned)((1<<(x+6))-5);
 return 0;
}
static unsigned be16(const unsigned char *p){
 return ((unsigned)p[0]<<8)|p[1];
}
int mz_gc_card_validate(const unsigned char *header,size_t header_len,
                        unsigned long long file_size,
                        MzGcCardReport *report){
 MzGcCardReport local;
 if(!report)report=&local;
 memset(report,0,sizeof(*report));
 if(!mz_gc_card_size_ok(file_size)){
  report->error=MZ_GC_CARD_BAD_SIZE;return 0;
 }
 report->blocks=mz_gc_card_blocks(file_size);
 if(!header||header_len<0x200){
  report->error=MZ_GC_CARD_TRUNCATED;return 0;
 }
 report->size_mbit=be16(header+0x22);
 report->encoding=be16(header+0x24);
 if(report->encoding>1){
  report->error=MZ_GC_CARD_BAD_ENCODING;return 0;
 }
 /* header->size = MEM_CARD_SIZE(x)>>17, i.e. file_size>>17 Mbits */
 if(report->size_mbit!=(unsigned)(file_size>>17)){
  report->error=MZ_GC_CARD_SIZE_MISMATCH;return 0;
 }
 /* MemCard.c doChecksum over the first 0x1FC bytes, BE u16 words */
 unsigned c1=0,c2=0;
 for(size_t i=0;i<0x1FC;i+=2){
  unsigned w=be16(header+i);
  c1=(c1+w)&0xffffu;
  c2=(c2+(w^0xffffu))&0xffffu;
 }
 if(c1==0xffffu)c1=0;
 if(c2==0xffffu)c2=0;
 if(c1!=be16(header+0x1FC)||c2!=be16(header+0x1FE)){
  report->error=MZ_GC_CARD_BAD_CHECKSUM;return 0;
 }
 report->error=MZ_GC_CARD_OK;
 return 1;
}
int mz_gc_file_sha256(const char *path,char hash_out[65],
                      unsigned long long *size_out){
 if(!path||!hash_out)return 0;
 FILE *f=fopen(path,"rb");
 if(!f)return 0;
 MaizoSha256 ctx;maizo_sha256_init(&ctx);
 unsigned char buf[16384];size_t n;
 unsigned long long total=0;
 while((n=fread(buf,1,sizeof(buf),f))>0){
  maizo_sha256_update(&ctx,buf,n);total+=n;
 }
 int bad=ferror(f);fclose(f);
 if(bad)return 0;
 unsigned char digest[32];
 maizo_sha256_final(&ctx,digest);
 static const char hex[]="0123456789abcdef";
 for(int i=0;i<32;i++){
  hash_out[i*2]=hex[digest[i]>>4];
  hash_out[i*2+1]=hex[digest[i]&15];
 }
 hash_out[64]=0;
 if(size_out)*size_out=total;
 return 1;
}
static int hash_ok(const char *h){
 if(!h||strlen(h)!=64)return 0;
 for(int i=0;i<64;i++)
  if(!((h[i]>='0'&&h[i]<='9')||(h[i]>='a'&&h[i]<='f')))return 0;
 return 1;
}
int mz_gc_backup_name(const char *save_name,unsigned seq,
                      char *out,size_t cap){
 MzGcSaveInfo info;
 if(!seq||!out||!mz_gc_save_classify(save_name,&info))return 0;
 int n=snprintf(out,cap,"%s.%u.bak",save_name,seq);
 return n>0&&(size_t)n<cap;
}
int mz_gc_manifest_format(const char *name,unsigned seq,
                          unsigned long long size,const char *hash,
                          char *out,size_t cap){
 MzGcSaveInfo info;
 if(!out||!seq||!hash_ok(hash)||
    !mz_gc_save_classify(name,&info))return 0;
 int n=snprintf(out,cap,"%s\t%u\t%llu\t%s\n",name,seq,size,hash);
 return n>0&&(size_t)n<cap?n:0;
}
int mz_gc_manifest_parse(const char *line,char *name,size_t name_cap,
                         unsigned *seq,unsigned long long *size,
                         char hash_out[65]){
 if(!line||!name||name_cap<16||!seq||!size||!hash_out)return 0;
 char parsed_name[64],parsed_hash[80];
 unsigned parsed_seq=0;unsigned long long parsed_size=0;
 char extra;
 if(sscanf(line,"%63[^\t]\t%u\t%llu\t%79[^\t\r\n] %c",
           parsed_name,&parsed_seq,&parsed_size,parsed_hash,
           &extra)!=4)return 0;
 MzGcSaveInfo info;
 if(!parsed_seq||!hash_ok(parsed_hash)||
    !mz_gc_save_classify(parsed_name,&info))return 0;
 if(strlen(parsed_name)>=name_cap)return 0;
 snprintf(name,name_cap,"%s",parsed_name);
 memcpy(hash_out,parsed_hash,65); /* hash_ok proved 64 chars */
 *seq=parsed_seq;*size=parsed_size;
 return 1;
}
/* Read+validate a card file; returns size or 0. */
static unsigned long long valid_card_file(const char *path){
 struct stat st;
 if(!path||stat(path,&st)!=0||!S_ISREG(st.st_mode))return 0;
 unsigned long long size=(unsigned long long)st.st_size;
 if(!mz_gc_card_size_ok(size))return 0;
 FILE *f=fopen(path,"rb");
 if(!f)return 0;
 unsigned char header[0x200];
 size_t got=fread(header,1,sizeof(header),f);
 fclose(f);
 if(got!=sizeof(header))return 0;
 MzGcCardReport report;
 return mz_gc_card_validate(header,got,size,&report)?size:0;
}
static int copy_file(const char *src,const char *dst){
 FILE *in=fopen(src,"rb");
 if(!in)return 0;
 FILE *out=fopen(dst,"wb");
 if(!out){fclose(in);return 0;}
 unsigned char buf[16384];size_t n;int ok=1;
 while((n=fread(buf,1,sizeof(buf),in))>0)
  if(fwrite(buf,1,n,out)!=n){ok=0;break;}
 if(ferror(in))ok=0;
 if(fclose(out)!=0)ok=0;
 fclose(in);
 if(!ok)remove(dst);
 return ok;
}
/* Commit via the safety copy itself: rename the live card aside
 * (exact original, same directory), rename the verified temp in,
 * roll back on any failure. No window without a complete card. */
static int commit_tmp(const char *tmp,const char *dst,
                      const char *safety,int have_dst){
 if(have_dst){
  remove(safety); /* only the latest pre-restore is kept */
  if(rename(dst,safety)!=0){remove(tmp);return 0;}
 }
 if(rename(tmp,dst)==0)return 1;
 if(have_dst)rename(safety,dst);
 remove(tmp);
 return 0;
}
static const char *base_name(const char *path){
 const char *slash=strrchr(path,'/');
 return slash?slash+1:path;
}
int mz_gc_save_backup(const char *src,const char *backup_dir,
                      unsigned seq,char *dst_out,size_t dst_cap,
                      char hash_out[65],
                      unsigned long long *size_out){
 if(!src||!backup_dir||!seq)return 0;
 const char *name=base_name(src);
 char backup_name[96];
 if(!mz_gc_backup_name(name,seq,backup_name,sizeof(backup_name)))
  return 0;
 unsigned long long size=valid_card_file(src);
 if(!size)return 0;
 char src_hash[65];unsigned long long hashed=0;
 if(!mz_gc_file_sha256(src,src_hash,&hashed)||hashed!=size)return 0;
 char dst[1024],tmp[1040];
 if(snprintf(dst,sizeof(dst),"%s/%s",backup_dir,backup_name)>=
    (int)sizeof(dst))return 0;
 if(snprintf(tmp,sizeof(tmp),"%s.tmp",dst)>=(int)sizeof(tmp))return 0;
 struct stat st;
 if(stat(dst,&st)==0)return 0; /* never overwrite a backup */
 if(!copy_file(src,tmp))return 0;
 char copy_hash[65];unsigned long long copy_size=0;
 if(!mz_gc_file_sha256(tmp,copy_hash,&copy_size)||
    copy_size!=size||strcmp(copy_hash,src_hash)){
  remove(tmp);return 0;
 }
 if(rename(tmp,dst)!=0){remove(tmp);return 0;}
 /* manifest is the record of truth for restore verification */
 char manifest[1024],line[512];
 if(snprintf(manifest,sizeof(manifest),"%s/manifest.tsv",
             backup_dir)>=(int)sizeof(manifest))return 0;
 int line_len=mz_gc_manifest_format(name,seq,size,src_hash,
                                    line,sizeof(line));
 FILE *f=line_len?fopen(manifest,"ab"):NULL;
 if(!f||fwrite(line,1,(size_t)line_len,f)!=(size_t)line_len||
    fclose(f)!=0){
  /* backup without a manifest entry must not look restorable */
  remove(dst);return 0;
 }
 if(dst_out&&dst_cap)snprintf(dst_out,dst_cap,"%s",dst);
 if(hash_out)snprintf(hash_out,65,"%s",src_hash);
 if(size_out)*size_out=size;
 return 1;
}
int mz_gc_save_restore(const char *backup,const char *dst,
                       const char *expected_hash,
                       char *safety_out,size_t safety_cap){
 if(!backup||!dst)return 0;
 if(expected_hash&&!hash_ok(expected_hash))return 0;
 unsigned long long size=valid_card_file(backup);
 if(!size)return 0;
 char backup_hash[65];unsigned long long hashed=0;
 if(!mz_gc_file_sha256(backup,backup_hash,&hashed)||hashed!=size)
  return 0;
 if(expected_hash&&strcmp(backup_hash,expected_hash))return 0;
 /* safety copy of the current live card (even if corrupt: it may
  * be the only copy of a save the user still wants to inspect) */
 char safety[1024];
 if(snprintf(safety,sizeof(safety),"%s.pre-restore",dst)>=
    (int)sizeof(safety))return 0;
 struct stat st;
 int have_dst=stat(dst,&st)==0&&S_ISREG(st.st_mode);
 char tmp[1040];
 if(snprintf(tmp,sizeof(tmp),"%s.tmp",dst)>=(int)sizeof(tmp))
  return 0;
 if(!copy_file(backup,tmp))return 0;
 char tmp_hash[65];unsigned long long tmp_size=0;
 if(!mz_gc_file_sha256(tmp,tmp_hash,&tmp_size)||
    tmp_size!=size||strcmp(tmp_hash,backup_hash)){
  remove(tmp);return 0;
 }
 if(!commit_tmp(tmp,dst,safety,have_dst))return 0;
 /* final proof: what landed is byte-identical to the backup */
 char final_hash[65];unsigned long long final_size=0;
 if(!mz_gc_file_sha256(dst,final_hash,&final_size)||
    final_size!=size||strcmp(final_hash,backup_hash))return 0;
 if(safety_out&&safety_cap)
  snprintf(safety_out,safety_cap,"%s",have_dst?safety:"");
 return 1;
}
