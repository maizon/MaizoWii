# Registro de crashes / DSI (ES-03)

Nenhum DSI conhecido fica aberto sem dono. Cada crash relatado ganha
uma entrada aqui com stack, ELF correspondente, estado do addr2line,
dono e — enquanto não corrigido — uma decisão explícita. Validado por
`tools/crash_registry.py` (estado `aberto` sem decisão reprova).

Como registrar um crash novo:

1. Foto/transcrição da tela `Exception (DSI) occurred` com os PCs.
2. Arquivar o ELF exato do DOL que crashou (com símbolos) e o SHA-256
   dele; sem o ELF exato o addr2line não resolve nada.
3. `powerpc-eabi-addr2line -e <elf> <pc...>` e colar o resultado.
4. Estado: `corrigido` (addr2line resolvido + mesmo roteiro sem
   crash), `nao-reproduz` (roteiro repetido sem crash, com versão) ou
   `aberto-com-decisao` (decisão documentada abaixo do campo).

## CRASH-001 DSI do WiiMC adaptado (HID), modo direto e navegador

- modulo: WiiMC-SSLC adaptado (apps/WiiMC), MD-03
- stack: 80551550 805A2310 805B7594 805B8050 805B8680 805B9734 (transcricao aproximada da foto, docs/REAL_WII_V62.md)
- elf: desconhecido — o ELF exato da compilacao que crashou nao foi arquivado
- addr2line: impossivel sem o ELF exato; nao atribuir causa sem ele
- estado: aberto-com-decisao
- dono: frente de midia MaizoWii (MD-03)
- decisao: MD-03 — adaptado removido do caminho padrao. O padrao estavel (media_player=1, instalacao nova) lanca so o WiiMC-official no navegador, sem autoplay direto e sem fallback silencioso para o adaptado; sem o oficial, o lancamento falha com aviso explicito. O adaptado so e alcancado pelo opt-in experimental rotulado (media_player=0). Gate executavel em source/media_gate.c (mz_media_gate), fiado em source/launch.c. Revisitar quando um stack for mapeado num ELF exato arquivado e o mesmo roteiro rodar sem crash no Wii fisico.
