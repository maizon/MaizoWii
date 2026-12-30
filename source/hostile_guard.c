/* ES-07 hostile-file guard. See include/hostile_guard.h. */
#include "hostile_guard.h"
#include "safe_parse.h"
#include "download_guard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define MZ_HDR_CAP 65536u
#define MZ_META_CAP (256u*1024u)
#define MZ_CUE_CAP (64u*1024u)
#define MZ_ZIP_MAX_ENTRIES 1024u
#define MZ_ZIP_MAX_UNCOMPRESSED (256ull*1024ull*1024ull)
#define MZ_ZIP_MAX_SINGLE (128ull*1024ull*1024ull)

static int fail(MzHostileReport *r,int error,int blocking,const char *msg){
 r->error=error;r->blocking=blocking;
 snprintf(r->message,sizeof(r->message),"%s",msg);
 return 0;
}
const char *mz_hostile_error_text(int error){
 switch(error){
 case MZ_HOSTILE_OK:return "OK";
 case MZ_HOSTILE_EMPTY:return "ARQUIVO VAZIO";
 case MZ_HOSTILE_TOO_SMALL:return "ARQUIVO TRUNCADO (PEQUENO DEMAIS)";
 case MZ_HOSTILE_TOO_LARGE:return "ARQUIVO GRANDE DEMAIS";
 case MZ_HOSTILE_BAD_MAGIC:return "FORMATO NAO RECONHECIDO";
 case MZ_HOSTILE_TRUNCATED:return "ARQUIVO TRUNCADO";
 case MZ_HOSTILE_ZIP_BOMB:return "ZIP SUSPEITO (EXPANDE DEMAIS)";
 case MZ_HOSTILE_ZIP_ENTRIES:return "ZIP COM ARQUIVOS DEMAIS";
 case MZ_HOSTILE_BAD_HEADER:return "CABECALHO INVALIDO";
 case MZ_HOSTILE_BAD_TRACK:return "CUE INVALIDO";
 default:return "ARQUIVO ILEGIVEL";
 }
}
static int ext_is(const char *path,const char *ext){
 const char *d=strrchr(path,'.');
 return d&&!strcasecmp(d,ext);
}
int mz_hostile_kind_for_path(const char *path,int system_hint){
 if(!path||!*path)return MZ_HOSTILE_UNKNOWN;
 if(ext_is(path,".wbfs"))return MZ_HOSTILE_WBFS;
 if(ext_is(path,".ciso"))return MZ_HOSTILE_CISO;
 if(ext_is(path,".zip"))return MZ_HOSTILE_ZIP;
 if(ext_is(path,".cue"))return MZ_HOSTILE_CUE;
 if(ext_is(path,".dol"))return MZ_HOSTILE_DOL;
 if(ext_is(path,".gxt"))return MZ_HOSTILE_COVER_GXT;
 if(ext_is(path,".png"))return MZ_HOSTILE_COVER_PNG;
 if(ext_is(path,".xml"))return MZ_HOSTILE_META_XML;
 if(ext_is(path,".iso")||ext_is(path,".gcm")){
  if(system_hint==0)return MZ_HOSTILE_WII_ISO;
  if(system_hint==1)return MZ_HOSTILE_GC_ISO;
  if(system_hint==2)return MZ_HOSTILE_PS1_DISC;
  return MZ_HOSTILE_UNKNOWN; /* media .iso: size check only */
 }
 if(ext_is(path,".pbp"))
  return system_hint==2?MZ_HOSTILE_PS1_PBP:MZ_HOSTILE_ROM;
 if(ext_is(path,".img"))
  return system_hint==2?MZ_HOSTILE_PS1_IMG:MZ_HOSTILE_ROM;
 if(ext_is(path,".bin"))
  return system_hint==2?MZ_HOSTILE_PS1_DISC:MZ_HOSTILE_ROM;
 return MZ_HOSTILE_ROM;
}
static uint32_t be32(const unsigned char *p){
 return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|
        ((uint32_t)p[2]<<8)|(uint32_t)p[3];
}
static uint32_t le32(const unsigned char *p){
 return ((uint32_t)p[3]<<24)|((uint32_t)p[2]<<16)|
        ((uint32_t)p[1]<<8)|(uint32_t)p[0];
}
static unsigned le16(const unsigned char *p){
 return (unsigned)p[0]|((unsigned)p[1]<<8);
}
static int id6_ok(const unsigned char *s){
 for(int i=0;i<6;i++)
  if(!((s[i]>='A'&&s[i]<='Z')||(s[i]>='0'&&s[i]<='9')))return 0;
 return 1;
}
static int disc_header(MzHostileReport *r,const unsigned char *d,size_t len,
                       size_t ofs,uint32_t magic,size_t magic_ofs){
 if(len<ofs+0x80)
  return fail(r,MZ_HOSTILE_TRUNCATED,1,"DISCO TRUNCADO: SEM CABECALHO");
 if(!id6_ok(d+ofs)||be32(d+ofs+magic_ofs)!=magic)
  return fail(r,MZ_HOSTILE_BAD_MAGIC,1,"DISCO INVALIDO: CABECALHO NAO CONFERE");
 return 1;
}
/* ZIP: central directory only, never inflate. data/len must contain
 * the tail of the file (probe_file arranges that); declared sizes
 * are summed with overflow checks and compared to the real size. */
