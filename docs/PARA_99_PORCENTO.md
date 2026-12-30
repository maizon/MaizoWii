# MaizoWii — o que falta para 99% / perfeição

> **Estado desta lista:** itens nascem abertos (`- [ ]`); só os marcados
> `[FEITO NESTA RODADA]` foram implementados na rodada de polimento.
> Quem fecha item é evidência (teste automatizado executando o código real,
> foto/vídeo/log do Wii físico, ou artefato conferido), não intenção, não
> compilação e não CI verde sozinho.

> **Rodada de polimento (2026-12-25):** inputs corrigidos (Classic/Nunchuk
> estavam mortos, HOME não ia para home), controle GameCube completo
> (C-stick, gatilhos analógicos), USB HID genérico com mapeamento padrão
> sensato e sem botão preso, **teclado USB boot protocol** novo (setas/WASD,
> Enter/Esc, Q/E, digitação na busca) coexistindo com gamepad HID, menu de
> opções (START) com **Opções Gerais do frontend** acessíveis (antes as
> configurações globais eram inalcançáveis), ordenação, ocultar sistemas
> vazios, repeat/deadzone configuráveis, favoritos funcionais, diagnóstico
> de todos os controles, `config_save` criando `/maizo`, Makefile com
> dependência de headers e cache do CI incluindo `integrations/`.
> Itens correspondentes marcados `[FEITO NESTA RODADA]` abaixo; a validação
> no Wii físico de cada um continua `[PRECISA DO WII FISICO]` onde aplicável.

## Resumo honesto

O MaizoWii já é um frontend grande e ambicioso: 9 sistemas (Wii, GameCube,
PS1, SNES, NES, GBA, GB/GBC, mídia, homebrews), 4 layouts (Grade, Lista,
Moderno estilo Xbox Series, Original), 6 temas, renderizador GX como padrão
com fallback VI/YUYV, capas nativas com download HTTPS no próprio Wii,
metadados offline, perfis por jogo, diagnóstico HID e um pipeline que tenta
compilar módulos adaptados com HID e empacotar um ALL-IN-ONE verificável.

Isso **não** é 99%. Pelas próprias fontes do repo:

- `ROADMAP.md`: só 5 de 22 requisitos estão marcados (R01–R03, R18, R19);
  R04–R17 e R20–R22 continuam abertos, e quase todos exigem Wii físico.
- `docs/TESTES_WII.md`: **todas** as linhas de teste físico estão `PENDENTE`.
- `docs/RELEASE_1_0_63.md`: matriz antiga com 26 `implementado`,
  25 `parcial` e 12 `pendente` — e ela mesma avisa que `implementado`
  não significa aprovado em hardware, além de estar desatualizada em
  relação ao download nativo de capas e ao GX padrão.
- `docs/REAL_WII_V62.md` registra um **DSI real no WiiMC adaptado** e perda
  de USB após handoff do canal forwarder; `docs/FINAL_CANDIDATE_QA.md`
  registra relatos reais de USB Loader GX e Nintendont abrindo o próprio
  menu em vez do jogo.
- A iteração visual mais recente (home/biblioteca estilo Xbox, commit
  `05eaca1`, sobre GX padrão em `84a9e37` e UI unificada em `4910c1e`)
  não tem, dentro do repo, evidência de validação no Wii físico: nem
  foto, nem log, nem linha de aceite preenchida.
- Há contradições documentais vivas: `README.md` está vazio (1 byte);
  `docs/ARCHITECTURE.md` ainda diz "VI seguro por padrão; GX experimental
  opcional" e "GX permanece opt-in"; `docs/CAPAS_ANDROID.md` diz que o Wii
  não baixa capas sozinho; `docs/CAPAS_DOWNLOAD_SEGURO_2026.md` descreve
  downgrade HTTP no modo AUTO que o código atual (`source/cover_transport.c`)
  não faz. Documento que contradiz o código é defeito, não detalhe.
- `apps/maizo/meta.xml` ainda declara `0.1.0-alpha` e descreve só
  "GameCube, PlayStation 1 e multimidia", embora o app cubra 9 sistemas.

**CI verde não é 99%.** O CI prova, no máximo: o frontend compila com
devkitPPC, contratos de argv executam no host, o empacotador rejeita ZIPs
perigosos, hashes batem com o manifesto e — quando não há fallback —
módulos adaptados compilam. O CI **não** prova: sinal de vídeo numa CRT,
USB enumerando numa cIOS real, HID respondendo dentro de cada DOL, jogo
abrindo direto, retorno ao frontend, download HTTPS com o relógio/DNS do
Wii, nem ausência de DSI depois de 2 horas de uso. Vários workflows ainda
aceitam fallback oficial (`continue-on-error` + manifesto registrando
`fallback_modules`), e o smoke do WiiMC no Dolphin é explicitamente
inconclusivo (`continue-on-error: true` em `.github/workflows/build.yml`).

### O que "99%" significa aqui

99% = um usuário com um Wii comum (HBC + Priiloader, SD e/ou USB FAT32,
CRT ou LCD, Wiimote e/ou gamepad USB HID comum) consegue: instalar sem
medo, ligar e cair no Maizo, navegar sem travar nem texto cortado, abrir
um jogo de cada sistema direto na capa, jogar com o controle que tem,
sair e voltar, baixar capas, e repetir isso por semanas sem DSI, sem
perder configuração e sem precisar ler o código-fonte. O 1% restante é o
que nenhum homebrew promete: todo jogo, todo controle proprietário, toda
TV exótica, todo cIOS mal instalado.

## Como usar esta lista

1. **Marcadores** (exatamente um por item):
   - `[FALTA]` — falta trabalho de código, teste automatizado, documento
     ou empacotamento que pode ser feito sem o console.
   - `[PRECISA DO WII FISICO]` — o código pode até existir; o que falta é
     executar, observar e registrar evidência num Wii real. Não feche
     esses itens com Dolphin, host test ou "deve funcionar".
2. **Esforço**: `P` = horas / um PR pequeno; `M` = dias / vários arquivos
   ou um módulo; `G` = semanas, vários módulos, ou depende de upstream.
   Esforço é estimativa de engenharia, não prazo.
3. **Fechar item exige a evidência citada no "Aceite"** do próprio item.
   Se a evidência for foto/vídeo/log, anexe ou referencie o arquivo e o
   commit/artefato testado (SHA do DOL/ZIP), modelo do Wii, IOS/cIOS,
   porta USB, TV/cabo e controle usado — como pede `docs/TESTES_WII.md`.
4. **Item `[FALTA]` fechado não fecha o gêmeo `[PRECISA DO WII FISICO]`.**
   Implementar e validar são dois passos; esta lista os separa de propósito.
5. **Ordem sugerida de ataque**: primeiro Estabilidade/DSI e Lançamento
   (sem abrir jogo, nada mais importa), depois Vídeo/CRT e Inputs,
   depois Capas/Rede, Interface, Desempenho, Acessibilidade, e por fim
   Documentação/Licenças/Distribuição antes de qualquer tag "1.0".
   Testes em hardware rodam em paralelo a tudo, a cada artefato novo.
6. Ao fechar itens, atualize também `ROADMAP.md` (R04–R22) e
   `docs/TESTES_WII.md`; esta lista não substitui aqueles aceites, ela os
   detalha. Se um item ficar obsoleto, risque com justificativa e data —
   não apague o histórico.

Fontes lidas para montar a lista: `ROADMAP.md`, `PROGRESSO.md`,
`README.md`, `LICENSE`, `THIRD_PARTY.md`, `Makefile`, todos os `docs/*.md`
(25 arquivos, incluindo `TESTES_WII.md`, `HID_*`, `CRT_VI704.md`,
`RELEASE_1_0_63.md`, `RELEASE_V1_0_ACCEPTANCE.md`, `REAL_WII_V62.md`,
`MODULE_COMPATIBILITY.md`), `source/*.c` (com atenção a `ui.c`, `main.c`,
`input.c`, `launch.c`, `launch_args.c`, `library.c`, `covers.c`,
`cover_download.c`, `video_gx.c`, `video_sw.c`, `config.c`, `settings.c`),
`include/*.h`, `integrations/*`, `tools/*.py`, `tests/*`,
`.github/workflows/*.yml`, `apps/maizo/meta.xml`, `forwarder/*`,
`profiles/0079_0006.ini`, `assets/` e `data/`.

---

