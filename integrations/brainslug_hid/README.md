# MaizoWii Brainslug HID — gamepads USB HID genéricos dentro do jogo

Módulo Brainslug próprio do MaizoWii, baseado na arquitetura do
`wup-028-bslug` (Alex "Chadderz" Chadwick, MIT — ver
`LICENSE-CHADDERZ.txt`): hooks em `PADInit`/`PADRead`/`PADControlMotor`
via símbolos do jogo + `/dev/usb/hid` do IOS (v4 e v5).

Diferença para o módulo do adaptador WUP-028: aqui enumeramos **qualquer
gamepad USB HID padrão** (até 4, um por porta GameCube), lemos o report
descriptor, decodificamos com `integrations/maizo_report.h` e mapeamos
para `PADData` com `maizo_pad_map.h`. Microntek 0079:0006 usa o perfil
embutido. O `PADRead` nativo continua sendo chamado; o HID só
sobrescreve as portas que ocupa.

**Modos (v1.1):** segurar **Select ≥800 ms** alterna o gamepad entre
**GC → Wiimote+Nunchuk → Classic → GC** (toque curto = Z/Minus do
modo). Os modos WPAD hookam `WPADRead`/`WPADProbe`/`WPADSetDataFormat`
opcionalmente (`symbols/wpad.xml`, netslug MIT), com pointer IR
absoluto no analógico direito e shake sintético em L3/R3 — conceito
do Fakemote/ProMote, reimplementado no WPAD do jogo
(`maizo_wpad_map.h`). Sem MotionPlus: motion real não é emulado.

## Build

```sh
export DEVKITPPC=/opt/devkitpro/devkitPPC
make            # gera bin/maizo-hid.mod
```

Headers e linker scripts do Brainslug (MIT) estão vendorizados em
`include/`, `bslug.ld` e `bslug_elf.ld`; não precisa instalar o
Brainslug para compilar o módulo (precisa dele no SD para rodar).

## Uso no SD

Use `tools/brainslug_pack.py` para gerar o layout (pastas `brainslug/`
e `bslug/`, `alternative_dols/<GAMEID>.dol`). Guia completo, limites e
roteiro de teste: `docs/HID_BRAINSLUG_JOGOS.md`.

**Estado: NÃO TESTADO em Wii físico.** XInput/proprietário não
funciona; sem rumble genérico nem feedback de modo (LED).
