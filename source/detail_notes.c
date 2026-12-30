/* Detail-screen declarations. See include/detail_notes.h.
 * Every line is grounded in the vendored core/loader source named
 * in docs/OPCOES_SAVES_FORMATOS.md; nothing here promises a
 * feature the frontend cannot deliver. */
#include "detail_notes.h"
#include "gc_saves.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

static int ext_is(const char *path,const char *ext){
 if(!path)return 0;
 const char *d=strrchr(path,'.');
 return d&&!strcasecmp(d,ext);
}
static int put(char *out,size_t cap,const char *text){
 int n=snprintf(out,cap,"%s",text);
 return n>0&&(size_t)n<cap;
}
int mz_detail_note(const MzDetailCtx *ctx,char *out,size_t cap){
 if(!ctx||!out||cap<32)return 0;
 out[0]=0;
 switch(ctx->system){
 case 0: /* Wii: argv is ID/IOS/port only; the rest is GX per-game */
  return put(out,cap,
   "WII: VIDEO/IDIOMA/CHEATS/RETORNO POR JOGO NAS OPCOES (GX); "
   "ARGV DO LOADER SO ACEITA ID/IOS/PORTA");
 case 1: { /* GC: name the actual save file + backup keys */
  char name[32],line[192];
  if(ctx->id&&mz_gc_save_name(ctx->id,ctx->gc_multi,name,sizeof(name)))
   snprintf(line,sizeof(line),
    "SAVE GC: saves/%s - CIMA BACKUP, BAIXO RESTAURAR (HASH)",name);
  else
   snprintf(line,sizeof(line),
    "SAVE GC: SEM ID, ARQUIVO DO SAVE DESCONHECIDO");
  return put(out,cap,line);
 }
 case 2: /* PS1 formats (PS-03) */
  if(ext_is(ctx->path,".pbp"))
   return put(out,cap,ctx->ps1_engine?
    "PBP: VALIDADO, NUCLEO WIISX 4.2.2 (WIISXRX NAO ABRE PBP)":
    "PBP: SO O WIISX 4.2.2 ABRE - TROQUE O NUCLEO PS1 NAS OPCOES");
  if(ext_is(ctx->path,".img"))
   return put(out,cap,
    "IMG: IMAGEM RAW VALIDADA (SETORES 2352/2048) NOS DOIS NUCLEOS");
  if(ext_is(ctx->path,".cue"))
   return put(out,cap,
    "CUE: TRILHAS CONFERIDAS ANTES DE INICIAR");
  return put(out,cap,
   "PS1: BIN/CUE/ISO/IMG NOS DOIS NUCLEOS; PBP SO NO WIISX");
 case 3: /* SNES (SN-03): exposed rows are consumed by the patched
          * core via maizo-launch.txt; filter/audio live in the
          * core's global settings.xml, not per game. */
  return put(out,cap,
   "SNES: TV E GEOMETRIA POR JOGO AQUI; FILTRO/AUDIO/OVERSCAN "
   "SAO GLOBAIS NO MENU DO SNES9X GX");
 case 5: /* GBA (GBA-04): CPUInit(nullptr,false) in vbagx: external
          * BIOS file is never read, HLE BIOS only. RTC by code. */
  return put(out,cap,(ctx->cart_flags&MZ_CART_GBA_RTC)?
   "GBA: BIOS HLE INTERNA (ARQUIVO EXTERNO NAO E LIDO); "
   "RTC CONHECIDO, NUCLEO ATIVA O RELOGIO":
   "GBA: BIOS HLE INTERNA (ARQUIVO EXTERNO NAO E LIDO); "
   "SEM RTC CONHECIDO NESTE CODIGO");
 case 6: /* GB/GBC (GB-04): gbSgbMode from header 0x146; the core
          * extracts SGB borders/palettes, frontend does not fake it */
  if(ctx->cart_flags&MZ_CART_SGB)
   return put(out,cap,
    "SGB: CARTUCHO SUPER GAME BOY - BORDA/PALETA DO NUCLEO VBA GX");
  if(ctx->cart_flags&MZ_CART_GBC)
   return put(out,cap,
    "GBC: CARTUCHO COLOR - PALETA DO NUCLEO VBA GX");
  return put(out,cap,
   "GB: SEM FLAG SGB/GBC NO CABECALHO - PALETA DO NUCLEO VBA GX");
 default:
  return 0;
 }
}
