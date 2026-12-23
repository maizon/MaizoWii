# MAIZO Wii v6.2 - recuperação após relatos de Wii real

Status: **prévia de testes; ainda NÃO é a primeira release estável**.

## Evidência do console

O canal forwarder v6 consegue passar execução ao frontend, mas o processo
seguinte perdeu o armazenamento USB e, por causa de um gate indevido no
`source/input.c`, também impediu a inicialização do HID. O frontend, quando
aberto por outro homebrew, montou e acessou o armazenamento. Isso delimita o
problema ao handoff/remontagem e não prova defeito físico no pendrive.

Foi relatada a tela **Exception (DSI) occurred** no WiiMC adaptado (modo
direto e navegador), enquanto o WiiMC original reproduz. Esse é um crash real
não resolvido só por compilar. A imagem contém os PCs / stack trace
`80551550`, `805A2310`, `805B7594`, `805B8050`,
`805B8680`, `805B9734` (transcrição aproximada; conferir no ELF com
símbolos correspondente).

## Mudanças aplicadas no frontend

- A enumeração HID ocorre sem depender de FAT/SD/USB montado. Controlador é
  USB HID; não exige uma partição FAT para funcionar.
- Montagem inicial tenta libfat e dispositivos independentes, com mais
  tentativas USB; reavalia periodicamente unidades ausentes, refaz cache de
  módulos e reindexa quando USB volta. NUNCA reinicia o canal sozinho.
- Scanner Wii analisa o ID6 real do disco, no início da ISO e no cabeçalho
  embutido do WBFS (0x200), quando o nome de arquivo não contém o ID6.
  Isso NÃO recupera imagem corrompida e NÃO converte ISO em WBFS.
- A configuração geral `LAYOUT` oferece GRADE, LISTA, MODERNO e ORIGINAL.
  MODERNO (padrão) adapta a composição Home do `LuanRoger/xbox_launcher`
  para C/libogc: fundo em tela cheia animado, perfil e navegação de sistemas no
  topo, console selecionado em destaque, faixa de jogos recentes e cartões de
  ação. A seleção horizontal e vertical segue o comportamento do modo
  ORIGINAL: esquerda/direita/cima/baixo alternam consoles, A entra na
  biblioteca e START abre diretamente as opções do núcleo selecionado. Não traz
  dependências Flutter, XInput ou Xbox Cloud. Wii, GameCube, PS1, SNES, NES,
  GBA, GB, mídia e homebrews aparecem como categorias; CIMA/BAIXO alterna a
  categoria e ESQUERDA/DIREITA percorre os jogos, preservando a seleção de
  cada categoria. Capas ausentes recebem pôsteres gráficos gerados localmente.
  A inicia, Y abre a biblioteca completa e START abre Configurações. ORIGINAL
  restaura o carrossel de plataformas e jogos
  da versão anterior; as setas percorrem plataformas e A entra na biblioteca.
  B retorna ao hub; L/R alterna sistemas na biblioteca. No modo MODERNO, a
  faixa superior de sistemas fica acessível em todas as telas. A interface
  MODERNO usa superfícies translucidas, contornos de luz, papel de parede
  procedural animado, transicao suave do carrossel, capas com perspectiva
  2.5D no renderizador GX e tipografia sans proporcional embarcada; na VI
  segura, as capas mantem o desenho plano. O GX continua opcional e retorna
  automaticamente a VI se nao iniciar. A saida acompanha a frequencia de
  video configurada no Wii/TV (50/60 Hz); 60 fps constantes nao podem ser
  garantidos em todo modo de video ou aparelho. ORIGINAL preserva a
  tipografia e o carrossel anteriores. Sons curtos
  de navegação, confirmação e retorno podem ser desligados nas configurações.
- Calibração de largura e deslocamento modifica agora também viWidth e
  viXOrigin **da saída VI do frontend MAIZO**, preservando parâmetros de
  modo/entrelaçamento, sem inventar resolução 480p. Os outros homebrews
  configuram sua própria saída VI: não herdam essa calibração.
- WiiMC ORIGINAL passa a ser a escolha padrão para instalação nova;
  HID ADAPTADO permanece opção **experimental e não confiável** enquanto
  o DSI não for localizado/corrigido em ELF real.
- WiiSX Beta 4.2.2: patch de fonte semelhante ao WiiSXRX para GUI,
  navegador e botões analógicos via controlador GC virtual. O build
  adaptado é selecionado apenas se compilar; na falha mantém-se o DOL
  oficial e o manifesto deve reportar ausência do HID adaptado.

## Passos de validação no Wii físico (USB FAT32)

1. Conservar backup do `usb:/apps/maizo/boot.dol`, `settings.ini`,
   saves e `nincfg.bin`. **Não apagar o WAD v5/v6 instalado às cegas**.
2. Extrair novo `MAIZOWII-PREVIEW-USB-SD` na raiz do pendrive, com
   `usb:/apps/maizo/boot.dol` e os demais `apps/...`.
3. Abrir MAIZO primeiro por **outro homebrew que já funciona** para medir
   separadamente frontend e canal. Ver indicadores USB e SD, percorrer as
   categorias e a faixa de jogos com controles USB HID/Wii/GameCube, conferir
   capas e módulos.
   Repetir pelo WAD v6.
4. Alterar largura VI na tela de calibração aos poucos; não aumentar
   exageradamente para além da área segura da CRT. Isso não afeta Nintendont
   nem WiiMC, e não substitui calibração própria do televisor.
5. Escolher **WIIMC ORIGINAL** e MODO NAVEGADOR para reprodução segura.
   Não insistir com a versão HID adaptada que provocou DSI.
6. Testar Wii com WBFS nomeado sem `[ID6]`, WiiSXRX e WiiSX Beta 4.2.2
   com o controle HID e conferência do `MODULE_MANIFEST.json`. Build verde
   **não** equivale a teste de hardware.

## Bloqueadores para uma release pública

- **WiiMC HID adaptado DSI**: exige mapear o stack trace no ELF exato da
  compilação e testar libogc/MPlayer/USB em aparelho real. O original
  é o fallback funcional.
- **WAD forwarder**: deve ser repetido no Wii real e nunca instalado sem
  plano de recuperação NAND/Priiloader. Não foi reconstruído nesta mudança;
  o v6 carrega diretamente apps/maizo/boot.dol, não outro forwarder.
- **Compatibilidade de controles**: drivers HID dependem do protocolo real.
  `0079:0006` possui perfil; receptor Twin `0810:0001` e XInput não
  são automaticamente suportados.
- **Geometria dos módulos**: cada DOL reconfigura VI. A calibração do
  frontend não viaja para o emulador. Ajuste por emulador é separado.
- **maizo-installer**: um build YAWM oficial sem HID não prova que instalação
  de canal via gamepad funcione. Não há instalação automática silenciosa.

A primeira release só deve ser anunciada quando cada bloqueador crítico for
aprovado em hardware e o manifesto corresponder aos executáveis entregues.
