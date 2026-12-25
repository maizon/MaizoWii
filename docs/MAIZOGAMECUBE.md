# MaizoGameCube — motor GameCube padrão permanente

Decisão do Maicon (2026-12-25): o projeto dele de GameCube substitui o
Nintendont stock como motor padrão do sistema GameCube no MaizoWii,
permanentemente, na main.

## O que é o MaizoGameCube

- Repo: `maizon/MaizoNintendont` (público desde 2026-12-25; não
  existe repo chamado MaizoGameCube na conta — este é o projeto
  GameCube dele). **A fonte mora no MaizoWii** desde 2026-12-25 em
  `vendor/MaizoGameCube/`: `overlay/` (overlay do Maicon @
  `35a6a0b9`, com os 29 ícones PNG pré-renderizados em
  `assets/generated/`) + `upstream/` (kernel/loader FIX94/Nintendont
  pinado, podado). O alvo `MaizoGameCube` do `tools/build_all.py`
  reproduz a receita do CI do overlay offline (passo de UI base em
  `tools/maizogamecube_base_patch.py`, sem cairosvg, sem download);
  pré-requisitos: devkitPPC + devkitARM. Ver docs/BUILD_OFFLINE.md.
- É um fork do kernel FIX94/Nintendont (commit pinado
  `c683db301c941a64e6fe5cef6ac079bd1a726074`, GPL-2.0) com patches de
  UI só no loader: Home em carrossel, biblioteca em grade, perfis
  visuais de controle, navegador de cheats Gecko/Ocarina, capas
  GameTDB, HID. Build no CI daquele repo; artefato
  `apps/MaizoNintendont/boot.dol` (antes `apps/Maizo/boot.dol`).
- Como o kernel é o do Nintendont, o protocolo de lançamento é o
  mesmo: `nincfg.bin` (NIN_CFG v0x0B) + autoboot via argv/`argsboot`.
  Compatibilidade de jogos, memory card emulada, widescreen, cheats e
  `controller.ini`/HID são os do kernel upstream, com os patches de
  loader por cima.

## Como o MaizoWii lança agora

Ordem de resolução do DOL GameCube (`source/launch.c`):

1. `usb:/apps/MaizoGameCube/boot.dol`
2. `sd:/apps/MaizoGameCube/boot.dol`
3. `usb:/maizo/modules/maizogamecube/boot.dol`
4. `sd:/maizo/modules/maizogamecube/boot.dol`
5. `usb:/apps/MaizoNintendont/boot.dol` / `sd:/...` (nome do artefato)
6. `usb:/apps/Maizo/boot.dol` / `sd:/...` (nome antigo do artefato)
7. `usb:/apps/Nintendont/boot.dol` / `sd:/...` — **fallback legado**,
   só usado se nenhum MaizoGameCube existir no SD/USB.

- `module_name(SYSTEM_GC)` = `MAIZOGAMECUBE`; mensagens de erro e
  ajustes falam MaizoGameCube.
- `nincfg.bin` é escrito/lido também em `apps/MaizoGameCube/` e
  `apps/MaizoNintendont/` (além da raiz e das pastas legadas), então
  perfil por jogo, memory card, widescreen, cheats, skip IPL etc.
  continuam valendo sem migração.
- Packaging (`tools/package_all.py`): o `loader.dol` stock do
  Nintendont **não é baixado nem incluído**. O bundle usa por padrão
  o DOL compilado da fonte vendorizada
  (`build/modules/apps/MaizoGameCube/boot.dol`;
  `--maizogamecube-dol` é só override opcional) e instala em
  `apps/MaizoGameCube/` + `maizo/modules/maizogamecube/`, com
  manifesto honesto (refs do overlay e do kernel). Sem o DOL
  compilado, o empacotamento falha fechado — nunca substitui pelo
  stock em silêncio. A base de perfis `controller.ini` mora em
  `vendor/nintendont-controllers/` (mesmo formato/kernel).

## Limites e riscos honestos

- O MaizoGameCube é compilado em CI e, segundo o próprio README dele,
  **precisa de teste em Wii real**; retorno ao MaizoWii por SELECT
  ainda não está implementado lá (usa o resetstub do kernel).
- Cheats online, capas e HID dele têm os limites documentados no
  repo dele; não é uma promessa de compatibilidade maior que a do
  kernel Nintendont pinado.
- Se o DOL do MaizoGameCube estiver ausente, o frontend cai no
  Nintendont stock legado (item 7) para não deixar o sistema GC morto;
  isso é fallback, não o padrão.

## Teste no Wii físico

1. Compilar com `python3 tools/build_all.py --only MaizoGameCube`
   (devkitPPC + devkitARM) e copiar o `boot.dol` gerado para
   `sd:/apps/MaizoGameCube/boot.dol` (ou gerar o bundle completo).
2. Abrir um jogo GC pelo MaizoWii: deve entrar direto no jogo
   (autoboot), sem menu do loader, em SD e em USB.
3. Conferir perfil por jogo (memory card, widescreen, cheats) e
   controle HID com `controller.ini`.
4. Sair do jogo e relançar outro; anotar jogo/ID, IOS e resultado.