## 1. Interface / visual

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **UI-01** Validar a home/biblioteca estilo Xbox (tile grande + fileira + cards largos + fanart) numa TV real, em GX e em VI. Por quê: `05eaca1` mudou a composição inteira sem evidência física no repo; foto de iteração anterior já mostrou marca duplicada, ícones minúsculos e hints apertados. Aceite: fotos de home, biblioteca cheia e vazia, nos dois renderizadores. | P | [PRECISA DO WII FISICO] |
| - [ ] **UI-02** Garantir paridade visual GX × VI em todas as páginas (home, biblioteca, detalhe, busca, ajustes, capas, calibração, HID, info, boas-vindas, boot). Por quê: fanart com crop (`cover_draw_fill`) e reflexos degradam diferente no VI; divergência silenciosa vira "no meu Wii está feio/quebrado". Aceite: matriz de capturas por página × renderizador, sem elemento faltando ou sobreposto. | M | [FEITO PARCIAL 2026-12-25] tipografia AA, easing, borda de foco e véu de transição usam o mesmo código GX/VI; crossfade de fanart é blend real no GX e véu no VI (orçamento de frame); detalhe ganhou fanart igual à home/biblioteca. Matriz de capturas segue [PRECISA DO WII FISICO] |
| - [ ] **UI-03** Revisar os 4 layouts (Grade, Lista, Moderno, Original) com biblioteca grande (centenas de itens) e com 0/1/2 itens. Por quê: layouts só mudam arranjo, mas scroll/foco/tiles nas bordas são onde UI de console quebra. Aceite: navegar do primeiro ao último e voltar em cada layout, sem foco perdido nem tile fantasma. | M | [PRECISA DO WII FISICO] |
| - [ ] **UI-04** Definir e testar comportamento de foco ao trocar de sistema com seleções diferentes por prateleira (`home_selected`). Por quê: seleção lembrada fora do intervalo após reindex/hotplug pode apontar para jogo errado. Aceite: roteiro de troca de sistema + remoção de mídia sem seleção inválida. | P | [PRECISA DO WII FISICO] |
| - [ ] **UI-05** Ícones de plataforma finais e consistentes para os 9 sistemas, incluindo Wii e HB (hoje desenhados com texto "Wii"/"HB" em `tools/prepare_system_icons.py`) e mídia. Por quê: ícone provisório destoa do padrão Xbox e já houve ícone de portátil no lugar do GameCube. Aceite: conjunto aprovado visualmente em tamanho pequeno (topbar) e grande (tile), sem depender de cache velho no SD/USB do usuário. | M | [FEITO PARCIAL 2026-12-25] Wii (console vertical com slot luminoso), Mídia (filme+play) e HB (casa+gamepad) desenhados em vetor supersampled com silhueta própria p/ topbar, sem texto "Wii"/"HB" e sem download; GC já era vetor, demais seguem KyleBing CC BY. Aprovação visual no Wii e cache velho (UI-06) seguem pendentes |
| - [ ] **UI-06** Migrar caches de ícone/capa obsoletos no dispositivo do usuário (ex.: `IGC.gxt`/`TGC.gxt` antigos) sem exigir apagar arquivo na mão. Por quê: a chave `IGC2` contorna um caso, mas não há versionamento geral de cache; usuário comum não apaga `.gxt`. Aceite: atualizar o pacote sobre instalação velha e ver arte nova sem intervenção manual. | M | [FEITO PARCIAL 2026-12-30] boot remove chaves obsoletas IGC/TGC.gxt (usb/sd, covers e covers/gc) sem tocar capas do usuário; versionamento geral dos 9 ícones e aceite no Wii seguem pendentes |
| - [ ] **UI-07** Tela de detalhe completa e honesta: capa, título oficial, ano, região, ID6/product code, caminho, tamanho, módulo que vai abrir e estado dele (presente/ausente/adaptado/fallback). Por quê: detalhe pobre faz o usuário descobrir o erro só depois de apertar A. Aceite: detalhe de um item por sistema conferido contra os arquivos reais. | M | [FEITO PARCIAL 2026-12-30] detalhe mostra módulo+presente/ausente, ID/product code com clip na coluna (não invade TAMANHO) e tamanho real (stat único na indexação; PS1 .cue soma trilhas .bin referenciadas); gênero/título oficial e conferência por sistema no Wii seguem pendentes |
| - [ ] **UI-08** Favoritos de verdade na UI: marcar/desmarcar, filtrar e ver prateleira de favoritos. Por quê: existe persistência (`favorites.txt`) e campo no `Game`, mas `source/main.c` diz "No favorites filter" e o botão Y virou detalhe/opções; recurso meio-ligado confunde. Aceite: favoritar, reiniciar, filtrar e lançar a partir dos favoritos. | M | [FEITO NESTA RODADA] favoritar/desfavoritar (Z na biblioteca, X/Z no detalhe) + filtro "só favoritos" no menu; Y na home abre biblioteca filtrada só-favoritos (bug de filtro invisível na UI corrigido 2026-12-30); [FEITO PARCIAL 2026-12-30 dashboards] card Favoritos focável na home (Baixo entra nos cards, A abre filtrado); prateleira vertical multi-fileira e aceite no Wii seguem [FALTA] |
| - [ ] **UI-09** Ordenação e filtros da biblioteca (nome, ano, região, favoritos, recentes, jogados por último) com persistência. Por quê: biblioteca grande sem ordenação é rolagem infinita; hoje a ordem é sistema+nome fixos em `library.c`. Aceite: trocar ordenação, reiniciar e manter; busca respeita o filtro. | M | [FEITO NESTA RODADA] ordenação nome/favoritos primeiro/ano persistida; região/recentes seguem [FEITO PARCIAL 2026-12-25] ordenação nome/favoritos/ano/**recentes primeiro** persistida; região [FEITO PARCIAL 2026-12-30 continuo] ordenação REGIAO+NOME persistida; aceite no Wii pendente |
| - [ ] **UI-10** Histórico "continuar jogando / recentes" na home, alimentado por lançamentos reais. Por quê: é o coração da home estilo Xbox; sem histórico, a fileira principal é só a ordem alfabética disfarçada. Aceite: lançar 3 jogos, reiniciar e ver os 3 na ordem certa. | M | [FEITO PARCIAL 2026-12-25] histórico real em `recents.txt` (gravado antes do handoff, revertido se o lançamento falhar, atômico com `.bak`, teto 32), ordenação "RECENTES PRIMEIRO" e selo no detalhe; [FEITO PARCIAL 2026-12-30 dashboards] card Continuar jogando focável lança o recente mais novo; fileira com vários recentes e aceite no Wii seguem [FALTA] |
| - [ ] **UI-11** Busca utilizável: teclado com acentos/espaço/apagar/limpar óbvios, resultado ao vivo, contagem e saída sem perder a seleção. Por quê: alfabeto atual é `A-Z0-9-` sem acento; título com acento ou `:` não é encontrável como o usuário digita. Aceite: buscar títulos com acento, número e hífen só com gamepad. | M | [FEITO 2026-12-25] busca dobra acento/pontuação dos dois lados (`include/text_fold.h`, executado em teste host): digitar ACAO/POKEMON/F ZERO acha "Ação"/"Pokémon"/"F-Zero"; contagem de resultados já existia; [2026-12-30 dashboards] busca global em todos os sistemas (wildcard SYSTEM_COUNT), aceite no Wii pendente |
| - [ ] **UI-12** Estados vazios e de erro desenhados por página (sem jogos, sem módulo, sem rede, sem capa, mídia removida), com próximo passo acionável. Por quê: tela vazia genérica não diz se falta pasta, formato ou módulo. Aceite: provocar cada estado e fotografar a mensagem + ação sugerida. | M | [FEITO PARCIAL 2026-12-25] busca sem resultado ganhou estado desenhado com próximo passo; biblioteca vazia/detalhe sem módulo já tinham. Fotografar cada estado segue [PRECISA DO WII FISICO] |
| - [ ] **UI-13** Indicadores de estado reais e legíveis: SD/USB montados, módulo presente, HID conectado, rede, relógio. Por quê: hoje há USB/SD pequenos na topbar; usuário não distingue "sem pendrive" de "pendrive sem jogos". Aceite: conectar/desconectar cada coisa e ver o indicador mudar sem reiniciar. | M | [PRECISA DO WII FISICO] |
| - [ ] **UI-14** Transições e animações sem tremor, sem salto de foco e sem custo de frame (troca de capa, troca de sistema, abrir detalhe/ajustes). Por quê: matriz antiga marcava animação de seleção como parcial; animação que engasga passa sensação de travamento. Aceite: vídeo curto navegando rápido em GX e VI sem stutter visível. | M | [FEITO PARCIAL 2026-12-25] linguagem de movimento única (ease-out cúbico): foco cresce com borda luminosa, fileira desliza, título desvanece, fanart faz crossfade (GX)/véu (VI), página fade+sweep, scroll de lista desliza. Vídeo no hardware segue [PRECISA DO WII FISICO] |
| - [ ] **UI-15** Sons de interface finais (navegar/confirmar/voltar/erro) com volume próprio e desligamento total. Por quê: `ui_sounds` é liga/desliga; som alto ou repetitivo cansa e erro sem som passa despercebido. Aceite: ouvir os 4 eventos, ajustar volume e desligar, persistindo após reiniciar. | P | [FEITO PARCIAL 2026-12-25] 4 eventos (navegar/confirmar/voltar/erro), volume em 5 níveis (desligado/25/50/75/100%) persistido em `ui_sound_volume`; ouvir no Wii segue pendente |
| - [ ] **UI-16** Primeira execução guiada (boas-vindas alcançável, escolha de tema/layout/renderizador, onde colocar jogos) sem prender quem já usa. Por quê: existe `PAGE_WELCOME`, mas o boot atual pula o assistente; usuário novo cai direto numa home vazia. Aceite: instalação limpa guiada até o primeiro jogo; instalação existente não é interrompida. | M | [FEITO PARCIAL 2026-12-30] sem settings.ini em USB nem SD o boot abre boas-vindas com tema/layout/renderizador/continuar em todos os controles e pastas de jogos; settings no dispositivo oposto ao boot.dol é lido (sem welcome indevido) e B/Start só focam CONTINUAR, sem salvar/sair acidental; sem mídia montada não aparece e aceite no Wii segue pendente |
| - [ ] **UI-17** Consistência de hints de botão em todas as páginas e layouts, refletindo o controle real (GC, Wiimote, HID). Por quê: hint que diz "Z" para quem está de Wiimote/HID ensina errado e já houve hint trocado na biblioteca. Aceite: tabela página × controle conferida na tela, sem hint de botão inexistente. | M | [FEITO PARCIAL 2026-12-25] hints traduzidos pelo último controle usado (Wiimote 1/2 e -/+, Classic +, GC, HID SELECT, teclado ENTER/ESC/F1/F2/F/Q/E), fiéis ao `input_map.h`; "-" honesto onde o controle não tem a ação (Wiimote solo sem menu/favorito, teclado sem detalhe — lacunas de input, não de hint). Conferência na tela segue pendente |
| - [ ] **UI-18** Revisão visual dos 6 temas (Violeta, Turquesa, Coral, Grafite, OLED, Clássico) sobre fanart clara e escura. Por quê: texto sobre capa clara pode sumir; tema bonito sobre fundo escuro pode falhar sobre arte clara. Aceite: fotos dos 6 temas com a mesma capa clara e a mesma escura, texto sempre legível. | P | [PRECISA DO WII FISICO] |
| - [ ] **UI-19** Tipografia anti-aliasing real (GX e VI), hierarquia Xbox/PS5, legível em CRT/480p. Por quê: fonte 1-bit mono serrilhava e acento de nome de jogo era dobrado para a letra base. Aceite: texto suave nos dois renderizadores, nomes acentuados corretos, sem custo de frame visível. | M | [FEITO PARCIAL 2026-12-25] cobertura 4-bit (16 níveis, hinting leve) regular+bold, 173 glifos (ASCII+Latin-1+pontuação), UTF-8 decodificado, medição proporcional com reticências reais; mesmo blend GX/VI. Custo no VI e legibilidade CRT seguem [PRECISA DO WII FISICO] |
| - [ ] **UI-20** Dashboards Aurora/Freestyle/PS4/PS5/Series: Guide/Control Center overlay glass, coverflow 7 capas com wrap+chips, cards focáveis, scrim adaptativo, tokens. Estudo em `docs/ESTUDO_DASHBOARDS.md` (UX replicada, sem assets proprietários). Aceite: navegar home/cards/Guide/coverflow/busca global em GX e VI no Wii físico, todos os controles. | G | [FEITO PARCIAL 2026-12-30] implementado + testes host; rodada contínua 1: view-model filtrado em cache (draw sem O(n) de match), prefetch de capas na busca global/favoritos, texto mínimo CRT elevado no welcome/busca; validação visual/hardware [PRECISA DO WII FISICO] |

## 2. Inputs (controles)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **IN-01** Navegação completa só com Wiimote (sem Nunchuk/Classic), incluindo busca, ajustes, capas, calibração e HID. Por quê: mapeamento em `source/input.c` existe, mas nunca foi aceito página a página no console. Aceite: roteiro completo sem tocar em outro controle. | P | [PRECISA DO WII FISICO] |
| - [ ] **IN-02** Navegação completa só com controle GameCube nas 4 portas, incluindo stick e gatilhos. Por quê: PAD é caminho separado do WPAD/HID e pode divergir em repeat/deadzone. Aceite: mesmo roteiro nas portas 1 e 2, sem direção fantasma. | P | [PRECISA DO WII FISICO] |
| - [ ] **IN-03** Suporte explícito a Classic Controller / Classic Pro e Nunchuk (stick, botões, gatilhos) no frontend. Por quê: `input.c` só lê botões do Wiimote; expansão conectada hoje não navega como o usuário espera. Aceite: navegar e confirmar/voltar com Classic e com Nunchuk. | M | [FEITO NESTA RODADA] Classic/Nunchuk lidos (botões, sticks, gatilhos) via bits de expansão do WPAD |
| - [ ] **IN-04** Microntek 0079:0006 validado ponta a ponta no frontend: todos os botões, D-pad, analógicos, desconectar/reconectar sem travar. Por quê: é o controle de referência do projeto (R10) e segue pendente em `TESTES_WII.md`. Aceite: evidência R10 preenchida com VID/PID e reconexão. | P | [PRECISA DO WII FISICO] |
| - [ ] **IN-05** Twin USB 0810:0001 com relatório real capturado, perfil criado a partir dele e dois pads testados. Por quê: hoje não há mapa comprovado e o código deliberadamente não inventa bytes (R11); sem captura, é promessa. Aceite: relatório bruto arquivado, perfil versionado e os dois pads navegando. | M | [PRECISA DO WII FISICO] |
| - [ ] **IN-06** Pelo menos um gamepad HID genérico fora dos dois de referência, só pelo descritor (sem `controller.ini`). Por quê: "HID universal" testado só nos fixtures conhecidos não prova universalidade. Aceite: controle novo navega sem perfil manual; diagnóstico mostra origem "descritor". | M | [PRECISA DO WII FISICO] |
| - [ ] **IN-07** Deixar explícito na UI e nos docs o que **não** funciona: XInput/proprietário sem interface HID, Bluetooth genérico, receptor que exige inicialização especial. Por quê: usuário compra controle Xbox/PS esperando funcionar e culpa o frontend. Aceite: tela de diagnóstico e manual dizem o limite antes da compra/teste. | P | [FEITO PARCIAL 2026-12-25] tela HID diz "NAO FUNCIONA: XINPUT SEM HID, BLUETOOTH GENERICO, RECEPTOR ESPECIAL"; manual/guia segue DC-06 |
| - [ ] **IN-08** Remapeamento de botões por sistema e por jogo, com tela de captura "aperte o botão". Por quê: matriz antiga marca remapeamento como pendente; cada emulador tem convenção própria. Aceite: remapear, reiniciar, lançar e o módulo respeitar (ou declarar onde não respeita). | G | [FEITO PARCIAL 2026-12-30] remapeamento global/sistema/jogo + captura; aceite Wii [FALTA] |
| - [ ] **IN-09** Deadzone e sensibilidade de analógico configuráveis, com valor padrão que não anda sozinho em controle gasto. Por quê: limiar fixo de 55 em `input.c` não serve para todo stick; drift vira navegação fantasma. Aceite: controle com drift leve parado na home por 5 min sem mover foco. | M | [FEITO NESTA RODADA] deadzone configurável em Opções Gerais (15-80, padrão 45) |
| - [ ] **IN-10** Repeat de direção calibrado (atraso inicial e velocidade) igual em D-pad, stick GC, Wiimote e HID. Por quê: repeat atual é fixo (22 frames + a cada 6) e pode ser lento em lista grande ou rápido demais em ajustes. Aceite: atravessar biblioteca grande e ajustar valor fino sem overshoot. | P | [PRECISA DO WII FISICO] |
| - [ ] **IN-11** Multiplayer de navegação: segundo controle não rouba foco nem confirma sozinho; troca de controle no meio do uso é segura. Por quê: `input.c` soma os 4 ports num bitmask só; dois controles apertando juntos podem gerar ação dupla. Aceite: dois controles ativos sem confirmação dupla nem direção presa. | M | [PRECISA DO WII FISICO] |
| - [ ] **IN-12** Reconexão HID/USB sem reiniciar o frontend e sem congelar a UI durante enumeração. Por quê: enumeração IOS pode bloquear; UI congelada parece crash. Aceite: desplugar/replugar 10 vezes navegando, sem freeze maior que um piscar. | M | [PRECISA DO WII FISICO] |
| - [ ] **IN-13** Diagnóstico HID completo e legível: VID/PID, interface, endpoint, report ID, perfil, MultiIn, contadores, botões/eixos ao vivo por porta. Por quê: tela existe, mas aceite R17 pede leitura real com Microntek e Twin separados. Aceite: fotos do diagnóstico com cada controle, valores batendo com o apertado. | P | [PRECISA DO WII FISICO] |
| - [ ] **IN-14** Criação assistida de perfil `controller.ini` a partir da tela de diagnóstico (capturar botões/eixos e salvar). Por quê: hoje criar perfil é editar INI na mão com índices de byte; usuário comum não faz. Aceite: controle desconhecido vira perfil salvo só pelo Wii e volta a funcionar após reiniciar. | G | [FEITO PARCIAL 2026-12-30] perfil HID assistido salva controller.ini; aceite Wii [FALTA] |
| - [ ] **IN-15** HID dentro de cada módulo adaptado (USB Loader GX, WiiSXRX/WiiSX, SNES9x GX, FCE Ultra GX, VBA GX, WiiMC, YAWM), sem fallback disfarçado. Por quê: HID do frontend não atravessa a troca de DOL (R12/R22); manifesto precisa dizer adaptado × fallback por módulo. Aceite: por módulo, navegar com HID e registrar SHA do DOL testado. Progresso host: manifesto/gate anti-fallback-disfarçado prontos; WiiMC: preferência `media_hid` agora honrada em partição usbN/sdN e no navegador, snapshot de reprodução respeita `media_hid=0`, detach HID na saída; testes host em `tools/test_wiimc_hid_bugs.py`. Navegação HID por módulo continua sem prova física. | G | [PRECISA DO WII FISICO] |
| - [ ] **IN-16** Atalho de recuperação sempre alcançável (forçar VI, sair de tela travada, voltar ao HBC/Priiloader) documentado e testado com cada tipo de controle. Por quê: B segurado/B+START só ajuda quem sabe e cujo controle responde. Aceite: recuperar de GX quebrado usando Wiimote, GC e HID. | P | [PRECISA DO WII FISICO] |
| - [ ] **IN-17** HID genérico dentro dos jogos de Wii via módulo Brainslug próprio (`integrations/brainslug_hid`, baseado no wup-028-bslug MIT): gamepad HID vira PAD GameCube em jogo com suporte a GC lançado pelo USB Loader GX com alternative DOL. Por quê: menu HID não atravessa a troca de DOL; é o pedido do Maicon de 2026-12-25. Aceite: compilar o `.mod` com devkitPPC, gerar layout com `tools/brainslug_pack.py`, jogar com HID genérico + Microntek, replug e 2 pads, evidência registrada; depois opção por jogo na UI do frontend preparando os arquivos. | G | [PRECISA DO WII FISICO] módulo+mapeamento+empacotamento feitos e testados no host (`tools/test_brainslug_hid.py`); `.mod` não compilado nesta rodada (sem toolchain PPC local) e nada provado no console |
| - [ ] **IN-18** Emulação Wiimote+Nunchuk e Classic dentro dos jogos pelo mesmo módulo Brainslug HID, alternando pelo Select segurado (≥800 ms; toque = Z/Minus), com pointer IR absoluto no stick direito e shake sintético L3/R3 — modelos Fakemote/GC2Wiimote/ProMote, hooks WPAD opcionais (`symbols/wpad.xml` do netslug MIT). Por quê: jogo só-Wiimote não enxerga PAD; pedido do Maicon de 2026-12-25. Aceite: no Wii físico, jogo só-Nunchuk jogável, jogo Classic jogável, ciclo de modos pelo Select, coexistência com Wiimote real e replug voltando ao GC, evidência registrada. | G | [PRECISA DO WII FISICO] mapeamentos+gesto testados no host (`tools/test_brainslug_hid.py`); `.mod` não compilado (sem toolchain PPC) e nada provado no console |

## 3. Vídeo / CRT

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **VD-01** GX como padrão validado em CRT composto, componente 480i e 480p, e LCD/HDMI via adaptador. Por quê: GX já quebrou antes (rosa/preto, tela preta) com CI verde; padrão novo exige prova em cada saída. Aceite: foto por saída com home legível e sem corte. | M | [PRECISA DO WII FISICO] |
| - [ ] **VD-02** Fallback VI/YUYV com qualidade e desempenho aceitáveis quando GX falha ou é desligado. Por quê: fallback que engasga ou borra tudo não é rede de segurança, é punição. Aceite: navegar biblioteca cheia em VI sem stutter que atrapalhe e texto legível. | M | [PRECISA DO WII FISICO] |
| - [ ] **VD-03** Migração `video_backend_v2` testada sobre instalações antigas (VI forçado, GX opt-in, sem settings). Por quê: migração errada troca o renderizador de quem já tinha ajuste fino ou volta a quebrar quem fugiu do GX. Aceite: três instalações de partida chegam ao renderizador esperado e preservam escolha explícita posterior. | P | [PRECISA DO WII FISICO] |
| - [ ] **VD-04** Matriz de padrões do frontend: AUTO, NTSC, PAL50, PAL60, PAL-M, com confirmar/reverter em 10 s funcionando mesmo perdendo sincronismo. Por quê: PAL-M errado é tela preta; reverter é o que separa ajuste de brick visual. Aceite: forçar padrão incompatível e ver retorno automático sem tocar no controle. | M | [PRECISA DO WII FISICO] |
| - [ ] **VD-05** 240p/288p e 480i/576i/480p do frontend sem aplicar progressivo em CRT interlaçada nem interlaçado onde o usuário pediu nativo. Por quê: matriz antiga marca modos como parciais; erro aqui pode não dar imagem. Aceite: cada modo fotografado/medido na TV que o suporta, com retorno seguro. | M | [PRECISA DO WII FISICO] |
| - [ ] **VD-06** Calibração completa (posição X/Y, largura, altura, modo) com mira de teste, passo fino e reset. Por quê: calibrar sem mira é chute; overscan de CRT varia muito. Aceite: mira mostra bordas/círculo/grade e o ajuste persiste após reiniciar. | M | [FEITO PARCIAL 2026-12-30] mira CRT borda/círculo/grade; aceite Wii [FALTA] |
| - [ ] **VD-07** Área segura (safe area) respeitada em 4:3 e 16:9 em todas as páginas, incluindo hints e topbar. Por quê: canvas lógico 640×480 não garante que CRT com overscan mostre as bordas. Aceite: fotos 4:3/16:9 sem texto cortado em nenhuma página. | M | [PRECISA DO WII FISICO] |
| - [ ] **VD-08** Proporção correta de capas e tiles em 4:3 e 16:9 (sem esticar capa, sem tile oval). Por quê: layout consistente 4:3/16:9 é parcial na matriz antiga; capa esticada destrói o visual Xbox. Aceite: mesma biblioteca fotografada nas duas proporções com capas íntegras. | M | [PRECISA DO WII FISICO] |
| - [ ] **VD-09** FORCAR VI 704 validado: liga/desliga, efeito real na largura, interação com calibração e com GX. Por quê: `docs/CRT_VI704.md` descreve, mas efeito depende da TV e do backend; promessa sem medição vira placebo ou corte. Aceite: antes/depois fotografado na mesma CRT, com e sem GX. | P | [PRECISA DO WII FISICO] |
| - [ ] **VD-10** Geometria por jogo/módulo (240p × 480i, largura/posição) realmente aplicada nos núcleos adaptados e declarada onde não aplica. Por quê: calibração do frontend não viaja para outro DOL; usuário ajusta e nada muda no jogo. Aceite: por núcleo, mudar geometria e ver diferença no jogo, ou aviso explícito de não suporte. | G | [PRECISA DO WII FISICO] |
| - [ ] **VD-11** Padrão de TV por módulo e por jogo (HERDAR/AUTO/NTSC/PAL50/PAL60/PAL-M) aplicado sem tela preta e sem herdar errado. Por quê: herança global→sistema→jogo é fácil de inverter; jogo Wii que troca VI internamente não é garantido. Aceite: matriz módulo × padrão com resultado registrado, incluindo o que não é garantido. | G | [PRECISA DO WII FISICO] |
| - [ ] **VD-12** Deflicker, dithering e filtros por sistema com efeito visível e padrão sensato em CRT e LCD. Por quê: opção que não muda nada (ou borra tudo) quebra confiança nos ajustes. Aceite: antes/depois por opção nos sistemas que a expõem. | M | [PRECISA DO WII FISICO] |
| - [ ] **VD-13** Sem flicker/cintilação insuportável de texto fino e linhas de 1 px em 480i. Por quê: UI moderna com hairlines e fonte pequena pode tremer em CRT interlaçada. Aceite: vídeo/foto de ajustes e biblioteca em 480i composto com texto estável. | M | [PRECISA DO WII FISICO] |
| - [ ] **VD-14** Troca de renderizador e de modo de vídeo em runtime sem precisar reiniciar e sem perder estado (seleção, página, busca). Por quê: testar GX × VI hoje pode custar o contexto do usuário. Aceite: alternar nos ajustes e voltar exatamente onde estava. | M | [FALTA] |
| - [ ] **VD-15** Modo de recuperação de vídeo acionável na inicialização (combinação de botões / arquivo flag) que força AUTO + VI + calibração padrão. Por quê: matriz antiga marca recuperação como pendente; sem ela, ajuste errado exige editar arquivo no PC. Aceite: quebrar o vídeo de propósito e recuperar só pelo Wii. | M | [FEITO PARCIAL 2026-12-30 continuo] flag maizo/recovery.txt (USB ou SD) força VI+AUTO+calibração padrão no boot com aviso e se apaga; combinação de botões e aceite no Wii pendentes |
| - [ ] **VD-16** Não prometer o que não controla: textos da UI/docs distinguem vídeo do frontend, do menu do módulo e do jogo. Por quê: `docs/CRT_VI704.md` e `MODULE_COMPATIBILITY.md` já alertam, mas a UI precisa dizer isso onde o usuário ajusta. Aceite: cada ajuste de vídeo rotulado com seu alcance real. | P | [FALTA] |

## 4. Capas / metadados / biblioteca

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **CP-01** Resolução de capa Wii/GC por ID6 real do disco (ISO/WBFS/CISO) com região/idioma e fallback ordenado 2D/3D/completa. Por quê: ID errado baixa capa de outro jogo; CISO e header inválido já exigem cuidado em `library.c`. Aceite: biblioteca mista com capa certa por jogo, incluindo nome de pasta enganoso. | M | [PRECISA DO WII FISICO] |
| - [ ] **CP-02** Resolução de capa de clássicos (PS1/SNES/NES/GBA/GB) além do nome exato: normalização de título, região, revisão, disco 1/2 e hacks/traduções declarados. Por quê: matching exato falha no nome real da ROM do usuário e a capa some sem explicação. Aceite: conjunto de ROMs com nomes variados com taxa de acerto registrada e falhas explicadas. | G | [FALTA] |
| - [ ] **CP-03** Capas para mídia e homebrews (poster do filme, ícone/`icon.png` do app, arte própria do usuário). Por quê: sistemas sem provedor público hoje ficam com placeholder; homebrew tem ícone próprio que deveria aparecer. Aceite: filme e homebrew com arte própria na biblioteca e no detalhe. | M | [FALTA] |
| - [ ] **CP-04** Placeholder bonito e informativo por sistema quando não há capa (título legível, sistema, região), nunca tile vazio ou arte de outro jogo. Por quê: placeholder ruim faz biblioteca sem capa parecer quebrada. Aceite: biblioteca sem nenhuma capa ainda navegável e identificável só pelos tiles. | P | [PRECISA DO WII FISICO] |
| - [ ] **CP-05** Cache de capas robusto: validação de integridade, capa corrompida/truncada detectada e refeita, sem crash e sem tile preto eterno. Por quê: detecção de corrupção é parcial segundo `RELEASE_V1_0_ACCEPTANCE.md`; FAT interrompido gera arquivo meio-escrito. Aceite: corromper `.gxt` de propósito e ver recuperação automática. | M | [FEITO PARCIAL 2026-12-30] .gxt corrompido vira .bad e refaz; aceite Wii [FALTA] |
| - [ ] **CP-06** Biblioteca grande (perto do limite de 1500 itens) sem travar indexação, navegação ou memória. Por quê: `MAIZO_MAX_GAMES` é teto silencioso; passar dele some jogo sem aviso. Aceite: biblioteca sintética grande indexada, contagem conferida e aviso claro se truncar. | M | [PRECISA DO WII FISICO] |
| - [ ] **CP-07** Indexação incremental com progresso honesto, cancelável e retomável, sem reler tudo a cada boot quando nada mudou. Por quê: índice para abertura rápida é parcial; esperar varredura completa a cada ligação cansa. Aceite: segundo boot visivelmente mais rápido e contagem igual; mudar um arquivo atualiza só o necessário. | G | [FEITO PARCIAL 2026-12-30] índice incremental c/ checksum, progresso, cancelável; aceite Wii [FALTA] |
| - [ ] **CP-08** Pastas e formatos reais do usuário: subpastas profundas, nomes com acento/espaço/parênteses, ZIP de ROM, multi-disco, `game.iso`/`disc2.iso`. Por quê: coleção real não é a pasta limpa do teste; profundidade é limitada a 8 e nome longo a 512. Aceite: árvore bagunçada de teste com tudo que deve aparecer aparecendo uma vez só. | M | [PRECISA DO WII FISICO] |
| - [ ] **CP-09** Duplicados tratados: mesmo jogo em SD e USB, mesmo arquivo em duas pastas, BIN com CUE, ISO e WBFS do mesmo título. Por quê: duplicado polui prateleira e favorito/perfil podem apontar para a cópia errada. Aceite: regra de duplicado documentada e visível na UI, sem sumir jogo legítimo. | M | [FEITO PARCIAL 2026-12-30] duplicados marcados no detalhe, nada some; aceite Wii [FALTA] |
| - [ ] **CP-10** Metadados completos por jogo: título oficial, ano, região, empresa, gênero, jogadores, descrição curta quando houver fonte legal. Por quê: matriz antiga marca ano/empresa/gênero como pendente; detalhe sem metadado é só capa grande. Aceite: detalhe preenchido por sistema a partir de fonte offline documentada. | G | [FALTA] |
| - [ ] **CP-11** Database offline atualizável e versionada (GameTDB Wii/GC + `titles.tsv`), com data/fonte visíveis e importação No-Intro/Redump testada. Por quê: snapshot envelhece e matching exato sem ferramenta vira trabalho manual. Aceite: importar DAT de exemplo e ver títulos/anos aplicados; versão da base visível nos ajustes. | M | [FALTA] |
| - [ ] **CP-12** Identidade de ROM clássica por header/product code/CRC quando viável, sem hashear arquivo gigante no Wii. Por quê: nome de arquivo é fraco; header interno já é lido parcialmente e pode resolver capa/metadado. Aceite: ROM renomeada ainda encontra capa/metadado ou explica por que não. | G | [FALTA] |
| - [ ] **CP-13** Central de capas clara: por sistema, total/prontas/faltantes, fonte, tipo de arte, região, modo (faltantes/atualizar/um jogo/repetir falhas). Por quê: opção poderosa sem contagem confiável faz baixar tudo de novo ou nada. Aceite: contagens conferidas contra os arquivos antes e depois de baixar. | M | [PRECISA DO WII FISICO] |
| - [ ] **CP-14** Escolher/trocar capa de um jogo específico (outra região, outro tipo, arquivo local) e travar contra sobrescrita em lote. Por quê: download em lote acerta a maioria e erra justamente o jogo favorito. Aceite: trocar uma capa, rodar lote "atualizar" e a escolha permanecer. | M | [FALTA] |
| - [ ] **CP-15** Limpeza de cache órfão (capa de jogo removido, ícone velho, `.part` abandonado) com confirmação e espaço liberado. Por quê: cache só cresce em pendrive pequeno e arquivo parcial confunde diagnóstico. Aceite: remover jogos, limpar e conferir espaço/arquivos. | P | [FEITO PARCIAL 2026-12-30] limpeza órfão 2 toques no Guide; aceite Wii [FALTA] |
| - [ ] **CP-16** Ferramenta externa de capas (Android/PC, `tools/cover_sync.py`) com o mesmo resultado do download nativo e documentação coerente. Por quê: dois caminhos gerando cache diferente viram suporte impossível. Aceite: mesmo jogo convertido fora e dentro do Wii com arte equivalente e intercambiável. | M | [FALTA] |

## 5. Lançamento por sistema

Regra geral desta seção: "abrir o menu do módulo" não é lançar. Lançar é o
jogo/mídia rodando, com controle respondendo, e um caminho de saída/retorno
conhecido. Contrato de argv no host (`tools/test_launch_args.py`) é
necessário, mas não fecha nenhum item abaixo sozinho.

### 5.1 Wii (USB Loader GX)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **WI-01** Jogo Wii WBFS abre direto pelo ID6, sem cair no menu do USB Loader GX. Por quê: relato real em `FINAL_CANDIDATE_QA.md` é exatamente o contrário (R05). Aceite: vídeo do clique na capa até o jogo, com ID/IOS/porta registrados. | M | [PRECISA DO WII FISICO] |
| - [ ] **WI-02** Jogo Wii ISO (e split/`wbfs` em subpasta) abre direto, com ID lido do header e não do nome. Por quê: nome bonito sem `[ID6]` já enganou o scanner antes. Aceite: ISO renomeada abre o jogo certo ou erro explícito antes da troca de DOL. | M | [PRECISA DO WII FISICO] |
| - [ ] **WI-03** Seleção de IOS/cIOS e porta USB (0/1/ambas) aplicada de verdade, com erro compreensível quando a cIOS não existe. Por quê: frontend não supre cIOS ausente; usuário precisa saber se é IOS, porta ou formato. Aceite: trocar IOS/porta e ver efeito; IOS inválida gera mensagem acionável, não tela preta. | M | [PRECISA DO WII FISICO] |
| - [ ] **WI-04** Opções por jogo Wii além de IOS/porta que o loader realmente aceita (ex.: vídeo, idioma, cheat, retorno) ou declaração de não suporte. Por quê: perfil por jogo Wii hoje é magro perto do que usuário de USB Loader GX espera. Aceite: cada opção exposta muda o lançamento ou não é exposta. | G | [FALTA] |
| - [ ] **WI-05** Retorno de jogo Wii ao Maizo (ou ao HBC/Priiloader) documentado por caminho real, sem prometer o que o loader/jogo controla. Por quê: `FINAL_CANDIDATE_QA.md` alerta que retorno universal não é garantível pelo frontend. Aceite: sair de 3 jogos diferentes e registrar onde cai cada um. | M | [PRECISA DO WII FISICO] |
| - [ ] **WI-06** HID navegando no menu do USB Loader GX adaptado e Wiimote/GC sem regressão. Por quê: matriz antiga marca isso parcial; menu sem controle é beco sem saída. Aceite: navegar e lançar pelo menu só com HID. | M | [PRECISA DO WII FISICO] |
| - [ ] **WI-07** Jogo Wii em SD e em USB, com módulo em SD e em USB (4 combinações) sem caminho presumido errado. Por quê: resolução de DOL tenta USB antes de SD; combinação cruzada é onde autoboot quebra. Aceite: matriz 2×2 lançando o mesmo jogo. | M | [PRECISA DO WII FISICO] |

### 5.2 GameCube (MaizoGameCube — padrão permanente desde 2026-12-25; Nintendont stock só fallback legado, ver docs/MAIZOGAMECUBE.md)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **GC-01** ISO GameCube abre direto via NIN_CFG em argv, sem cair no menu do Nintendont. Por quê: relato real é menu em vez de jogo (R06). Aceite: vídeo capa→jogo em SD e em USB, com `maizo-launch.txt` conferido. | M | [PRECISA DO WII FISICO] |
| - [ ] **GC-02** `nincfg.bin` sincronizado sem destruir configuração pessoal prévia do Nintendont (idioma, controles, opções não expostas). Por quê: sincronizar sobrescrevendo raiz já foi risco documentado; perder config do usuário é defeito grave. Aceite: config prévia com valores próprios sobrevive a abrir ajustes e lançar jogo. | M | [PRECISA DO WII FISICO] |
| - [ ] **GC-03** Formatos GC reais: ISO, GCM, CISO, `game.iso`/`disc2.iso`, multi-disco e troca de disco. Por quê: listar formato que não lança é pior que não listar. Aceite: um exemplo de cada formato lançando, ou removido da biblioteca com aviso. | M | [PRECISA DO WII FISICO] |
| - [ ] **GC-04** Opções GC aplicadas: memory card emulada/multi, widescreen, cheats, skip IPL, vídeo, native SI, remove limit, escala/posição. Por quê: opção no Maizo que o Nintendont ignora é mentira de UI. Aceite: ligar/desligar cada uma e observar efeito ou remover a opção. | M | [PRECISA DO WII FISICO] |
| - [ ] **GC-05** Saves GC gerenciáveis (ver, copiar, apagar, backup da memory card emulada) sem corromper. Por quê: matriz antiga marca saves como pendente; save é o bem mais valioso do usuário. Aceite: backup e restauração de save real conferidos no jogo. | G | [FALTA] |
| - [ ] **GC-06** Controles no jogo GC: GC nativo, HID via `controller.ini`, Wiimote/Classic conforme Nintendont, 1–4 jogadores. Por quê: frontend navegar não prova controle dentro do jogo. Aceite: partida com cada tipo e dois jogadores simultâneos. | M | [PRECISA DO WII FISICO] |
| - [ ] **GC-08** MaizoGameCube como motor padrão validado: DOL em `apps/MaizoGameCube`, autoboot direto, perfil por jogo e retorno, sem cair no Nintendont stock. Por quê: troca permanente feita em 2026-12-25 sem prova em hardware. Aceite: roteiro de docs/MAIZOGAMECUBE.md executado e registrado. | M | [PRECISA DO WII FISICO] resolução por camadas prefere dispositivo do jogo sem deixar stock vencer MaizoGameCube e `gc_engine=` registra fallback legado honestamente; fonte vendorizada em vendor/MaizoGameCube (overlay @35a6a0b9 + kernel @c683db30) compilando offline pelo build_all.py desde 2026-12-25; hardware pendente |
| - [ ] **GC-07** Saída do Nintendont (combo de botões) voltando a lugar conhecido e relançando outro jogo sem reiniciar o console. Por quê: retorno é metade do aceite R06. Aceite: lançar, sair, lançar outro, três ciclos seguidos. | P | [PRECISA DO WII FISICO] |

### 5.3 PlayStation 1 (WiiSXRX / WiiSX)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **PS-01** BIN/CUE abre direto com imagem, som e controle, sem tela preta. Por quê: é o aceite R07 e PS1 é o núcleo mais sensível a BIOS/vídeo/áudio. Aceite: vídeo de gameplay com áudio, núcleo e opções registrados. | M | [PRECISA DO WII FISICO] |
| - [ ] **PS-02** CUE com múltiplas trilhas, nomes com espaço/acento e trilha ausente gerando erro claro antes de lançar. Por quê: `ps1_cue.c` valida, mas só o console prova o conjunto CUE+arquivos reais. Aceite: CUE multi-trilha roda; CUE quebrado explica qual arquivo falta. | P | [PRECISA DO WII FISICO] |
| - [ ] **PS-03** Formatos listados mas não validados (CHD, M3U, PBP, IMG) ou suportados de verdade ou fora da biblioteca com aviso. Por quê: `library.c` lista e `launch_args.c` bloqueia CHD/M3U; listar para bloquear frustra. Aceite: cada extensão ou lança ou não aparece como jogável. | M | [FEITO PARCIAL 2026-12-25] CHD/M3U fora da biblioteca (eram listados e bloqueados no lançamento); PBP/IMG seguem listados sem validação [FALTA] |
| - [ ] **PS-04** BIOS: detectar presença/ausência, orientar onde colocar sem distribuir BIOS, e comportamento sem BIOS declarado. Por quê: PS1 sem BIOS é a causa clássica de "não abre" e o projeto não pode bundlar BIOS. Aceite: sem BIOS, mensagem útil; com BIOS do usuário, jogo abre. | M | [FEITO PARCIAL 2026-12-30 continuo] detalhe PS1 detecta scph1001.bin nos caminhos WiiSX/WiiSXRX e orienta onde colocar, sem distribuir BIOS; abrir no Wii segue pendente |
| - [ ] **PS-05** Opções PS1 aplicadas nos dois núcleos (WiiSXRX e WiiSX 4.2.2): CPU/dynarec, frameskip, áudio, 240p nativo, vídeo, proporção, deflicker, dither, FPS. Por quê: dois núcleos com contratos diferentes dobram a chance de opção ignorada. Aceite: matriz opção × núcleo com efeito observado ou opção escondida. | G | [PRECISA DO WII FISICO] |
| - [ ] **PS-06** Multi-disco PS1: trocar de disco no meio do jogo e save/memory card persistente por jogo. Por quê: RPG de 3 discos sem troca é jogo pela metade. Aceite: trocar disco num jogo real e continuar do save. | G | [PRECISA DO WII FISICO] |
| - [ ] **PS-07** Controle analógico e vibração quando o núcleo/controle suportam, e mapeamento PS1 sensato em GC/HID/Wiimote. Por quê: jogo analógico com D-pad apenas é experiência quebrada. Aceite: jogo analógico respondendo ao stick nos controles suportados. | M | [PRECISA DO WII FISICO] |

### 5.4 SNES (Snes9x GX)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **SN-01** ROM SNES (SFC/SMC/FIG/ZIP) abre direto no jogo, sem menu do emulador. Por quê: autoboot por argv precisa prova no DOL real (parte de R08). Aceite: um exemplo por extensão lançando. | P | [PRECISA DO WII FISICO] |
| - [ ] **SN-02** Vídeo SNES 240p/224p centrado e com largura certa em CRT, sem cortar laterais nem esticar. Por quê: geometria SNES já exigiu patch específico de quad; CRT é o juiz. Aceite: foto de jogo 224p e 239p com bordas conferidas. | M | [PRECISA DO WII FISICO] |
| - [ ] **SN-03** Opções SNES expostas só as que o núcleo consome (vídeo, áudio, filtro, overscan) com perfil por jogo. Por quê: hoje SNES tem poucas linhas reais e risco de opção decorativa. Aceite: cada opção muda o jogo ou sai da tela. | M | [FALTA] |
| - [ ] **SN-04** Save state / SRAM persistente e gerenciável, sem perder ao trocar de ROM ou atualizar módulo. Por quê: progresso perdido apaga confiança no frontend inteiro. Aceite: salvar, reiniciar console, continuar. | M | [PRECISA DO WII FISICO] |
| - [ ] **SN-05** Dois jogadores e HID dentro do Snes9x GX adaptado. Por quê: SNES é sistema de sofá; um jogador só é metade do valor. Aceite: partida 2P com combinações GC/HID/Wiimote. | M | [PRECISA DO WII FISICO] |

### 5.5 NES (FCE Ultra GX)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **NE-01** ROM NES/FDS/UNF/ZIP abre direto, com FDS pedindo disco/BIOS de forma compreensível quando aplicável. Por quê: FDS sem orientação parece ROM quebrada. Aceite: NES comum e FDS com comportamento registrado. | P | [PRECISA DO WII FISICO] |
| - [ ] **NE-02** Paleta, overscan, proporção e 240p NES corretos em CRT e LCD. Por quê: NES cortado nas bordas esconde HUD e vida do jogador. Aceite: foto de jogo com HUD nas bordas sem corte. | M | [PRECISA DO WII FISICO] |
| - [ ] **NE-03** Zapper/ponteiro Wiimote quando o núcleo suportar, ou declaração clara de não suporte. Por quê: jogo de pistola sem pistola precisa ser avisado antes. Aceite: jogo Zapper jogável ou aviso prévio na biblioteca/detalhe. | M | [PRECISA DO WII FISICO] |
| - [ ] **NE-04** Save state/SRAM NES persistente e perfil por jogo aplicado. Por quê: mesmo risco dos outros núcleos GX. Aceite: salvar e continuar após reiniciar. | P | [PRECISA DO WII FISICO] |
| - [ ] **NE-05** HID e 2 jogadores dentro do FCE Ultra GX adaptado. Por quê: parte do aceite HID universal por módulo. Aceite: partida 2P com HID navegando menu e jogando. | M | [PRECISA DO WII FISICO] |

### 5.6 GBA (VBA GX)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **GBA-01** ROM GBA abre direto, sem confundir com GB/GBC na mesma pasta `vbagx/roms`. Por quê: GBA e GB compartilham raiz e núcleo; classificação errada põe jogo na prateleira errada. Aceite: pasta mista separada corretamente nas duas prateleiras. | P | [PRECISA DO WII FISICO] |
| - [ ] **GBA-02** Escala/proporção GBA (3:2) sem distorção, com opção de borda/filtro e leitura confortável em CRT e LCD. Por quê: GBA esticado para 4:3 fica feio e texto pequeno ilegível. Aceite: fotos nas escalas oferecidas sem deformação. | M | [PRECISA DO WII FISICO] |
| - [ ] **GBA-03** Save GBA (SRAM/Flash/EEPROM conforme jogo) persistente, incluindo jogos problemáticos conhecidos. Por quê: tipo de save errado é o bug clássico de GBA. Aceite: salvar em jogos de tipos diferentes e continuar após reiniciar. | M | [PRECISA DO WII FISICO] |
| - [ ] **GBA-04** BIOS GBA opcional detectada/orientada sem distribuição, e relógio RTC quando o jogo usa. Por quê: jogo com relógio sem RTC quebra evento interno silenciosamente. Aceite: jogo RTC com hora avançando ou limitação declarada. | M | [FALTA] |
| - [ ] **GBA-05** HID dentro do VBA GX adaptado e saída/retorno sem perder save. Por quê: fechar no susto não pode custar progresso. Aceite: jogar, sair pelo caminho normal, voltar e save intacto. | P | [PRECISA DO WII FISICO] |

### 5.7 GB / GBC (VBA GX)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **GB-01** ROM GB/GBC/SGB abre direto na prateleira certa, com GBC colorido e GB monocromático com paleta sensata. Por quê: cor errada ou prateleira errada é o defeito visível desse sistema. Aceite: um GB, um GBC e um SGB lançando com cor esperada. | P | [PRECISA DO WII FISICO] |
| - [ ] **GB-02** Escala inteira/proporção GB sem borrão excessivo e sem corte, em CRT e LCD. Por quê: pixel art pequena sofre mais com escala fracionária. Aceite: fotos das escalas sem shimmer ao rolar a tela do jogo. | M | [PRECISA DO WII FISICO] |
| - [ ] **GB-03** Save GB/GBC persistente e troca de paleta por jogo salva no perfil. Por quê: paleta é preferência pessoal e save é sagrado. Aceite: trocar paleta, salvar, reiniciar e manter os dois. | P | [PRECISA DO WII FISICO] |
| - [ ] **GB-04** Super Game Boy: bordas/paletas quando suportado ou limitação declarada no detalhe. Por quê: SGB listado sem recurso SGB é promessa vazia. Aceite: jogo SGB com borda/paleta ou aviso prévio. | M | [FALTA] |
| - [ ] **GB-05** HID dentro do VBA GX para GB/GBC e retorno seguro ao Maizo. Por quê: mesmo DOL do GBA, mas aceite é por sistema. Aceite: navegar menu do núcleo e jogar só com HID. | P | [PRECISA DO WII FISICO] |

### 5.8 Mídia (WiiMC-SSLC)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **MD-01** Vídeo AVI e MP4 compatíveis reproduzem direto da capa, com imagem e som, sem travar. Por quê: é o aceite R09 e o WiiMC adaptado já deu DSI real. Aceite: dois vídeos completos (início/meio/fim) com núcleo e SHA registrados. | M | [PRECISA DO WII FISICO] |
| - [ ] **MD-02** Matriz honesta de formatos/codecs (MKV, MOV, FLV, MPG, VOB, WMV, MP3, OGG, FLAC, WAV, AAC, M4A) : toca, toca mal ou não toca. Por quê: `library.c` lista 16 extensões; listar não é reproduzir. Aceite: tabela por formato com arquivo de teste e resultado. | M | [PRECISA DO WII FISICO] |
| - [ ] **MD-03** DSI do WiiMC adaptado reproduzido, mapeado no ELF exato (addr2line) e corrigido, ou adaptado removido do caminho padrão com aviso. Por quê: crash conhecido sem causa é o maior bloqueador de mídia. Aceite: stack trace resolvido e mesmo roteiro sem crash, ou decisão documentada. | G | [FALTA] |
| - [ ] **MD-04** Modo direto × navegador, WiiMC original × adaptado: padrão seguro e escolha informada na UI. Por quê: usuário não sabe que "com HID" pode ser o caminho que crasha. Aceite: instalação nova cai no caminho estável; experimental rotulado como experimental. Progresso host: instalação nova (sem `settings.ini`) cai em sem-HID/compat, HID rotulado EXPERIMENTAL nas configurações e no detalhe do título, e o pacote sempre preserva `WiiMC-official` (inclusive em fallback) para o caminho original existir. Instalação existente mantém a escolha salva. Falta confirmar no Wii que o caminho padrão é estável de fato. | P | [PRECISA DO WII FISICO] |
| - [ ] **MD-05** Legendas (arquivo externo, embutida, atraso, tamanho), faixas de áudio e capítulos quando o arquivo tem. Por quê: filme sem legenda sincronizada é inútil para muita gente. Aceite: filme com legenda externa ajustada e faixa trocada. | M | [PRECISA DO WII FISICO] |
| - [ ] **MD-06** Controles de reprodução completos com GC/Wiimote/HID: pausar, avançar/voltar, volume, tela cheia, sair sem DSI. Por quê: abrir o filme é metade; controlar é a outra. Aceite: roteiro de reprodução só com HID e só com Wiimote. Progresso host: snapshot HID de reprodução sem enumeração USB, desconexão zera botões, detach na saída sem derrubar USB do disco; mapeamento continua sendo o snapshot GC já combinado no `userInput` (semântica nativa do MPlayer preservada). Roteiro físico continua pendente. | M | [PRECISA DO WII FISICO] |
| - [ ] **MD-07** DVD-Video (disco e ISO) e mídia em partição não presumida (não só `usb1:`/`sd1:`), nome com `%` e acento. Por quê: caminho de mídia presume partição 1 e nome com `%` é bloqueado por bug upstream. Aceite: DVD/ISO e arquivo em segunda partição ou limitação explícita na UI. | G | [PRECISA DO WII FISICO] |

### 5.9 Homebrews

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **HB-01** Homebrew arbitrário (`apps/<nome>/boot.dol`) abre direto e volta, sem exigir módulo Maizo. Por quê: prateleira HB que só lista não substitui o HBC. Aceite: três homebrews diferentes lançando e retornando. | P | [PRECISA DO WII FISICO] |
| - [ ] **HB-02** Metadados HB completos do `meta.xml` (nome, autor, versão, descrição) e `icon.png` exibidos. Por quê: hoje lê nome e descrição curta; ícone do app é a identidade dele. Aceite: detalhe HB igual ao HBC para o mesmo app. | M | [FALTA] |
| - [ ] **HB-03** Argumentos e `ahb_access`/privilégios de homebrew respeitados como no HBC, ou diferença declarada. Por quê: homebrew que precisa de AHB quebra silenciosamente se lançado diferente. Aceite: app que exige AHB funcionando ou aviso prévio. | G | [PRECISA DO WII FISICO] |
| - [ ] **HB-04** Não listar o próprio Maizo/forwarder/instalador como jogo comum sem identificação, e não lançar DOL inválido. Por quê: auto-lançamento em loop e DOL corrompido são armadilhas reais. Aceite: apps do pacote identificados; DOL truncado gera erro claro. | P | [FALTA] |
| - [ ] **HB-05** Atualização de homebrew e do próprio Maizo por dentro do app, com verificação de hash e rollback. Por quê: hoje atualizar é trocar arquivo no PC; usuário de sofá não atualiza e fica em versão quebrada. Aceite: atualizar um homebrew e o frontend com volta atrás se falhar. | G | [FEITO PARCIAL 2026-12-30] mesmo núcleo RD-11; aceite Wii [FALTA] |
| - [ ] **HB-06** Canal forwarder MIZN e instalador YAWM validados de ponta a ponta, com recuperação NAND/Priiloader documentada. Por quê: R21 segue aberto; WAD sem ensaio é risco de brick e o binário nem está no repo (`channel/standard/` ausente). Aceite: instalar, abrir pelo canal, desinstalar/recuperar em Wii de teste com backup. | G | [PRECISA DO WII FISICO] |

## 6. Rede / download

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **RD-01** Download de capas GameTDB (Wii/GC) por HTTPS validado no Wii real, do início ao `.gxt` gravado. Por quê: CI não prova TLS/DNS/relógio do console. Aceite: lote pequeno baixado no Wii com contagem e arquivos conferidos. | M | [PRECISA DO WII FISICO] |
| - [ ] **RD-02** Download Libretro (PS1/SNES/NES/GBA/GB) por HTTPS no Wii, incluindo título com espaço, acento e parênteses escapados. Por quê: escape de URL errado é falha silenciosa por título. Aceite: um título difícil por sistema baixado ou falha explicada. | M | [PRECISA DO WII FISICO] |
| - [ ] **RD-03** Erro de certificado (curl 60) diagnosticado na tela: relógio do Wii, CA velha, servidor, e caminho de correção sem desligar verificação. Por quê: mensagem genérica de curl já confundiu usuário com SSH. Aceite: provocar relógio errado e ver instrução que resolve. | P | [PRECISA DO WII FISICO] |
| - [ ] **RD-04** Bundle CA atualizado de forma reproduzível e `cacert.pem` do usuário validado antes de confiar. Por quê: CA embutida envelhece e PEM do usuário pode estar truncado/hostil. Aceite: CA velha detectada; PEM inválido rejeitado sem quebrar download. | M | [FALTA] |
| - [ ] **RD-05** Modo HTTP legado do GameTDB só com opt-in explícito, rotulado na tela e no resultado, nunca no AUTO. Por quê: downgrade silencioso é problema de segurança; doc e código já divergiram nisso. Aceite: AUTO nunca usa HTTP; modo legado conta quantas capas vieram sem TLS. | P | [FALTA] |
| - [ ] **RD-06** Cancelar download no meio sem corromper capa existente, sem `.part` órfão e podendo retomar/repetir falhas. Por quê: lote grande em rede lenta será cancelado; retomada byte a byte não existe. Aceite: cancelar em 50%, conferir capas íntegras e repetir só falhas. | M | [PRECISA DO WII FISICO] |
| - [ ] **RD-07** UI responsiva durante download: progresso por jogo e total, velocidade/tempo estimado honesto, B cancela de verdade. Por quê: DNS da libc pode bloquear; tela congelada parece crash. Aceite: vídeo de lote com rede lenta navegável/cancelável. | M | [PRECISA DO WII FISICO] |
| - [ ] **RD-08** Rede ausente/lenta/caiu no meio: circuit breaker por provedor, timeout curto e mensagem final útil. Por quê: repetir timeout de 15 s por capa transforma lote em horas. Aceite: desligar Wi-Fi no meio e ver encerramento gracioso com resumo. | M | [PRECISA DO WII FISICO] |
| - [ ] **RD-09** Wi-Fi e adaptador Ethernet USB do Wii testados, incluindo rede que exige reconexão após lançar módulo. Por quê: socket do frontend morre na troca de DOL; voltar e baixar de novo é fluxo real. Aceite: baixar, lançar jogo, voltar, baixar de novo sem reiniciar. | M | [PRECISA DO WII FISICO] |
| - [ ] **RD-10** Limites de download seguros: tamanho máximo de PNG, redirect só HTTPS, host permitido, imagem inválida rejeitada. Por quê: provedor público pode mudar e devolver HTML/erro gigante. Aceite: respostas forjadas em teste host são rejeitadas sem gravar capa. | M | [FEITO PARCIAL 2026-12-30] download guard tamanho/host/HTTPS/imagem; aceite Wii [FALTA] |
| - [ ] **RD-11** Atualização do próprio Maizo/módulos pela rede com assinatura/hash, canal estável × teste e rollback. Por quê: sem auto-update, correção de DSI não chega ao usuário. Aceite: atualizar e reverter uma versão de teste só pelo Wii. | G | [FEITO PARCIAL 2026-12-30] núcleo update manifesto/SHA-256/rollback; rede+Wii [FALTA] |
| - [ ] **RD-12** Privacidade de rede declarada: o que sai do Wii (ID6/título para capa), para onde, e modo totalmente offline sem penalidade. Por quê: baixar capa envia identificador do jogo; usuário tem direito de saber e recusar. Aceite: texto na central de capas e uso completo offline. | P | [FALTA] |

## 7. Estabilidade / DSI / armazenamento

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **ES-01** Boot frio por HBC, Priiloader autoboot, canal forwarder e Installed File, com SD só, USB só, ambos e nenhum. Por quê: cada caminho aquece USB/FAT diferente e já houve perda de USB pós-handoff. Aceite: matriz de boot com estágio visível e resultado por combinação. | M | [PRECISA DO WII FISICO] |
| - [ ] **ES-02** Troca de DOL confiável para cada módulo e retorno, repetida em ciclo (lançar/sair 10× por módulo). Por quê: R04 é a base de tudo e handoff MEM1/MEM2/argv é experimental. Aceite: ciclos sem DSI, sem tela preta e sem perder armazenamento. | G | [PRECISA DO WII FISICO] |
| - [ ] **ES-03** Nenhum DSI conhecido aberto sem dono: cada stack trace arquivado com ELF correspondente, addr2line e estado (corrigido/não reproduz). Por quê: DSI do WiiMC adaptado é exemplo de crash sem fechamento. Aceite: registro de crashes com resolução ou decisão explícita. | M | [FALTA] |
| - [ ] **ES-04** Remover/inserir USB e SD durante navegação, indexação, download e ajustes, sem crash e sem gravar no vazio. Por quê: hotplug é comportamento real de sofá; devoptab velho pode mentir que montou. Aceite: roteiro de remoção em cada estado com recuperação. | M | [PRECISA DO WII FISICO] |
| - [ ] **ES-05** Configuração nunca corrompe: escrita atômica, backup `.bak`, recuperação de `settings.ini`/perfil/favoritos truncados. Por quê: desligar no meio de gravar FAT é comum; perder tudo por um arquivo é inaceitável. Aceite: truncar cada arquivo e ver recuperação com aviso. | M | [FEITO PARCIAL 2026-12-25] escrita atômica + `.bak` já existiam; `settings.ini` agora é lido linha a linha e linha corrompida/truncada não descarta as chaves seguintes; aviso de recuperação na tela [FEITO PARCIAL 2026-12-30 continuo] boot avisa CONFIG RECUPERADA DO BACKUP; truncar no Wii segue pendente |
| - [ ] **ES-06** Disco cheio, somente leitura e FAT com erro geram mensagem clara e não travam nem apagam o anterior. Por quê: pendrive cheio é estado normal, não exceção rara. Aceite: encher a mídia e tentar salvar/baixar sem perda. | P | [PRECISA DO WII FISICO] |
| - [ ] **ES-07** Arquivos hostis/corrompidos na biblioteca (ISO truncada, ZIP bomba, meta.xml gigante, capa inválida, CUE malformado) não crasham indexação nem lançamento. Por quê: biblioteca do usuário contém arquivo quebrado; frontend precisa sobreviver. Aceite: pasta de arquivos ruins indexada com erros por item, sem DSI. | M | [FALTA] |
| - [ ] **ES-08** Vazamento de memória/handles em sessão longa: navegar, buscar, baixar, trocar sistema por horas sem degradar. Por quê: Wii tem pouca RAM; vazamento pequeno vira DSI depois do filme. Aceite: sessão longa cronometrada sem crash e sem lentidão crescente. | M | [PRECISA DO WII FISICO] |
| - [ ] **ES-09** Watchdog/recuperação de tela preta pós-lançamento: se módulo não sobe, usuário entende e volta sem desligar na tomada. Por quê: tela preta sem mensagem é o pior defeito percebido. Aceite: módulo quebrado de propósito gera caminho de volta conhecido. | G | [FALTA] |
| - [ ] **ES-10** Log de diagnóstico gravável (boot, montagem, lançamento, erro) que usuário pode enviar, sem dados pessoais além do necessário. Por quê: sem log, suporte é adivinhação por foto de TV. Aceite: reproduzir uma falha e o log apontar estágio/módulo/erro. | M | [FEITO PARCIAL 2026-12-30] diagnostico.log rotacionado; aceite Wii [FALTA] |
| - [ ] **ES-11** Compatibilidade de armazenamento: FAT32, partições múltiplas, HD com spin-down, pendrive lento, SDHC/SDXC, USB nas duas portas. Por quê: "USB não monta" depende de hardware e cIOS, não só de código. Aceite: matriz de mídias/portas com resultado e limitação declarada. | M | [PRECISA DO WII FISICO] |
| - [ ] **ES-12** IOS/cIOS variados (58, 249, 250, instalações comuns) sem assumir um só, e aviso quando o ambiente é insuficiente. Por quê: Wii de usuário não é o Wii do desenvolvedor. Aceite: mesmo roteiro em dois ambientes de IOS diferentes. | M | [PRECISA DO WII FISICO] |
| - [ ] **ES-13** Desligar no meio de qualquer operação (indexar, baixar, salvar, lançar) e religar sem estado quebrado. Por quê: queda de energia e criança no botão existem. Aceite: cortar energia em cada operação e recuperar no boot seguinte. | M | [PRECISA DO WII FISICO] |
| - [ ] **ES-14** Fuzz/robustez automatizada dos parsers próprios (CUE, meta.xml, settings, perfil, descritor HID, ZIP do empacotador). Por quê: parser é onde arquivo estranho vira crash; host test é barato aqui. Aceite: suíte de entradas malformadas rodando no CI sem crash. | M | [FEITO PARCIAL 2026-12-30] fuzz parsers host; CI [FALTA] |

## 8. Desempenho

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **PF-01** Medir FPS/frametime reais da UI em GX e VI, 60 Hz e 50 Hz, biblioteca vazia e cheia. Por quê: "60 FPS" sem medição é slogan; matriz antiga marca otimização parcial. Aceite: números registrados por modo, com método reproduzível. | M | [PRECISA DO WII FISICO] |
| - [ ] **PF-02** Navegação rápida segurando direção sem engasgo de capa, fanart ou prefetch. Por quê: prefetch de 1 capa por ciclo pode atrasar em USB lento e travar a fileira. Aceite: vídeo rolando biblioteca grande em mídia lenta. | M | [PRECISA DO WII FISICO] |
| - [ ] **PF-03** Tempo de boot até home utilizável e até biblioteca completa, SD e USB, frio e quente. Por quê: frontend de sofá precisa ligar rápido; indexação longa sem progresso parece travado. Aceite: tempos medidos e orçamento definido (ex.: home interativa em poucos segundos). | M | [PRECISA DO WII FISICO] |
| - [ ] **PF-04** Orçamento de primitivas por frame no VI (glass, glow, partículas, reflexo) sem estourar frame em 480i. Por quê: efeito procedural bonito pode custar o frame inteiro no backend CPU. Aceite: contagem de primitivas e frametime por página no VI. | M | [FALTA] |
| - [ ] **PF-05** Cache de texturas/capas com limite e evicção que não apaga ícone nem capa visível. Por quê: 32 texturas GX e cache de capas disputam memória; evicção errada pisca tile. Aceite: rolar biblioteca grande sem tile piscando ou ícone sumindo. | M | [PRECISA DO WII FISICO] |
| - [ ] **PF-06** Indexação com orçamento por frame que não rouba input nem animação, mesmo com milhares de arquivos. Por quê: `library_step` com budget fixo pode ser pouco ou demais conforme mídia. Aceite: navegar durante indexação sem atraso perceptível de botão. | M | [PRECISA DO WII FISICO] |
| - [ ] **PF-07** Download de capas sem derrubar FPS da UI nem bloquear botão além do inevitável de DNS. Por quê: curl multi por frame ajuda, mas DNS bloqueante ainda congela. Aceite: baixar lote navegando/cancelando com resposta imediata. | M | [PRECISA DO WII FISICO] |
| - [ ] **PF-08** Tamanho do DOL, uso de MEM1/MEM2 e tempo de lançamento por módulo dentro de orçamento conhecido. Por quê: DOL grande em USB lento demora e memória apertada vira DSI no handoff. Aceite: tabela tamanho/tempo por módulo no artefato de release. | P | [FALTA] |
| - [ ] **PF-09** CI rápido e determinístico: cache que não mascara quebra, build limpo periódico e tempo de pipeline aceitável. Por quê: cache de módulo/fallback pode esconder regressão por semanas. Aceite: build limpo agendado verde e cache invalidado por mudança relevante. | M | [FALTA] |
| - [ ] **PF-10** Desempenho dos núcleos não regredido pelos patches HID/vídeo (PS1 e WiiMC especialmente). Por quê: patch que adiciona tick no loop quente pode custar FPS no jogo/filme. Aceite: mesmo jogo/filme com e sem patch, FPS/fluidez comparados. Progresso host: reprodução WiiMC só copia 4 máscaras (sem enumeração/FAT) e a varredura de attach na GUI ganhou backoff 120→600 frames (antes: enumeração + probes FAT a cada 120 frames para sempre ao lado do disco USB). Comparação de FPS continua física. | M | [PRECISA DO WII FISICO] |

## 9. Acessibilidade / legibilidade

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **AC-01** Tamanho mínimo de texto garantido em CRT composto 480i à distância de sofá, em todas as páginas. Por quê: hint e metadado pequenos somem em CRT; legibilidade é recurso, não estética. Aceite: foto de TV real a distância normal com menor texto legível. | M | [PRECISA DO WII FISICO] |
| - [ ] **AC-02** Contraste mínimo texto/fundo em todos os temas e sobre fanart, incluindo texto muted e desabilitado. Por quê: cinza sobre capa clara é ilegível para muita gente. Aceite: medição de contraste dos pares usados e ajuste dos que falham. | M | [FEITO PARCIAL 2026-12-30] contraste WCAG medido tools/contrast_check.py; fanart [FALTA] |
| - [ ] **AC-03** Foco visível sem depender só de cor (contorno, escala, posição) para daltonismo e TV mal ajustada. Por quê: glow colorido sozinho some para parte dos usuários. Aceite: navegar em foto em escala de cinza identificando o foco. | M | [FALTA] |
| - [ ] **AC-04** Acentos e caracteres do português corretos na UI inteira (não só remover acento), incluindo busca e nomes de jogo. Por quê: fonte atual dobra acento para ASCII; "Configuracoes" passa amadorismo e nome de jogo perde identidade. Aceite: textos pt-BR acentuados renderizando em GX e VI. | M | [FALTA] |
| - [ ] **AC-05** Idiomas da interface (pt-BR completo, en, es no mínimo) com troca persistente e sem texto cortado por tradução longa. Por quê: homebrew Wii é global; string fixa em português limita adoção e suporte. Aceite: trocar idioma e percorrer todas as páginas sem overflow. | G | [FALTA] |
| - [ ] **AC-06** Opção de texto grande / UI simplificada para baixa visão e CRT pequena. Por quê: escalar fonte sem quebrar layout é o que separa acessível de decorativo. Aceite: modo texto grande navegável em todas as páginas. | G | [FEITO PARCIAL 2026-12-30] modo calmo+texto grande; aceite Wii [FALTA] |
| - [ ] **AC-07** Reduzir movimento: desligar partículas, sweep, pulse e transições para quem tem sensibilidade. Por quê: fundo animado constante pode incomodar e distrair do foco. Aceite: modo calmo estático sem perder informação. | P | [FEITO PARCIAL 2026-12-30] modo calmo sem partículas/pulse; aceite Wii [FALTA] |
| - [ ] **AC-08** Feedback sonoro e visual redundantes para confirmar, voltar, erro e fim de download. Por quê: quem não ouve o som ou não vê o toast perde o evento. Aceite: cada evento perceptível por pelo menos dois canais. | P | [FALTA] |
| - [ ] **AC-09** Mensagens de erro em linguagem simples, com causa provável e próximo passo, sem código cru sozinho. Por quê: "CURL 60" e "DOL invalido" não dizem o que fazer. Aceite: revisar mensagens principais com usuário leigo entendendo a ação. | M | [FALTA] |
| - [ ] **AC-10** Navegação previsível: B sempre volta, A sempre confirma, START sempre opções, sem página com regra própria escondida. Por quê: inconsistência de botão é barreira cognitiva e fonte de erro. Aceite: tabela de botões por página sem exceção não sinalizada. | M | [FALTA] |
| - [ ] **AC-11** Tempo de leitura de toasts/avisos suficiente e histórico de avisos recentes. Por quê: aviso que some em 2 s durante download é aviso perdido. Aceite: aviso importante permanece até dispensar ou fica registrado. | P | [FALTA] |
| - [ ] **AC-12** Teste com usuário real fora do desenvolvedor (instalar, achar jogo, baixar capa, ajustar vídeo) observando onde trava. Por quê: desenvolvedor não enxerga a própria confusão. Aceite: sessão observada com lista de tropeços convertida em itens. | M | [PRECISA DO WII FISICO] |

## 10. Documentação

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **DC-01** `README.md` de verdade: o que é, captura, sistemas, instalação, pastas, controles, limites e onde pedir ajuda. Por quê: README vazio é a primeira impressão e hoje ela é nada. Aceite: pessoa nova instala só pelo README sem perguntar o básico. | M | [FEITO 2026-12-30] README real |
| - [ ] **DC-02** Manual do usuário no pacote e no repo: instalar, organizar jogos por sistema, capas, ajustes, vídeo/CRT, controles, solução de problemas. Por quê: docs atuais são notas de engenharia/QA, não manual de sofá. Aceite: manual versionado junto do ZIP e linkado do README. | G | [FEITO PARCIAL 2026-12-30] docs/MANUAL.md; pacote [FALTA] |
| - [ ] **DC-03** Corrigir contradições vivas: GX padrão × opt-in, download nativo × Android, AUTO HTTPS × downgrade, meta.xml 0.1.0-alpha. Por quê: doc errada gera suporte e decisão errada de usuário. Aceite: busca por afirmações antigas sem resultado e meta.xml coerente com o app. | P | [FEITO PARCIAL 2026-12-30] meta 1.0.0-rc1; docs históricas [FALTA] |
| - [ ] **DC-04** Arquivar/marcar docs históricas (v6.1, v6.2, RC1, matrizes antigas) como históricas, com ponteiro para a doc vigente. Por quê: 25 docs sem hierarquia fazem o leitor seguir instrução vencida. Aceite: índice de docs com vigente × histórico e data. | P | [FALTA] |
| - [ ] **DC-05** Guia de pastas/formatos por sistema com exemplos reais de árvore SD/USB. Por quê: "não acha meu jogo" é quase sempre pasta/formato. Aceite: exemplos copiáveis por sistema conferidos contra `library.c`. | P | [FALTA] |
| - [ ] **DC-06** Guia de controles: o que funciona, o que não funciona, como criar perfil, como capturar relatório Twin/desconhecido. Por quê: HID universal sem guia vira tentativa e erro. Aceite: usuário captura relatório seguindo o guia e envia arquivo útil. | M | [FALTA] |
| - [ ] **DC-07** Guia de vídeo/CRT: AUTO primeiro, PAL-M, 240p, VI 704, calibração, recuperação de tela preta. Por quê: vídeo é onde usuário leigo mais se perde e mais teme quebrar. Aceite: roteiro seguro do padrão até ajuste fino com volta atrás. | M | [FALTA] |
| - [ ] **DC-08** Solução de problemas por sintoma (tela preta, USB não monta, menu do módulo, sem capa, curl 60, DSI) com causa e ação. Por quê: sintoma é como usuário procura ajuda. Aceite: cada sintoma conhecido com passo verificável. | M | [FALTA] |
| - [ ] **DC-09** Documentação de desenvolvedor: arquitetura atual, como compilar local, como rodar testes, como patchear módulo, como lançar release. Por quê: sem isso, só uma pessoa consegue manter e o projeto morre com ela. Aceite: contribuidor novo compila e roda testes só pelo guia. | M | [FALTA] |
| - [ ] **DC-10** Changelog por versão e notas de release honestas (o que mudou, o que quebra, o que não foi testado). Por quê: artefato sem changelog obriga usuário a adivinhar se atualiza. Aceite: toda release com changelog e limitações declaradas. | P | [FEITO 2026-12-30] CHANGELOG.md |
| - [ ] **DC-11** `PROGRESSO.md`/`ROADMAP.md` reconciliados com o estado atual ou encerrados com ponteiro para esta lista. Por quê: progresso de novembro não descreve o app de hoje e confunde prioridade. Aceite: roadmap reflete R04–R22 atuais sem item fantasma. | P | [FALTA] |
| - [ ] **DC-12** Capturas de tela atuais (GX e VI, CRT e LCD) no README/manual, geradas do artefato vigente. Por quê: captura velha vende UI que não existe mais. Aceite: imagens datadas do commit de release. | P | [PRECISA DO WII FISICO] |

## 11. Licenças / distribuição / release

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **LD-01** `THIRD_PARTY.md` completo e exato: cada módulo, ícone, fonte, database e bundle CA com licença, origem e versão/commit. Por quê: faltam entradas visíveis no código (ícones KyleBing CC BY 4.0 em `prepare_system_icons.py`, Liberation/OFL, GameTDB/Dolphin, wii-curl/mbedtls). Aceite: inventário confere com o pacote final arquivo a arquivo. | M | [FEITO PARCIAL 2026-12-30] inventário complementar THIRD_PARTY; pacote arquivo a arquivo [FALTA] |
| - [ ] **LD-02** Licenças dentro do ZIP ALL-IN-ONE para todos os binários redistribuídos, não só YAWM. Por quê: redistribuir DOL GPL sem licença/fonte correspondente é problema legal, não detalhe. Aceite: ZIP contém licenças e ponteiros de fonte de cada módulo. | M | [FALTA] |
| - [ ] **LD-03** Fonte correspondente dos módulos adaptados publicada (patches + base pinada) de forma reproduzível. Por quê: binário modificado GPL exige fonte; patch solto sem base exata não reproduz. Aceite: terceiro reconstrói um módulo adaptado a partir do publicado. | G | [FALTA] |
| - [ ] **LD-04** Versões pinadas por commit/hash de todos os upstreams, sem depender de tag móvel ou "latest". Por quê: tag pode mudar e o pacote deixa de ser reproduzível. Aceite: manifesto com commit e SHA-256 de cada entrada. | M | [FALTA] |
| - [ ] **LD-05** Pacote reproduzível: mesmo commit gera ZIP com mesmos hashes (ou diferença explicada), com `MODULE_MANIFEST.json` conferido. Por quê: "reproducible-ish" não basta para confiar em binário de console. Aceite: duas builds limpas comparadas e divergências justificadas. | G | [FALTA] |
| - [ ] **LD-06** Manifesto honesto por módulo: adaptado × fallback, HID sim/não, versão, SHA, e release bloqueada quando fallback crítico. Por quê: CI verde com fallback já mascarou WiiMC/YAWM sem HID. Aceite: release candidata sem fallback não declarado e gate funcionando. Progresso host: gate `verify_bundle.py --require-adapted` (ou `MAIZO_REQUIRE_ADAPTED=1`) bloqueia release com fallback incl. YAWM, overlay recusa adaptado idêntico/copiado, resumo HID sincronizado, Brainslug conferido, cópia oficial WiiMC sempre exigida com hash e fallback avisado em voz alta — testado no host. Falta ligar o gate no workflow de release e provar em hardware/candidata real. | M | [FALTA] |
| - [ ] **LD-07** Sem conteúdo protegido no pacote: nenhuma ROM, BIOS, capa de jogo bundlada ou WAD de origem duvidosa. Por quê: um arquivo errado contamina a distribuição inteira. Aceite: inventário do ZIP auditado e limpo. | P | [FEITO PARCIAL 2026-12-30] tools/audit_package_contents.py; ZIP real [FALTA] |
| - [ ] **LD-08** WAD MIZN: origem, direito de redistribuir, hash e canal de distribuição definidos, ou fora do pacote oficial. Por quê: binário não está no repo e instalar na NAND é o ato mais arriscado do projeto. Aceite: decisão documentada e pacote coerente com ela. | M | [FALTA] |
| - [ ] **LD-09** Versionamento coerente (meta.xml, UI, ZIP, tag, changelog) e critério escrito para 1.0 estável. Por quê: 0.1.0-alpha no meta com docs falando 1.0 confunde usuário e suporte. Aceite: uma versão só em todos os lugares e gate de 1.0 publicado. | P | [FALTA] |
| - [ ] **LD-10** Canal de release real (GitHub Releases ou equivalente) com artefato, hashes, notas e artefato antigo preservado. Por quê: artifact de CI expira e não é distribuição. Aceite: usuário baixa release estável e confere hash. | M | [FALTA] |
| - [ ] **LD-11** Instalação e desinstalação limpas: o que vai para SD/USB, o que (se algo) vai para NAND, como remover tudo. Por quê: usuário precisa saber como voltar atrás antes de instalar. Aceite: instalar e remover deixando o Wii como estava, salvo escolha explícita. | M | [PRECISA DO WII FISICO] |
| - [ ] **LD-12** Atualização sobre instalação antiga preservando settings, favoritos, perfis, capas e saves. Por quê: atualizar apagando configuração é o defeito que faz usuário nunca mais atualizar. Aceite: atualizar de versão anterior real e conferir tudo preservado. | M | [PRECISA DO WII FISICO] |
| - [ ] **LD-13** Assinatura/checksum publicado por canal separado e instrução simples de verificação. Por quê: ZIP de homebrew é vetor clássico de binário adulterado. Aceite: usuário confere SHA-256 antes de extrair seguindo o guia. | P | [FALTA] |
| - [ ] **LD-14** Política de suporte e segurança: onde reportar bug/DSI, o que anexar, tempo de resposta esperado, fim de vida de versão. Por quê: sem canal, bug vira comentário perdido e DSI sem log não se corrige. Aceite: página de suporte linkada do README e do app. | P | [FALTA] |

## 12. Testes em hardware (aceite final)

| Item | Esforço | Marcador |
| --- | --- | --- |
| - [ ] **HW-01** Executar `docs/TESTES_WII.md` inteiro (R04–R20) num Wii real e preencher evidência linha a linha. Por quê: hoje está 100% pendente; é o aceite mínimo do projeto. Aceite: tabela sem `PENDENTE`, com artefato/SHA e ambiente registrados. | G | [PRECISA DO WII FISICO] |
| - [ ] **HW-02** Fechar R21 (canal forwarder/instalador) e R22 (HID universal) com evidência própria, não por analogia. Por quê: são os requisitos mais arriscados (NAND e controle) e os mais fáceis de declarar sem provar. Aceite: aceites de `HID_UNIVERSAL_ACCEPTANCE.md` e forwarder cumpridos e registrados. | G | [PRECISA DO WII FISICO] |
| - [ ] **HW-03** Matriz de consoles: Wii comum, Wii com GC, Wii sem GC (Family/mini quando aplicável), regiões NTSC/PAL. Por quê: hardware varia e homebrew quebra justamente na variante não testada. Aceite: resultado por variante ou limitação declarada. | G | [PRECISA DO WII FISICO] |
| - [ ] **HW-04** Matriz de TVs/cabos: CRT composto, CRT componente, LCD componente 480p, HDMI adaptador, PAL-M e NTSC. Por quê: vídeo é metade da experiência e cada saída tem overscan/sincronismo próprios. Aceite: foto por combinação principal sem corte nem tela preta. | M | [PRECISA DO WII FISICO] |
| - [ ] **HW-05** Matriz de controles: Wiimote, Classic, GC, Microntek, Twin, HID genérico, sem controle (só reset/power). Por quê: input é a outra metade e cada caminho é código diferente. Aceite: navegar e lançar com cada um, ou limitação explícita. | M | [PRECISA DO WII FISICO] |
| - [ ] **HW-06** Matriz de armazenamento: SD, SDHC, pendrive, HD USB, duas portas, FAT32 com biblioteca grande. Por quê: montagem USB é historicamente o ponto frágil. Aceite: boot e lançamento por mídia/porta registrados. | M | [PRECISA DO WII FISICO] |
| - [ ] **HW-07** Smoke test de release candidata: instalar ZIP limpo, primeiro boot, um jogo por sistema, mídia, capa baixada, sair/voltar. Por quê: é o teste que decide publicar ou não; precisa ser roteiro fixo e repetível. Aceite: roteiro assinado com PASS/FAIL por passo no artefato exato. | M | [PRECISA DO WII FISICO] |
| - [ ] **HW-08** Teste de regressão visual a cada mudança de UI: mesmas páginas, mesmos temas/layouts, GX e VI, comparadas com referência. Por quê: UI muda rápido e quebra silenciosamente página pouco visitada. Aceite: conjunto de fotos de referência atualizado e conferido por release. | M | [PRECISA DO WII FISICO] |
| - [ ] **HW-09** Soak test: sessão longa mista (navegar, jogar, filme, baixar capa, trocar mídia) por horas sem DSI nem degradação. Por quê: defeito de vazamento/estado só aparece com tempo. Aceite: sessão cronometrada registrada sem crash. | M | [PRECISA DO WII FISICO] |
| - [ ] **HW-10** Teste destrutivo controlado: mídia removida, energia cortada, arquivo corrompido, módulo ausente, rede caída. Por quê: robustez se prova quebrando de propósito, não esperando usuário. Aceite: cada quebra com recuperação ou mensagem clara. | M | [PRECISA DO WII FISICO] |
| - [ ] **HW-11** Dolphin como apoio, nunca como aceite: smoke automatizado útil, com divergências Dolphin × Wii catalogadas. Por quê: já houve render certo no Dolphin e errado no Wii; confundir os dois custa release. Aceite: lista de divergências conhecida e CI rotulado como inconclusivo onde for. | M | [FALTA] |
| - [ ] **HW-12** Testes automatizados que executam código real (não só `assertIn` em string) para launch, HID, capas, config e biblioteca. Por quê: centenas de asserts de substring provam texto, não comportamento; refatoração quebra sem alarme. Aceite: cobertura comportamental dos caminhos críticos rodando no CI. | G | [FEITO PARCIAL 2026-12-25] lógica de busca executada de verdade em teste host (`tools/test_recents_search.py` compila `text_fold.h`); launch/HID/capas/config seguem majoritariamente por contrato de string [FALTA] |
| - [ ] **HW-13** Fixtures reais anonimizadas: relatórios HID, CUEs, meta.xml, settings antigos, árvores de biblioteca. Por quê: fixture sintética limpa não representa o arquivo do usuário. Aceite: suíte com casos reais que já quebraram antes. | M | [FALTA] |
| - [ ] **HW-14** Registro de evidência padronizado por teste: artefato/SHA, Wii, IOS/cIOS, TV/cabo, controle, mídia, passos, resultado, foto/log. Por quê: evidência sem contexto não é reproduzível e vira "na minha máquina funciona". Aceite: modelo preenchido em todos os aceites físicos. | P | [FALTA] |
| - [ ] **HW-15** Beta com usuários reais fora do círculo do desenvolvedor, com canal de retorno e triagem. Por quê: 99% se mede em Wii alheio, com biblioteca alheia e TV alheia. Aceite: rodada beta com bugs triados e bloqueadores zerados. | G | [PRECISA DO WII FISICO] |
| - [ ] **HW-16** Critério de promoção para estável aplicado sem exceção: nenhum bloqueador crítico aberto, manifesto confere, smoke assinado. Por quê: `RELEASE_V1_0_ACCEPTANCE.md` já define a regra; falta cumpri-la sob pressão de lançar. Aceite: checklist de promoção assinado antes da tag 1.0. | P | [FALTA] |

---

## Fechamento

Se todos os itens `[FALTA]` fecharem e nenhum `[PRECISA DO WII FISICO]`
fechar, o MaizoWii estará bem engenheirado e ainda assim **não** estará em
99%: estará pronto para ser provado. Se os itens físicos fecharem num único
Wii, numa única TV e com um único controle, estará provado naquele sofá —
o salto para 99% é a matriz (consoles × TVs × controles × mídias ×
bibliotecas) mais a distribuição honesta (licenças, manifesto, release,
manual). É trabalho grande, mas é finito, e agora está enumerado.
