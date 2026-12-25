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
  para jogos de Wii que têm suporte a controle GameCube — e, desde
  a v1.1, também **Wiimote+Nunchuk** ou **Classic Controller**
  emulados (WPAD) para os jogos que não aceitam GameCube, alternando
  o modo pelo botão **Select** do gamepad (ver "Modos de emulação").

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

## Modos de emulação e o gesto Select (v1.1)

Pedido do Maicon (2026-12-25): simular também Wiimote+Nunchuk (e
outros) alternando pelo botão equivalente a **Select**. Modelos
estudados: **Fakemote** (xerpi, GPL-2.0 — módulo de cIOS que finge
Wiimotes no nível Bluetooth/HCI a partir de DS3/DS4, alterna
Nunchuk↔Classic por combo L1+L3 e emula pointer IR pelo analógico
direito em modo relativo/absoluto), **GC2Wiimote** (Aurelio/RVLoader,
GC→Wiimote no nível IOS) e **ProMote** (fork do Fakemote para Wii U
Pro, 4 modos por combo). Todos emulam no IOS; módulo Brainslug roda
no processo do jogo, então aqui o caminho é hookar o **WPAD do SDK**
no DOL: `WPADRead`/`WPADProbe`/`WPADSetDataFormat` como
substituições **opcionais** (símbolos em `symbols/wpad.xml`, vindos
do netslug MIT; jogo sem esses símbolos boota igual e só o modo GC
funciona). Como o KPAD chama `WPADRead` por dentro, jogos KPAD
também recebem o estado emulado. O nativo é chamado primeiro e o
HID só sobrescreve o canal que ocupa (Wiimote real coexiste nos
outros canais), igual ao PAD. A escrita respeita o tamanho do
`WPADDataFormat` que o jogo pediu — nunca escreve além do buffer.

**Gesto:** segurar o **Select por ≥800 ms** alterna o modo daquele
gamepad, no ciclo **GC → Wiimote+Nunchuk → Classic → GC**. Toque
curto mantém a função do modo (Z no GC, Minus nos modos WPAD), que
entra na hora do aperto; ao trocar, o Select é suprimido até soltar
(segurar não cicla). Tradeoff: segurar manda Z/Minus por até 800 ms
antes da troca. Replug volta ao modo GC. Não há feedback visual/LED
(gamepad genérico não tem output padrão): o modo é o que o jogo
enxerga — confira no menu do jogo. Máquina de estados e mapeamentos
em `maizo_wpad_map.h`, testados no host.

**Mapeamento Wiimote+Nunchuk:** botões 1=A, 2=B, 3=1, 4=2, L=C,
R=Z, Select(toque)=Minus, Start=Plus, Select+Start=HOME, D-pad=
D-pad do Wiimote, analógico esquerdo=stick do Nunchuk, analógico
direito=**pointer IR absoluto** (centro do stick = centro da tela,
dois pontos como a sensor bar — modelo Fakemote/ProMote), L3=shake
do Nunchuk, R3=shake do Wiimote (accel sintético alternando).

**Mapeamento Classic:** 1=A, 2=B, 3=X, 4=Y, L/R=gatilhos cheios
(FULL_L/R + trigger 255), L3=ZL, R3=ZR, Select(toque)=Minus,
Start=Plus, Select+Start=HOME, D-pad e os dois sticks diretos. O
campo core do Wiimote acompanha (A/B/D-pad/Minus/Plus/HOME).

## Como usar

1. Compilar o módulo (precisa devkitPPC):
   `cd integrations/brainslug_hid && DEVKITPPC=/opt/devkitpro/devkitPPC make`
   → `bin/maizo-hid.mod`.
2. Baixar o Brainslug-Wii (boot.dol) do projeto do Chadderz.
3. Gerar o layout do SD:
   `python3 tools/brainslug_pack.py --out /caminho/do/SD --mod integrations/brainslug_hid/bin/maizo-hid.mod --brainslug-dol boot.dol --game RMCE01`
   Isso cria `brainslug/` **e** `bslug/` (builds novas usam a primeira,
   o upstream usa a segunda), `modules/<ID4>/maizo-hid.mod`,
   `symbols/pad.xml`, `symbols/wpad.xml` e
   `alternative_dols/RMCE01.dol`.
   Ou via pacote: `tools/package_all.py --brainslug-mod ... --brainslug-dol ... --brainslug-game RMCE01`.
4. No USB Loader GX, por jogo: ativar **Alternative DOL** apontando
   para `sd:/alternative_dols/<GAMEID>.dol`. O GX lança o Brainslug,
   que carrega o `.mod` e boota o jogo patcheado.
5. Plugar o gamepad HID antes ou durante o jogo; ele ocupa a primeira
   porta/canal livre no modo GC. **Segurar Select por ~1 s** alterna
   para Wiimote+Nunchuk, de novo para Classic, de novo para GC.

## Limites honestos

- **NOT TESTED em Wii físico.** Nenhuma afirmação de suporte físico
  até o roteiro abaixo rodar no console do Maicon. Nesta rodada não
  havia toolchain PPC local, então nem o `.mod` foi compilado aqui —
  o que foi provado: mapeamento relatório→PAD e sintaxe do módulo em
  testes host (`tools/test_brainslug_hid.py`).
- Modo GC só aparece em jogo que lê PAD; modos WPAD só em jogo cujo
  DOL casa com as assinaturas de `symbols/wpad.xml` (SDK muito
  diferente = hook não instala e o jogo boota sem emulação WPAD).
- **Motion é aproximação:** sem giroscópio/MotionPlus, accel é
  repouso + shake sintético e o IR é absoluto pelo stick direito.
  Jogo que exige motion real (ex.: Skyward Sword) ou pointer preciso
  de sensor bar não vai funcionar 100% — mesmo limite do
  Fakemote/ProMote sem sensores do controle original.
- A cauda do status Classic (clButton/sticks/triggers) segue o layout
  de decompilações públicas do SDK e **não foi verificada** em
  hardware; core/Nunchuk conferem com o `WPADData_t` vendorizado.
- Sem feedback de modo (LED/rumble genérico não existe): se o jogo
  não reagir, segure Select de novo e confira o modo pelo menu.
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

### Roteiro extra dos modos WPAD (v1.1)

1. Num jogo só-Wiimote+Nunchuk (ex.: Wii Sports, Mario Galaxy):
   segurar Select ~1 s e conferir se o jogo aceita o "Wiimote"
   emulado — A/B/1/2, C/Z, stick do Nunchuk, D-pad, Plus/Minus/HOME
   (Select+Start), cursor IR com o stick direito e shake com R3/L3.
2. Num jogo com Classic (ex.: Mario Kart Wii, Smash Brawl): segurar
   Select duas vezes (modo Classic) e conferir A/B/X/Y, L/R, ZL/ZR
   (L3/R3), sticks e D-pad.
3. Alternar de volta ao GC segurando Select e confirmar que o jogo
   volta a enxergar porta GameCube; toque curto no Select continua
   sendo Z/Minus em cada modo.
4. Wiimote real num canal livre ao mesmo tempo (coexistência) e
   replug do gamepad (deve voltar ao modo GC).