static int probe_zip(MzHostileReport *r,const unsigned char *d,size_t len,
                     unsigned long long file_size){
 if(len<22||file_size<22)
  return fail(r,MZ_HOSTILE_TOO_SMALL,1,"ZIP TRUNCADO");
 size_t eocd=(size_t)-1;
 size_t scan=len>65557u?len-65557u:0;
 for(size_t i=len-22;;i--){
  if(le32(d+i)==0x06054b50u){eocd=i;break;}
  if(i==scan)break;
 }
 if(eocd==(size_t)-1)
  return fail(r,MZ_HOSTILE_BAD_HEADER,1,"ZIP SEM DIRETORIO CENTRAL");
 unsigned entries=le16(d+eocd+10);
 unsigned long long cd_size=le32(d+eocd+12);
 unsigned long long cd_ofs=le32(d+eocd+16);
 r->entries=entries;
 if(entries>MZ_ZIP_MAX_ENTRIES)
  return fail(r,MZ_HOSTILE_ZIP_ENTRIES,1,"ZIP COM ARQUIVOS DEMAIS");
 if(cd_ofs+cd_size>file_size)
  return fail(r,MZ_HOSTILE_TRUNCATED,1,"ZIP TRUNCADO: DIRETORIO FORA DO ARQUIVO");
 /* The central directory must be inside the bytes we were given;
  * probe_file reads it explicitly when it is not in the tail. */
 unsigned long long tail_start=file_size-len;
 if(cd_ofs<tail_start||cd_ofs-tail_start+cd_size>len)
  return fail(r,MZ_HOSTILE_TRUNCATED,1,"ZIP: DIRETORIO NAO LIDO");
 const unsigned char *p=d+(size_t)(cd_ofs-tail_start);
 const unsigned char *end=p+(size_t)cd_size;
 unsigned long long total_uncomp=0,total_comp=0;
 for(unsigned i=0;i<entries;i++){
  if((size_t)(end-p)<46||le32(p)!=0x02014b50u)
   return fail(r,MZ_HOSTILE_BAD_HEADER,1,"ZIP: ENTRADA INVALIDA");
  unsigned flags=le16(p+8);
  unsigned long long comp=le32(p+20),uncomp=le32(p+24);
  unsigned name_len=le16(p+28),extra_len=le16(p+30),comment_len=le16(p+32);
  if(flags&1u)
   return fail(r,MZ_HOSTILE_BAD_HEADER,1,"ZIP CRIPTOGRAFADO NAO SUPORTADO");
  if(comp==0xFFFFFFFFull||uncomp==0xFFFFFFFFull)
   return fail(r,MZ_HOSTILE_TOO_LARGE,1,"ZIP64 NAO SUPORTADO");
  if(uncomp>MZ_ZIP_MAX_SINGLE)
   return fail(r,MZ_HOSTILE_ZIP_BOMB,1,"ZIP SUSPEITO: ARQUIVO INTERNO GIGANTE");
  total_uncomp+=uncomp;total_comp+=comp;
  if(total_uncomp>MZ_ZIP_MAX_UNCOMPRESSED)
   return fail(r,MZ_HOSTILE_ZIP_BOMB,1,"ZIP SUSPEITO: EXPANDE DEMAIS");
  size_t step=46u+name_len+extra_len+comment_len;
  if(step>(size_t)(end-p))
   return fail(r,MZ_HOSTILE_TRUNCATED,1,"ZIP TRUNCADO: ENTRADA CORTADA");
  p+=step;
 }
 r->declared_size=total_uncomp;
 /* Ratio guard: a ROM zip legitimately compresses well, but
  * >100:1 past 16 MiB uncompressed is a bomb shape, not a ROM. */
 if(total_uncomp>16ull*1024*1024&&total_comp>0&&
    total_uncomp/total_comp>100)
  return fail(r,MZ_HOSTILE_ZIP_BOMB,1,"ZIP SUSPEITO: TAXA DE EXPANSAO ABSURDA");
 return 1;
}
int mz_hostile_probe_mem(int kind,const unsigned char *data,size_t len,
                         unsigned long long file_size,MzHostileReport *out){
 MzHostileReport local; if(!out)out=&local;
 memset(out,0,sizeof(*out));
 out->kind=kind;out->file_size=file_size;out->declared_size=file_size;
 if(file_size==0)
  return fail(out,MZ_HOSTILE_EMPTY,kind!=MZ_HOSTILE_META_XML,
              "ARQUIVO VAZIO");
 if(!data||!len)
  return fail(out,MZ_HOSTILE_UNREADABLE,1,"ARQUIVO ILEGIVEL");
 switch(kind){
 case MZ_HOSTILE_WII_ISO:
  if(file_size<0x10000ull)
   return fail(out,MZ_HOSTILE_TOO_SMALL,1,"ISO WII TRUNCADA");
  return disc_header(out,data,len,0,0x5D1C9EA3u,0x18);
 case MZ_HOSTILE_GC_ISO:
  if(file_size<0x10000ull)
   return fail(out,MZ_HOSTILE_TOO_SMALL,1,"ISO GAMECUBE TRUNCADA");
  return disc_header(out,data,len,0,0xC2339F3Du,0x1C);
 case MZ_HOSTILE_WBFS:
  if(file_size<0x10000ull)
   return fail(out,MZ_HOSTILE_TOO_SMALL,1,"WBFS TRUNCADO");
  if(len<4||memcmp(data,"WBFS",4))
   return fail(out,MZ_HOSTILE_BAD_MAGIC,1,"WBFS INVALIDO: SEM MAGIC");
  return disc_header(out,data,len,0x200,0x5D1C9EA3u,0x18);
 case MZ_HOSTILE_CISO:
  if(len<9||memcmp(data,"CISO",4))
   return fail(out,MZ_HOSTILE_BAD_MAGIC,1,"CISO INVALIDO: SEM MAGIC");
  {unsigned block=(unsigned)le32(data+4);
   if(block<0x8000u||block>0x800000u)
    return fail(out,MZ_HOSTILE_BAD_HEADER,1,"CISO INVALIDO: BLOCO ABSURDO");}
  if(file_size<0x8000ull)
   return fail(out,MZ_HOSTILE_TOO_SMALL,1,"CISO TRUNCADO");
  return 1;
 case MZ_HOSTILE_PS1_DISC:
  if(file_size<16ull*1024ull)
   return fail(out,MZ_HOSTILE_TOO_SMALL,1,"IMAGEM PS1 VAZIA/INCOMPLETA");
  return 1;
 case MZ_HOSTILE_PS1_IMG:
  /* PS-03: both cores open .img as an uncompressed raw image
   * (WiiSXRX cdrmooby else-branch, WiiSX cdriso). A raw PS1 image
   * is whole 2352-byte sectors (or 2048 cooked); anything else is
   * truncated or not a disc image at all. */
  if(file_size<16ull*1024ull)
   return fail(out,MZ_HOSTILE_TOO_SMALL,1,"IMG PS1 VAZIA/INCOMPLETA");
  if(file_size%2352ull&&file_size%2048ull)
   return fail(out,MZ_HOSTILE_BAD_HEADER,1,
               "IMG PS1 INVALIDA: TAMANHO NAO E MULTIPLO DE SETOR");
  return 1;
 case MZ_HOSTILE_PS1_PBP: {
  /* PS-03: PSP EBOOT container. Only WiiSX (pcsx_rearmed
   * handlepbp) consumes it; WiiSXRX would open it as raw garbage,
   * so launch_args gates the engine. Validate what handlepbp
   * trusts: \0PBP magic, little-endian psar_offs at 0x24 inside
   * the file, and (when the header bytes given reach it) the
   * PSISOIMG00/PSTITLEIMG signature at psar_offs. probe_file
   * always checks the signature with a bounded seek. */
  if(len<0x28||memcmp(data,"\0PBP",4))
   return fail(out,MZ_HOSTILE_BAD_MAGIC,1,"PBP INVALIDO: SEM MAGIC");
  unsigned long long psar=le32(data+0x24);
  if(psar<0x28||psar+0x4000ull>file_size)
   return fail(out,MZ_HOSTILE_TRUNCATED,1,
               "PBP INVALIDO: PSAR FORA DO ARQUIVO");
  out->declared_size=psar;
  if(psar+11<=len&&memcmp(data+psar,"PSISOIMG00",10)&&
     memcmp(data+psar,"PSTITLEIMG",10))
   return fail(out,MZ_HOSTILE_BAD_MAGIC,1,
               "PBP INVALIDO: SEM ASSINATURA PSISOIMG");
  return 1; }
 case MZ_HOSTILE_ZIP:
  return probe_zip(out,data,len,file_size);
 case MZ_HOSTILE_META_XML: {
  if(file_size>MZ_META_CAP)
   return fail(out,MZ_HOSTILE_TOO_LARGE,0,"META.XML GIGANTE IGNORADO");
  MaizoMeta meta;
  if(!maizo_parse_meta_xml((const char*)data,len,&meta))
   return fail(out,MZ_HOSTILE_BAD_HEADER,0,"META.XML SEM NOME VALIDO");
  return 1; }
 case MZ_HOSTILE_COVER_GXT: {
  unsigned long long want[3]={8ull+128*128*4,8ull+128*160*4,8ull+128*176*4};
  int size_ok=0;
  for(int i=0;i<3;i++)if(file_size==want[i])size_ok=1;
  if(len<8||memcmp(data,"MZG1",4)||data[4]!=0||data[5]!=128||data[6]!=0||
     (data[7]!=128&&data[7]!=160&&data[7]!=176))
   return fail(out,MZ_HOSTILE_BAD_MAGIC,0,"CAPA INVALIDA");
  if(!size_ok||file_size!=8ull+128ull*data[7]*4ull)
   return fail(out,MZ_HOSTILE_TRUNCATED,0,"CAPA TRUNCADA");
  return 1; }
 case MZ_HOSTILE_COVER_PNG: {
  unsigned w=0,h=0;
  if(file_size>3ull*1024*1024)
   return fail(out,MZ_HOSTILE_TOO_LARGE,0,"CAPA PNG GIGANTE");
  if(len<file_size) /* header-only read cannot prove the tail */
   return fail(out,MZ_HOSTILE_TRUNCATED,0,"CAPA PNG NAO VERIFICADA");
  if(!maizo_dl_png_ok(data,len,&w,&h))
   return fail(out,MZ_HOSTILE_BAD_HEADER,0,"CAPA PNG INVALIDA");
  return 1; }
 case MZ_HOSTILE_CUE: {
  if(file_size>MZ_CUE_CAP)
   return fail(out,MZ_HOSTILE_TOO_LARGE,1,"CUE GIGANTE DEMAIS");
  static char names[64][128];
  int n=maizo_parse_cue_tracks((const char*)data,len,names,64);
  if(n<=0)
   return fail(out,MZ_HOSTILE_BAD_TRACK,1,"CUE INVALIDO OU SEM TRILHAS");
  out->entries=(unsigned)n;
  return 1; }
 case MZ_HOSTILE_DOL: {
  MzDolInfo info;
  return mz_dol_parse(data,len,file_size,&info,out); }
 default: /* ROM / unknown: emptiness already handled */
  if(file_size<16ull)
   return fail(out,MZ_HOSTILE_TOO_SMALL,1,"ARQUIVO PEQUENO DEMAIS");
  return 1;
 }
}
int mz_hostile_probe_file(const char *path,int system_hint,
                          MzHostileReport *out){
 MzHostileReport local; if(!out)out=&local;
 memset(out,0,sizeof(*out));
 out->kind=mz_hostile_kind_for_path(path,system_hint);
 struct stat st;
 if(!path||stat(path,&st)!=0||!S_ISREG(st.st_mode))
  return fail(out,MZ_HOSTILE_UNREADABLE,1,"ARQUIVO AUSENTE/ILEGIVEL");
 out->file_size=(unsigned long long)st.st_size;
 out->declared_size=out->file_size;
 if(st.st_size==0)
  return fail(out,MZ_HOSTILE_EMPTY,out->kind!=MZ_HOSTILE_META_XML,
              "ARQUIVO VAZIO");
 FILE *f=fopen(path,"rb");
 if(!f)return fail(out,MZ_HOSTILE_UNREADABLE,1,"ARQUIVO ILEGIVEL");
 unsigned long long size=(unsigned long long)st.st_size;
 size_t cap=MZ_HDR_CAP;
 if(out->kind==MZ_HOSTILE_META_XML)cap=MZ_META_CAP;
 if(out->kind==MZ_HOSTILE_CUE)cap=MZ_CUE_CAP;
 if(out->kind==MZ_HOSTILE_COVER_PNG)cap=3u*1024u*1024u;
 size_t want=size<cap?(size_t)size:cap;
 /* ZIP: the central directory lives at the tail. */
 long offset=0;
 if(out->kind==MZ_HOSTILE_ZIP&&size>cap)offset=(long)(size-cap);
 unsigned char *buf=(unsigned char*)malloc(want?want:1);
 if(!buf){fclose(f);return fail(out,MZ_HOSTILE_UNREADABLE,1,"SEM MEMORIA");}
 if(offset&&fseek(f,offset,SEEK_SET)!=0){
  free(buf);fclose(f);
  return fail(out,MZ_HOSTILE_UNREADABLE,1,"ARQUIVO ILEGIVEL");
 }
 size_t got=fread(buf,1,want,f);
 fclose(f);
 if(got!=want){
  free(buf);
  return fail(out,MZ_HOSTILE_TRUNCATED,1,"LEITURA CORTADA");
 }
 int ok=mz_hostile_probe_mem(out->kind,buf,got,size,out);
 /* PS-03 PBP: the PSAR signature usually sits past the 64 KiB
  * header window; verify it with one bounded seek, exactly where
  * handlepbp will look. */
 if(ok&&out->kind==MZ_HOSTILE_PS1_PBP){
  unsigned long long psar=out->declared_size;
  char sig[11]={0};
  FILE *g=fopen(path,"rb");
  int read_ok=g&&fseek(g,(long)psar,SEEK_SET)==0&&
              fread(sig,1,10,g)==10;
  if(g)fclose(g);
  if(!read_ok||(memcmp(sig,"PSISOIMG00",10)&&
                memcmp(sig,"PSTITLEIMG",10)))
   ok=fail(out,MZ_HOSTILE_BAD_MAGIC,1,
           "PBP INVALIDO: SEM ASSINATURA PSISOIMG");
 }
 /* ZIP whose central directory starts before the tail window:
  * re-read exactly the directory (bounded) and probe again. */
 if(!ok&&out->kind==MZ_HOSTILE_ZIP&&out->error==MZ_HOSTILE_TRUNCATED&&
    size>cap){
  /* locate EOCD in the tail to learn the directory span */
  size_t eocd=(size_t)-1;
  if(got>=22)for(size_t i=got-22;;i--){
   if(le32(buf+i)==0x06054b50u){eocd=i;break;}
   if(i==0)break;
  }
  if(eocd!=(size_t)-1){
   unsigned long long cd_size=le32(buf+eocd+12);
   unsigned long long cd_ofs=le32(buf+eocd+16);
   if(cd_size<=1024ull*1024ull&&cd_ofs+cd_size<=size){
    size_t total=(size_t)(cd_size+22);
    unsigned char *full=(unsigned char*)malloc(total);
    FILE *g=fopen(path,"rb");
    if(full&&g&&fseek(g,(long)cd_ofs,SEEK_SET)==0&&
       fread(full,1,(size_t)cd_size,g)==(size_t)cd_size){
     memcpy(full+cd_size,buf+eocd,22);
     /* probe_mem expects the tail: fake file_size so the
      * directory offset math lines up with this buffer. */
     MzHostileReport again;
     ok=mz_hostile_probe_mem(MZ_HOSTILE_ZIP,full,total,
                             cd_ofs+total,&again);
     again.file_size=size;
     *out=again;
    }
    if(g)fclose(g);
    free(full);
   }
  }
 }
 free(buf);
 return ok;
}
int mz_hostile_scan_paths(const char *const *paths,int count,
                          int system_hint,MzHostileSummary *summary){
 MzHostileSummary local;
 if(!summary)summary=&local;
 memset(summary,0,sizeof(*summary));
 if(!paths||count<0)return 0;
 for(int i=0;i<count;i++){
  MzHostileReport r;
  int ok=mz_hostile_probe_file(paths[i],system_hint,&r);
  summary->total++;
  if(ok)summary->ok++;
  else{
   summary->bad++;
   if(r.blocking)summary->blocking++;
   if(r.error>=0&&r.error<=MZ_HOSTILE_UNREADABLE)
    summary->by_error[r.error]++;
  }
 }
 return summary->bad;
}
/* ---------- DOL ---------- */
#define MZ_MEM1_BASE 0x80000000u
#define MZ_MEM1_END  0x81800000u /* 24 MiB */
#define MZ_MEM2_BASE 0x90000000u
#define MZ_MEM2_END  0x94000000u /* 64 MiB */
static int range_in_mem(uint32_t addr,uint32_t size,int *is_mem2){
 unsigned long long end=(unsigned long long)addr+size;
 if(addr>=MZ_MEM1_BASE&&end<=MZ_MEM1_END){*is_mem2=0;return 1;}
 if(addr>=MZ_MEM2_BASE&&end<=MZ_MEM2_END){*is_mem2=1;return 1;}
 return 0;
}
int mz_dol_parse(const unsigned char *data,size_t len,
                 unsigned long long file_size,
                 MzDolInfo *info,MzHostileReport *report){
 MzDolInfo local_info; MzHostileReport local_rep;
 if(!info)info=&local_info;
 if(!report)report=&local_rep;
 memset(info,0,sizeof(*info));
 memset(report,0,sizeof(*report));
 report->kind=MZ_HOSTILE_DOL;
 report->file_size=file_size;report->declared_size=file_size;
 info->file_bytes=file_size;
 if(file_size==0)
  return fail(report,MZ_HOSTILE_EMPTY,1,"DOL VAZIO");
 if(file_size<0x100ull||len<0x100)
  return fail(report,MZ_HOSTILE_TOO_SMALL,1,"DOL TRUNCADO: SEM CABECALHO");
 if(file_size>12ull*1024*1024)
  return fail(report,MZ_HOSTILE_TOO_LARGE,1,"DOL GRANDE DEMAIS");
 info->entry=be32(data+0xE0);
 if(info->entry<0x80003F00u||info->entry>=MZ_MEM2_END)
  return fail(report,MZ_HOSTILE_BAD_HEADER,1,"DOL INVALIDO: ENTRY ABSURDO");
 int entry_in_text=0;
 for(int i=0;i<18;i++){
  int text=i<7,idx=text?i:i-7;
  uint32_t off=be32(data+(text?0x00:0x1C)+idx*4);
  uint32_t addr=be32(data+(text?0x48:0x64)+idx*4);
  uint32_t size=be32(data+(text?0x90:0xAC)+idx*4);
  if(!size)continue;
  int is_mem2=0;
  if(off<0x100u||(unsigned long long)off+size>file_size)
   return fail(report,MZ_HOSTILE_TRUNCATED,1,
               "DOL TRUNCADO: SECAO FORA DO ARQUIVO");
  if(addr<0x80003F00u||!range_in_mem(addr,size,&is_mem2))
   return fail(report,MZ_HOSTILE_BAD_HEADER,1,
               "DOL INVALIDO: SECAO FORA DA MEMORIA");
  info->sections++;
  if(text){info->text_bytes+=size;
   if(info->entry>=addr&&info->entry<addr+size)entry_in_text=1;
  }else info->data_bytes+=size;
  if(is_mem2)info->mem2_bytes+=size;else info->mem1_bytes+=size;
  info->ranges[info->range_count][0]=addr;
  info->ranges[info->range_count][1]=size;
  info->range_count++;
 }
 uint32_t bss_addr=be32(data+0xD8),bss_size=be32(data+0xDC);
 if(bss_size){
  int is_mem2=0;
  if(bss_addr<0x80003F00u||!range_in_mem(bss_addr,bss_size,&is_mem2))
   return fail(report,MZ_HOSTILE_BAD_HEADER,1,"DOL INVALIDO: BSS ABSURDO");
  info->bss_bytes=bss_size;
  if(is_mem2)info->mem2_bytes+=bss_size;else info->mem1_bytes+=bss_size;
  info->ranges[info->range_count][0]=bss_addr;
  info->ranges[info->range_count][1]=bss_size;
  info->range_count++;
 }
 if(!info->sections||!entry_in_text)
  return fail(report,MZ_HOSTILE_BAD_HEADER,1,
              "DOL INVALIDO: ENTRY FORA DO CODIGO");
 report->error=MZ_HOSTILE_OK;
 snprintf(report->message,sizeof(report->message),"OK");
 return 1;
}
int mz_dol_check_reserved(const MzDolInfo *info,uint32_t base,uint32_t size){
 if(!info||!size)return 0;
 unsigned long long b0=base,b1=b0+size;
 for(int i=0;i<info->range_count;i++){
  unsigned long long a0=info->ranges[i][0];
  unsigned long long a1=a0+info->ranges[i][1];
  if(info->ranges[i][1]&&a0<b1&&b0<a1)return 1;
 }
 return 0;
}
