# HID genérico dentro dos jogos de Wii (módulo Brainslug)

Pedido do Maicon (2026-12-25): adicionar ao MaizoWii/USB Loader GX
suporte a **gamepads USB HID genéricos dentro dos jogos**, com base no
módulo Brainslug `wup-028-bslug` (Chadderz) que faz o adaptador
GameCube WUP-028 funcionar em jogos de Wii via USB Loader GX
(GBAtemp 687918 / 674840).

## O que já existia e o que faltava

- Frontend MaizoWii e menu do USB Loader GX adaptado: navegação HID
  genérica já existia (`integrations/maizo_hid.inc`).
- **Dentro do jogo** o HID sumia na troca de DOL. É isso que este
  módulo resolve: o gamepad vira controle GameCube emulado (PAD)
  para jogos de Wii que têm suporte a controle GameCube.

## Arquitetura

`integrations/brainslug_hid/` — módulo Brainslug próprio:

- Hooks `PADInit`/`PADRead`/`PADControlMotor` por símbolos do jogo
  (`symbols/pad.xml`, assinaturas do wup-028-bslug, MIT), igual ao
  módulo do adaptador. O `PADRead` nativo continua sendo chamado e o
  HID só sobrescreve as portas que ocupa (GC de verdade coexiste).
- USB pelo IOS em `/dev/usb/hid`, **v4** (IOS37/60) e **v5** (IOS58+),
  detectado em runtime. Buffers IOS em MEM2 recortados no `_start`,
  mesma técnica do wup-028-bslug.
- Enumera dispositivos, lê descritores, busca o report descriptor via
  control transfer e decodifica com o parser do projeto
  (`integrations/maizo_report.h`). Microntek 0079:0006 usa o perfil
  embutido (mesmo layout do frontend/controller.ini).
- Mapeamento relatório → `PADData` em `maizo_pad_map.h` (portátil,
  testado no host): botões 1=A 2=B 3=X 4=Y 5=L 6=R 7=Select→Z
  8=Start 9=L3→L 10=R3→R, hat → D-pad, sticks com deadzone,
  sliders L/R cheios quando o botão digital está apertado.
- Até **4 gamepads** simultâneos (portas GC 1–4), polling assíncrono
  por dispositivo, timeout de 1,5 s sem relatório = desconectado,
  device-change rearma e replug é redescoberto.

Licenças: arquitetura e headers/linker scripts do Brainslug e do
wup-028-bslug são MIT (Alex Chadwick) — vendorizados com copyright em
`integrations/brainslug_hid/include/`, `LICENSE-CHADDERZ.txt` e
atribuição em `THIRD_PARTY.md`. O código novo é GPL-2.0-or-later.

## Como usar

1. Compilar o módulo (precisa devkitPPC):
   `cd integrations/brainslug_hid && DEVKITPPC=/opt/devkitpro/devkitPPC make`
   → `bin/maizo-hid.mod`.
2. Baixar o Brainslug-Wii (boot.dol) do projeto do Chadderz.
3. Gerar o layout do SD:
   `python3 tools/brainslug_pack.py --out /caminho/do/SD --mod integrations/brainslug_hid/bin/maizo-hid.mod --brainslug-dol boot.dol --game RMCE01`
   Isso cria `brainslug/` **e** `bslug/` (builds novas usam a primeira,
   o upstream usa a segunda), `modules/<ID4>/maizo-hid.mod`,
   `symbols/pad.xml` e `alternative_dols/RMCE01.dol`.
   Ou via pacote: `tools/package_all.py --brainslug-mod ... --brainslug-dol ... --brainslug-game RMCE01`.
4. No USB Loader GX, por jogo: ativar **Alternative DOL** apontando
   para `sd:/alternative_dols/<GAMEID>.dol`. O GX lança o Brainslug,
   que carrega o `.mod` e boota o jogo patcheado.
5. Plugar o gamepad HID antes ou durante o jogo; ele ocupa a primeira
   porta GC livre.

## Limites honestos

- **NOT TESTED em Wii físico.** Nenhuma afirmação de suporte físico
  até o roteiro abaixo rodar no console do Maicon. Nesta rodada não
  havia toolchain PPC local, então nem o `.mod` foi compilado aqui —
  o que foi provado: mapeamento relatório→PAD e sintaxe do módulo em
  testes host (`tools/test_brainslug_hid.py`).
- Só jogos que leem PAD (suporte a GameCube) enxergam o gamepad.
  Jogo só-Wiimote continua só-Wiimote.
- XInput/proprietário sem interface HID (Xbox, receptores que exigem
  inicialização especial) **não** funciona — mesmo limite do frontend.
- Sem rumble genérico (não há output report padrão); rumble do GC
  nativo continua via `PADControlMotor` original.
- Perfis `controller.ini` arbitrários ainda não são lidos dentro do
  jogo (sem FAT no módulo): vale descritor padrão + Microntek embutido.
- IOS36 e anteriores não têm `/dev/usb/hid`: módulo fica inerte.
- Símbolos PAD são por assinatura; jogo com SDK muito diferente pode
  não casar (o Brainslug avisa e o jogo boota sem o módulo).
- Opção por jogo na UI do frontend ("HID genérico no jogo") ainda não
  existe: hoje o preparo é pelo `brainslug_pack.py`. Registrado como
  IN-17 em `docs/PARA_99_PORCENTO.md`.

## Roteiro de teste no Wii físico (Maicon)

1. Compilar o `.mod` (ou pegar de um build com devkitPPC) e gerar o
   layout com o game ID de um jogo com suporte a GC que você tem
   (ex.: Mario Kart Wii, Smash Brawl, Mario Party 8).
2. USB Loader GX → jogo → Alternative DOL = `alternative_dols/<ID>.dol`.
3. Plugar o gamepad HID genérico (e o Microntek, se tiver) e conferir
   no jogo: A/B/X/Y/L/R/Z/Start, D-pad, os dois analógicos.
4. Desplugar/replugar no meio do jogo; plugar um segundo gamepad
   (porta 2); controle GC nativo numa porta livre ao mesmo tempo.
5. Anotar: jogo/ID, IOS/cIOS do GX, gamepad VID/PID, o que funcionou
   e o que não — e mandar pro Jubiscleiton registrar a evidência.
