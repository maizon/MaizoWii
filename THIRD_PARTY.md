# Third-party attribution and licensing

- NeoStation frontend (https://github.com/misobadev/neostation-frontend) GPL-3.0: visual/concept inspiration only, no Flutter sources copied.
- MaizoGameCube (repo privado maizon/MaizoNintendont, do Maicon): motor GameCube padrao permanente do MaizoWii desde 2026-12-25; fork do kernel Nintendont com UI propria no loader. Ver docs/MAIZOGAMECUBE.md.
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
