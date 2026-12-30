# Compatibilidade verificada no código de origem (não equivale a teste de hardware)

| Plataforma | Pastas de biblioteca | DOL esperado | Integração ao iniciar |
| --- | --- | --- | --- |
| Wii | `wbfs`, `roms/wii` | `apps/usbloader_gx/boot.dol` | ID6 obrigatório (sem ID6, erro antes da troca de DOL), `-ios` e `-bootios` iguais, `-usbport`, `-sdmode=1` para jogo em SD; vídeo/idioma/ocarina/retorno/proporção/deflicker por jogo via merge preservador no `GXGameSettings.cfg` (argv não aceita essas opções; WI-04) |
| GameCube | `games`, `roms/gamecube` | `apps/MaizoGameCube/boot.dol` (padrão permanente; Nintendont stock só fallback legado no fim da lista) | NIN_CFG binário em argv[1] + `nincfg.bin` AUTO_BOOT, opções GC por jogo |
| PS1 | `ps1`, `wiisxrx/isos` | `apps/WiiSXRX/boot.dol` (padrão) ou `apps/WiiSX/boot.dol` (4.2.2, opção do usuário) | WiiSXRX: diretório+arquivo; WiiSX: caminho completo; ambos recebem Core, Audio, SkipFrames, NativeOutput, VideoMode, ScreenMode, Deflicker, Dithering, FPS, LimitFrames |
| SNES | `snes9xgx/roms`, `roms/snes` | `apps/snes9xgx/boot.dol` | autoboot por argv[1] (pasta), argv[2] (arquivo) |
| NES | `fceugx/roms`, `roms/nes` | `apps/fceugx/boot.dol` | autoboot por argv[1] (pasta), argv[2] (arquivo) |
| GBA | `vbagx/roms`, `roms/gba` | `apps/vbagx/boot.dol` | autoboot por argv[1] (pasta), argv[2] (arquivo) |
| GB/GBC | `vbagx/roms`, `roms/gb` | `apps/vbagx/boot.dol` | autoboot por argv[1] (pasta), argv[2] (arquivo) |
| Vídeos e músicas | `videos`, `movies`, `music` | `apps/WiiMC/boot.dol` | reprodução direta por `argv[1]` convertido em `usb1:/`/`sd1:/` (partição 1 presumida) |

Todos os caminhos dos DOLs também podem ser `sd:/apps/...` e
`sd:/maizo/modules/<id>/boot.dol` / `usb:/maizo/modules/<id>/boot.dol`.
A resolução é por camadas (`apps/` antes de `maizo/modules/`; no GC,
MaizoGameCube antes do fallback legado) e, dentro da mesma camada,
prefere o dispositivo do jogo — um DOL oficial velho no outro
dispositivo não sombreia o adaptado instalado junto aos jogos, e a
preferência de dispositivo nunca faz o Nintendont stock vencer o
MaizoGameCube. Módulo ausente gera erro com a pasta esperada
(`apps/<modulo>/boot.dol` no SD ou USB); no PS1 o erro nomeia o núcleo
selecionado e sugere trocar a opção, sem lançar o outro núcleo em
silêncio. As linhas Wii e GC dependem de dispositivos/IOS preparados
corretamente.

**Retorno ao Maizo**: não há patch de retorno nos módulos. Ao sair, cada
módulo segue seu próprio caminho (menu do sistema/HBC/Priiloader conforme
o loader e o jogo); voltar ao Maizo é relançar o frontend. Não prometer
retorno universal sem o roteiro em hardware (WI-05/GC-07).

### Fontes dos contratos

- USB Loader GX Enhanced: `source/StartUpProcess.cpp` reconhece game ID
  de 6 caracteres e parâmetros `-bootios=` e `-usbport=`.
- Nintendont: `common/include/CommonConfig.h`, `loader/source/main.c`,
  lê estrutura `NIN_CFG` versão `0x0B`.
- WiiSXRX: `Gamecube/GamecubeMain.cpp`, lê argumentos e pares de opções.
- WiiMC-SSLC: `source/wiimc.cpp` aceita caminho `argv[1]` para autoboot; nomes com `%` são bloqueados por bug de `sprintf` original.
- Snes9x GX, FCE Ultra GX, VBA GX: autoboot por argv[1] (pasta) e
  argv[2] (arquivo) nos pontos de entrada GX; consumo real e retorno
  ainda requerem validação em hardware.

