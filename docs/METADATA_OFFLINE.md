# MaizoWii: database offline de nomes e metadados
O frontend inclui o índice ID6 de títulos oficiais GameTDB Wii/GameCube, distribuído também pelo projeto Dolphin.
Fonte: https://github.com/dolphin-emu/dolphin/blob/master/Data/Sys/wiitdb-en.txt .
Arquivo instalado: `usb:/maizo/database/wiitdb-en.txt` ou `sd:/maizo/database/wiitdb-en.txt`.
O índice é lido uma vez durante a indexação e liberado da memória ao término.

## Títulos adicionais (PS1, SNES, NES, GBA, GB/GBC)
Opcionalmente, crie `/maizo/database/titles.tsv`, UTF-8, colunas separadas por TAB:
`SYSTEM<TAB>ROM_STEM_OR_ID6<TAB>OFFICIAL_TITLE<TAB>YEAR<TAB>REGION`.
Sistemas aceitos: WII, GC, PS1, SNES, NES, GBA, GB.

Exemplo:
`SNES<TAB>Super Mario World (USA)<TAB>Super Mario World<TAB>1990<TAB>USA`
(Substitua <TAB> por tabulação literal.)

Para importar um DAT XML do No-Intro/Redump disponibilizado legalmente, use em PC/Termux:
`python3 tools/import_nointro_dat.py SNES seu-dat.xml --out titles.tsv`
E copie o arquivo ao armazenamento do Wii.

O matching é **exato** por ID6 ou nome original da ROM (sem extensão). Não há identificação adivinhada de ROM por similaridade, nem hash integral de jogos gigantes no Wii. Se o jogo não for encontrado, o nome limpo de ROM ou da pasta aparece normalmente; ano/região somente quando identificados. Não é necessário acesso à internet durante a navegação.

## Capas
As fontes reais verificadas são GameTDB (Wii/GC por ID) e thumbnails.libretro.com (jogos por nome exato).
Tipos GameTDB: frontal, completa HQ, 3D; Libretro: Named_Boxarts, Named_Snaps, Named_Titles. Nem todas as imagens existem em todas as regiões e sistemas. Os downloads requerem rede HTTPS e têm tratamento de cancelamento em passos pelo curl multi. Para segurança, o arquivo GXT existente só é substituído depois de a imagem inteira ter sido baixada, decodificada e escrita em um arquivo temporário.

**Nenhum dos testes de host ou CI substitui testes no console Wii real.**

## Frente D (CP-02/CP-03/CP-10/CP-11/CP-14)

- **Matching de clássicos (CP-02):** além do nome exato, só tags **declaradas** no nome da ROM são normalizadas — região `(USA)/(Europe)/(Japan)/(Brazil)/(World)` e aliases, revisão `(Rev 1)/(v1.1)`, disco `(Disc 1/2)`, hack/tradução `[T+Por]`, beta/demo/proto. Candidatos em ordem: exato → região declarada (+disco) → outras regiões → título base. Disco declarado nunca casa com capa de outro disco; empate entre candidatos igualmente bons não adivinha (fica o nome limpo). O mesmo núcleo (`source/cover_match.c`) decide no download Libretro, no matching da database e no `tools/cover_sync.py`.
- **Mídia/homebrew (CP-03):** homebrew usa o `icon.png` do próprio app; mídia usa poster sidecar (`<filme>.png`, `<filme>-poster.png`, `poster.png`, `folder.png`, `cover.png`); jogos aceitam arte própria `<rom>.png` ao lado do arquivo. PNG apenas (o frontend não tem decoder JPEG). Importação local não precisa de rede; mídia/homebrew entram na Central de Capas só com arte local (sem provedor público).
- **Metadados completos (CP-10):** `titles.tsv` v2 tem 9 colunas: `SYSTEM KEY TITLE YEAR REGION PUBLISHER GENRE PLAYERS DESCRIPTION`. Linhas v1 (5 colunas) continuam lidas. Gênero/empresa/jogadores/descrição aparecem no detalhe; sem dado na base, aparece `--` (nada é inventado).
- **Database versionada (CP-11):** primeira linha `#MAIZODB2<TAB>version=2<TAB>source=...<TAB>date=AAAA-MM-DD<TAB>records=N`, gerada pelo importador (fonte do cabeçalho do DAT ou `--source/--date`). A Central de Capas mostra fonte/data/versão da base instalada (incl. GameTDB, cuja data vem da linha `TITLES = ... version:`); sem base, mostra "sem database offline instalada".
- **Capa travada (CP-14):** trocar a capa de um jogo (modo "jogo selecionado" ou arte local) trava a escolha em `maizo/covers/locked.tsv`; download em lote — mesmo com "atualizar existentes" — nunca sobrescreve capa travada. A Central de Capas tem a linha "TRAVAR CAPA DO JOGO SELECIONADO" para travar/destravar manualmente. O `cover_sync.py` respeita o mesmo registro.
