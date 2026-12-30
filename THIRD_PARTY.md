# Third-party attribution and licensing

- NeoStation frontend (https://github.com/misobadev/neostation-frontend) GPL-3.0: visual/concept inspiration only, no Flutter sources copied.
- MaizoGameCube (maizon/MaizoNintendont, do Maicon, publico desde 2026-12-25): motor GameCube padrao permanente do MaizoWii; fork do kernel Nintendont com UI propria no loader. Fonte vendorizada em vendor/MaizoGameCube/ (overlay @ 35a6a0b9 + kernel upstream @ c683db30). Icones Lucide do overlay: ISC, ver vendor/MaizoGameCube/overlay/assets/icons/LICENSE-LUCIDE.txt. Ver docs/MAIZOGAMECUBE.md.
- Nintendont (https://github.com/fix94/nintendont), GPL-2.0: kernel upstream do MaizoGameCube (commit pinado c683db3) e fallback legado; interoperable settings format recreated in original MAIZO sources.
- WiiMC-SSLC (https://github.com/SuperrSonic/WiiMC-SSLC), GPL-3.0: standalone media engine.
- WiiSXRX (https://github.com/niuus/WiiSXRX): standalone PlayStation engine, license in upstream repository.
- Tabler Icons (https://github.com/tabler/tabler-icons), MIT: SVG files stored under assets/icons/tabler. See bundled LICENSE.
- flat-gamepad-icons (https://github.com/RobTheFiveNine/flat-gamepad-icons), CC BY-SA 4.0: original icon sprite stored under assets/icons/flat. Source and license in same folder. No compiled sprites in Wii binary yet.
- font8x8 by Daniel Hepper (https://github.com/dhepper/font8x8), Public Domain: source/font8x8.h.

No external emulator binaries or game content are bundled in this repository.


- Instalador de WAD YAWM ModMii Edition 1.1 (GPL-2.0),
  https://github.com/modmii/YAWM-ModMii-Edition. O pacote inclui o binario
  oficial, texto da licenca e procedencia registrada no manifest.


- Adaptador HID comum MAIZO e parser de descritores: código original
  licenciado como GPL-2.0-or-later para integração independente nas
  aplicações GPLv2 e GPLv3. Para os forks modificados, preservar avisos,
  atribuição e licenças dos repositórios upstream.

- BrainSlug Wii e wup-028-bslug (https://github.com/Chadderz121/brainslug-wii
  e https://github.com/Chadderz121/wup-028-bslug), MIT, Copyright (C) 2014/2017
  Alex Chadwick: arquitetura de hooks PAD + /dev/usb/hid e headers/linker
  scripts/simbolos vendorizados em integrations/brainslug_hid/ com avisos
  preservados (LICENSE-CHADDERZ.txt). O modulo HID generico do MaizoWii e
  codigo novo GPL-2.0-or-later baseado nessa arquitetura.

- netslug-wii (https://github.com/MrBean35000vr/netslug-wii), fork do
  Brainslug (MIT, Alex Chadwick): simbolos WPAD (`symbols/wpad.xml`) e
  header `include/rvl/WPAD.h` vendorizados em
  `integrations/brainslug_hid/` com avisos preservados.
- Fakemote (https://github.com/xerpi/fakemote), GPL-2.0, GC2Wiimote/
  RVLoader (Aurelio) e ProMote: apenas referencia de arquitetura e
  mapeamento (troca de extensao em runtime, IR absoluto no stick
  direito, shake sintetico); nenhum codigo copiado — a emulacao WPAD
  do MaizoWii e codigo novo GPL-2.0-or-later.

## Fonte vendorizada em vendor/ (2026-12-25)

Todos os modulos do pacote moram como CODIGO-FONTE neste repositorio
(diretiva do Maicon: nenhum DOL baixado). Arvores upstream pinadas,
com ref/licenca/SHA-256 em vendor/MANIFEST.json e proveniencia em
vendor/<modulo>/VENDOR_PROVENANCE.md: usbloader_gx (wiidev, GPL-3.0),
WiiSXRX (niuus, GPL), WiiSX (emukidid/pcsxgc, GPL-2.0), snes9xgx /
fceugx / vbagx (dborth, GPL), WiiMC (SuperrSonic, GPL-3.0, poda), yawm (modmii, GPL-2.0), libsmb2
(dborth, LGPL-2.1/BSD-2-Clause), libwupc (FIX94, sem licenca
declarada no upstream), libwiidrc (FIX94, MIT). Arquivos binarios do
upstream ficam em base64 (<nome>.b64) e sao decodificados com
verificacao de SHA-256 na compilacao. Perfis de controle em
vendor/nintendont-controllers/ vem do FIX94/Nintendont (GPL-2.0).
Pacotes portlib em vendor/wii-curl/ (AndrewPiroli/wii-curl; curl
MIT-like, mbedTLS Apache-2.0) sao a excecao binaria documentada.
WiiMC (SuperrSonic/WiiMC-SSLC @ b1f212ae, GPL-3.0) mora no repo
como poda cirurgica aprovada pelo Maicon em 2026-12-25: GUI, headers
do MPlayer incluidos pela GUI, os cinco arquivos .a originais do
motor FFmpeg/MPlayer (byte a byte, xz+base64 com SHA-256) e as deps
historicas portlibs/libogc podadas em vendor/WiiMC/deps/. Fontes
FFmpeg/MPlayer e o restante da arvore nao entraram na poda; a fonte
correspondente completa esta no upstream pinado. Detalhes em
docs/BUILD_OFFLINE.md. MaizoGameCube (overlay maizon/MaizoNintendont
@ 35a6a0b9 + kernel FIX94/Nintendont @ c683db30, GPL-2.0) mora no
repo desde 2026-12-25 em vendor/MaizoGameCube/{overlay,upstream}/,
com os 29 icones PNG pre-renderizados em overlay/assets/generated/
(SVGs Lucide ISC em overlay/assets/icons/). Detalhes em
docs/BUILD_OFFLINE.md e docs/MAIZOGAMECUBE.md.

## Inventário complementar (LD-01, 2026-12-30)

- Ícones de sistema PS1/SNES/NES/GBA/GB: retro-game-console-icons de
  KyleBing (https://github.com/KyleBing/retro-game-console-icons),
  CC BY 4.0, adaptados por `tools/prepare_system_icons.py` com atribuição
  gravada nos arquivos gerados.
- Fonte da UI: Liberation Sans (SIL Open Font License 1.1), gerada por
  `tools/generate_ui_font.c`; copyright em
  `assets/fonts/LiberationFonts-COPYRIGHT.txt`.
- Base de títulos Wii/GC `data/wiitdb-en.txt`: GameTDB
  (https://www.gametdb.com), snapshot offline; capas baixadas em tempo de
  execução vêm de GameTDB/Libretro Thumbnails e não são redistribuídas.
- Bundle CA `data/cacert.pem`: Mozilla CA bundle via curl.se
  (https://curl.se/docs/caextract.html), MPL-2.0 para o arquivo de dados.
- libogc/devkitPPC: toolchain de compilação (não redistribuída no pacote).
