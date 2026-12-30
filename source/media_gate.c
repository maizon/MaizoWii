/* MD-03 gate. See include/media_gate.h for the decision. */
#include "media_gate.h"
MzMediaDecision mz_media_gate(unsigned media_player,unsigned media_autoboot,
                              int tv_forced,int official_present,
                              int adapted_present){
 MzMediaDecision d={MZ_MEDIA_NONE,0,0,0,""};
 if(media_player){ /* stable default: official only, never adapted */
  if(official_present){
   d.engine=MZ_MEDIA_OFFICIAL;
   d.tv_ignored=!!tv_forced;
   d.reason="WIIMC ORIGINAL (ESTAVEL)";
  }else{
   d.reason="WIIMC ESTAVEL AUSENTE: INSTALE apps/WiiMC-official/boot.dol "
            "OU ATIVE O HID EXPERIMENTAL NAS OPCOES DE MIDIA";
  }
  return d;
 }
 /* Explicit experimental opt-in: adapted player, labelled. */
 if(adapted_present){
  d.engine=MZ_MEDIA_ADAPTED;
  d.autoboot=!!media_autoboot;
  d.experimental=1;
  d.reason="WIIMC HID EXPERIMENTAL (DSI CONHECIDO, VER REGISTRO)";
 }else if(official_present){
  d.engine=MZ_MEDIA_OFFICIAL;
  d.tv_ignored=!!tv_forced;
  d.reason="WIIMC ORIGINAL (ADAPTADO AUSENTE)";
 }else{
  d.reason="NENHUM WIIMC INSTALADO: apps/WiiMC-official OU apps/WiiMC";
 }
 return d;
}
