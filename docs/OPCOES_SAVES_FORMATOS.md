# Opções por jogo, saves GC e formatos PS1 (frente G)

WI-04, GC-05, PS-03, SN-03, GBA-04 e GB-04. Tudo abaixo é código
host-testado (`tools/test_frenteG_opcoes_saves_formatos.py`, ASan/
UBSan executando o C de produção); **nada foi provado no Wii
físico** nesta frente.

## WI-04 — opções Wii por jogo que o loader realmente aceita

O parser de argv do USB Loader GX vendorizado
(`vendor/usbloader_gx/source/StartUpProcess.cpp`, `ParseArguments`)
aceita **somente** ID do jogo, `-ios=`, `-bootios=`, `-usbport=` e
`-sdmode=`. Vídeo, idioma, ocarina/cheats, retorno, proporção e
deflicker **não são argv**: vivem em `GXGameSettings.cfg`
(`settings/CGameSettings.cpp`), uma linha
`game:<ID6> = video:3; language:4; ...` por jogo, carregada antes
do quick-boot.

O Maizo agora expõe essas seis opções nas opções do jogo Wii
(linhas "… (GX)", valor `HERDAR (GX)` = não tocar) e, ao iniciar,
faz merge no arquivo do loader (`source/wii_game_options.c` +
`wii_game_options_sync` em `launch.c`):

- só campos explicitamente definidos no perfil do jogo (ou com
  valor global não-herdar) são escritos; abrir/salvar a tela de
  opções não rouba valores escolhidos no menu do próprio GX;
- outros jogos e campos desconhecidos do jogo alvo são preservados
  byte a byte; duplicatas: vale a **última** linha (semântica do
  `AddGame`), e é ela que é atualizada;
- `returnTo` é ON/OFF sem valor de herança no loader: `HERDAR`
  nunca escreve esse campo;
- arquivo novo nasce com cabeçalho `# USB Loader GX R1283`
  (o loader ignora arquivo sem versão válida ≥1031); arquivo
  existente sem versão válida é **recusado** com erro acionável,
  nunca ativado em silêncio;
- pasta do loader: `sd:/apps/usbloader_gx` depois
  `usb:/apps/usbloader_gx` (ordem do `FindConfig`), só se já
  existir; opção definida sem pasta do loader = erro antes da
  troca de DOL, nunca linha decorativa;
- escrita via temporário + rename com `.bak` de rollback.

Semântica do `HERDAR`: no perfil do jogo, voltar um campo para
`HERDAR` escreve `-1` (herança do loader) no próximo lançamento;
no padrão global, `HERDAR` significa "não tocar" — um valor já
gravado no GX para um jogo permanece até ser mudado no perfil
daquele jogo ou no menu do GX.

Faixas (enums do loader): vídeo 0–7, idioma 0–10, ocarina 0–1,
retorno 0–1, proporção 0–2, deflicker 0–5, sempre com `-1` =
herdar (exceto retorno). Perfil por jogo guarda
`wii_video/wii_language/wii_ocarina/wii_return/wii_aspect/
wii_deflicker` codificados `0=herdar, senão valor+1`; os mesmos
valores globais em `settings.ini` são o padrão.

## GC-05 — saves GameCube gerenciáveis sem corromper

O motor grava a memory card emulada em
`<dispositivo>:/saves/<nome>.raw`: `<ID4>.raw` por jogo ou
`ninmem.raw`/`ninmemj.raw` (JP/KR) no modo multi; slot B usa
`_B`/`b`. Tamanhos válidos: 512 KiB–16 MiB (59–2043 blocos,
padrão 2 MiB/251), com header big-endian verificável (campo de
tamanho em Mbits + checksum do `MemCard.c`).

No detalhe de um jogo GC: **CIMA** faz backup, **BAIXO duas
vezes** restaura o backup mais recente (`source/gc_saves.c`):

- backup vai para `<dispositivo>:/maizo/gc-saves-backup/
  <nome>.<seq>.bak`, nunca sobrescreve backup existente, confere
  SHA-256 da cópia contra a origem e só então registra em
  `manifest.tsv` (nome, seq, tamanho, hash);
- card com header/tamanho/checksum inválido é recusado — backup
  de lixo não vira "backup bom";
- restauração confere header e hash do manifesto **antes** de
  tocar no save atual, guarda o atual como `.pre-restore`
  (rename, original exato), troca via temporário+rename e
  reconfere o hash do que pousou; qualquer falha deixa o save
  atual intacto;
- nada é apagado por esta função (sem apagar save/backup na UI).

Limite honesto: gerencia o slot A que o Maizo configura; arquivos
de slot B são reconhecidos/classificados pelo núcleo, mas a UI
não os restaura. Backup/restauração de save real conferidos no
jogo continuam pendentes de Wii físico.

## PS-03 — PBP/IMG validados (CHD/M3U fora, como antes)

- **IMG**: os dois núcleos abrem como imagem raw sem compressão
  (WiiSXRX cdrmooby, WiiSX cdriso). Validado no scan e antes de
  iniciar: tamanho múltiplo de setor 2352 ou 2048; fora disso,
  bloqueado com motivo (`MZ_HOSTILE_PS1_IMG`).
- **PBP**: container EBOOT do PSP; só o WiiSX 4.2.2
  (pcsx_rearmed `handlepbp`) consome — o WiiSXRX abriria como raw
  e falharia dentro do jogo. Validado: magic `\0PBP`,
  `psar_offs` dentro do arquivo e assinatura
  `PSISOIMG00`/`PSTITLEIMG` no offset (`MZ_HOSTILE_PS1_PBP`).
  Com núcleo WiiSXRX selecionado, o lançamento é bloqueado antes
  da troca de DOL dizendo para trocar o núcleo; o detalhe declara
  o mesmo. PBP continua na biblioteca porque é jogável no WiiSX.
- **CHD/M3U**: seguem fora da biblioteca e bloqueados (sem
  suporte comprovado nos núcleos vendorizados).

## SN-03 / GBA-04 / GB-04 — declarações no detalhe

Linha de declaração no detalhe (`source/detail_notes.c`), sem
opção decorativa nova:

- **SNES**: as linhas expostas (padrão de TV + geometria
  240p/480i por jogo) são consumidas pelo núcleo adaptado via
  `maizo-launch.txt`. Filtro, áudio e overscan são **globais** no
  `settings.xml`/menu do Snes9x GX — declarado, não fingido como
  por jogo. Escrever o `settings.xml` do núcleo por jogo foi
  recusado: sem hook de retorno, vazaria para os outros jogos e
  sobrescreveria preferências do usuário no núcleo.
- **GBA**: o VBA GX vendorizado chama `CPUInit(nullptr, false)` —
  arquivo de BIOS externo **nunca é lido**; BIOS é HLE interna e
  nenhuma BIOS é distribuída. RTC: o núcleo ativa por código do
  jogo/perfil (Pokémon AXV/AXP/BPE/BPR/BPG, Boktai `U*`,
  WarioWare Twisted `R*`, Drill Dozer `V*`); o detalhe declara
  "RTC conhecido" ou "sem RTC conhecido neste código" a partir
  do header da ROM lido no scan (`cart_flags`, persistido no
  índice).
- **GB/GBC**: flag SGB do header (`0x146 == 0x03`) e flag GBC
  (`0x143`) lidas no scan; jogo SGB é declarado como SGB com
  borda/paleta do núcleo VBA GX (que tem extrator de borda SGB),
  GBC como Color, e GB comum sem prometer recurso SGB.