**HID**: o frontend não transfere seu driver a outro DOL. Cada módulo
adaptado carrega seu próprio HID via `tools/patch_upstreams.py` (YAWM via
`tools/patch_yawm.py`); módulo sem build adaptado no pacote é o binário
oficial do upstream, sem HID do Maizo. O `MODULE_MANIFEST.json` declara
`adapted_modules` × `fallback_modules`, SHA final de cada DOL, resumo
`hid.other_modules` sincronizado com esse inventário e proveniência por
módulo; `tools/overlay_adapted.py` recusa DOL "adaptado" idêntico ao
oficial ou copiado de outro módulo/frontend, e
`tools/verify_bundle.py --require-adapted` é o gate de release que falha
com qualquer fallback (incl. YAWM não adaptado). A alegação Brainslug no
manifesto é conferida contra `BRAINSLUG_HID_MANIFEST.json` e o SHA do
`.mod` empacotado. MaizoGameCube tem `controller.ini` próprio; os outros
motores não herdam esse suporte. O `maizo-launch.txt` é escrito só no
dispositivo do jogo (cópia velha no outro dispositivo é removida) e
registra `module_path=` e, no GC, `gc_engine=maizogamecube|legacy-nintendont`.
Não afirmar suporte a HID 0810:0001 ou a XInput sem teste físico.

**Vídeo PAL-M**: forçar o modo não garante sinal na TV CRT, e o Wii pode
ficar com tela preta. Sempre guardar saída AUTO como padrão. CHD/M3U são
ocultos/bloqueados no lançamento PS1 por ausência de suporte comprovado.
PBP é validado (magic/PSAR) e só lança no WiiSX 4.2.2; IMG raw é
validado por múltiplo de setor nos dois núcleos (PS-03). Saves GC
emulados têm backup/restauração com hash no detalhe (GC-05). Detalhes
em `docs/OPCOES_SAVES_FORMATOS.md`.

### Contratos executáveis testados no host

`source/launch_args.c` monta os argumentos que o `source/launch.c` envia
para `__argv`. O CI compila esse mesmo C no host e verifica cada um dos oito
sistemas, contagem de argumentos, rejeições de ID6, CHD/M3U e nomes WiiMC
com `%`. Isso **não** confirma consumo correto por cada DOL nem execução no Wii.
Sem ID6 válido, Wii agora mostra erro antes da troca de DOL em vez de abrir
o menu USB Loader GX silenciosamente.

## Saída CRT por núcleo (integração experimental)

MENU GERAL: AUTO/NTSC/PAL50/PAL60/PAL-M. Cada módulo (menos homebrews
arbitrários) oferece HERDAR/AUTO/NTSC/PAL50/PAL60/PAL-M; perfis
individuais de jogos podem sobrescrever isso. AUTO não impõe sinal.
As preferências são persistidas em settings.ini e o padrão efetivo
via tv_standard no registro de lançamento. Nintendont recebe NIN_CFG
PAL50/PAL60/NTSC/MPAL. Módulos reconstruídos que aplicam o registro:
WiiMC-SSLC, WiiSXRX/WiiSX e núcleos GX SNES/NES/GBA/GB, além do menu
do USB Loader GX. Forçar PAL/NTSC em qualquer jogo Wii que troca VI
internamente não é garantido; binários originais/fallback ignoram esse
registro. Modo progressivo de componente é deliberadamente preservado.
Apenas o menu do USB Loader é alterado de forma verificável; jogos Wii
exigem intervenção específica do motor e validação física.

WiiMC: mantém o suporte original a *DVD-Video ISO* por dvdnav. Arquivo
ISO genérico de jogo ou dados não é vídeo reproduzível. O adaptador tenta
montar a partição antes do autoplay e valida acesso; protege caminho IFO
e transições da lista de dispositivos. A enumeração HID é bloqueada
enquanto USB mass-storage estiver montado, para não competir pelo mesmo
barramento. Nessa condição o controle HID genérico pode não funcionar
dentro do WiiMC; Wiimote e controle nativo permanecem. Não atribuir
um crash DSI específico a esse defeito sem stack trace e addr2line.

**Atenção:** resultados dependem de compilação real de cada DOL adaptado
(veja MODULE_MANIFEST.json). Até os testes em Wii físico com vídeo,
USB e ISO, isto é implementação experimental, não correção confirmada.
