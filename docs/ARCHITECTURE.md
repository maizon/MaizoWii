# Arquitetura do MAIZO Wii — integração modular

## Camadas

```
GameCube / WPAD / USB HID
          |
frontend libogc (VI seguro por padrão; GX experimental opcional)
          |
índice incremental USB/SD + preferências/favoritos + cache RGBA8 alinhado
          |
adaptador por sistema: NIN_CFG / argv WiiSXRX / argv USBLoaderGX
          |
transferência de execução para o DOL externo (experimental)
```

## Telas

1. **Home:** grade 4x2 com oito abas, favoritos por aba e estado do módulo.
2. **Biblioteca:** grade com capas ou lista (oito itens por página),
   contagem filtrada por plataforma, indicadores de favorito e pesquisa.
3. **Detalhes:** capa, caminho, Game ID, motor e botão iniciar.
4. **Busca:** teclado 8 colunas, campo de texto e aplicação da pesquisa.
5. **Configurações:** tema, layout e parâmetros específicos do módulo
   selecionado. Somente ajustes aplicáveis pelo contrato são editáveis.
6. **Avisos:** módulo ausente, arquivo não suportado, falha de leitura.
7. **Evoluções:** downloads HTTP autenticados no console, gerenciador de
   unidades/pastas, perfis por jogo, diagnóstico integrado de USB, menu
   adaptado nos módulos, retorno da execução.

O frontend **não executa a ROM internamente**. Ao trocar de DOL, o
emulador assume a interface e os controladores. A ABI de passagem de
parâmetros é diferente em cada um.

## Organização

- `source/main.c`: estado, transições e callbacks de navegação.
- `source/ui.c`: páginas, animações e transições pela API de desenho
  compartilhada entre VI e GX.
- `source/video_sw.c`, `source/covers.c`: backend CPU VI YUYV e cache de
  capas/sprites RGBA8; a mistura alpha limitada mantém o caminho VI leve.
- `source/video_gx.c`: backend GX experimental, ativado apenas pela opção
  global de renderização. A inicialização falha para VI sem alterar o padrão;
  o GX usa as mesmas capas RGBA8 alinhadas e o mesmo handoff para módulos.
  Se a opção GX produzir uma saída inutilizável, segurar B no início ou
  pressionar B+START força VI e salva a preferência segura.
- `source/library.c`: DFS limitado por profundidade, filtros e IDs;
  varredura incremental com orçamento por quadro.
- `source/input.c`: Wii Remote, até quatro GameCube pads, joystick e
  perfis HID com leitura USB assíncrona.
- `source/settings.c`, `source/config.c`: tabela de opções por sistema,
  gravação de preferências no FAT.
- `source/launch.c`: resolução de módulos, ABI NIN_CFG, USB Loader GX
  , WiiSXRX e WiiMC, carregador DOL ainda experimental.
- `tools/cover_sync.py`: download externo de artes por ID6; conversor
  `tools/build_cover_cache.py`: formato GX MZG1.

## Requisitos antes de lançamento estável

- Testar o carregador DOL contra sobreposição de MEM1/MEM2, IOS, memória
  de argumentos e retorno ao loader em Wii real.
- Confirmar USB Loader GX Enhanced identificando jogos pelos argumentos
  de ID6, e Nintendont lendo nincfg.bin de USB e SD.
- Validar no Wii físico o autoboot GX já disponível via argv[1]/argv[2];
  não inventar suporte CLI.
- Implementar suporte USB HID **em cada módulo**, compatível com
  0079:0006 e 0810:0001 após análise de descritores/relatórios no Wii.
- Inspecionar o suporte real de CHD/M3U no WiiSXRX antes de habilitar.
- Melhorar reconexão e tratamento de USB host cIOS.
- Implementar downloads de arte no Wii se houver TLS/HTTP confiável e
  fallback sem rede, respeitando limites de memória.
- Corrigir normalização e detecção de disco múltiplo, ZIP e região
  conforme formato de cada sistema.

## Pacote e builds dos módulos

`.github/workflows/build.yml` compila o frontend e empacota os
DOLs oficiais de sete módulos externos. `source-adapters.yml` gera
patches HID C/C++ independentes para seis módulos; o Nintendont já tem
um driver HID próprio e recebe perfis em `controllers/`.
`build-adapted-modules.yml` tenta compilar os seis módulos modificados.
A compilação por si só não garante compatibilidade real de gamepad;
sem testes no Wii não é correto afirmar suporte universal.

Antes do handoff para outro DOL, o frontend cancela downloads, libera
índice e capas, faz fade-out do framebuffer e então encerra controles e
desmonta FAT. Se o usuário optou pelo GX, o frontend drena a fila de desenho
antes do handoff; os módulos externos continuam inicializando seus próprios
modos de vídeo. GX permanece opt-in: falha de inicialização reverte para VI
e o frontend informa o usuário; uma tela preta em runtime não pode ser
detectada automaticamente com segurança, por isso B no início ou B+START
durante a execução força VI.
