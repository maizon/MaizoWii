# Indexação incremental, duplicados e cache órfão (CP-07/09/15)

Núcleo de decisão host-testável em `source/library_index.c`
(`tools/test_frenteB_index_dup_cache.py`); `library.c`/`covers.c`
fazem o I/O. Nada aqui foi validado no Wii físico.

## CP-07 — indexação incremental

- Ao fim de uma varredura completa, a biblioteca é gravada em
  `usb:/maizo/library-index.tsv` (ou `sd:` se só o SD foi lido),
  via `.tmp` + rename com `.bak`, com contagem + checksum FNV-1a
  no cabeçalho. Arquivo truncado/editado falha no checksum e é
  ignorado por inteiro (varredura completa, como antes).
- No boot seguinte as entradas são pré-carregadas e a varredura
  confere cada arquivo: mesmo tamanho + mesmo `mtime` reaproveita
  nome/ID/tamanho sem abrir o arquivo (sem probe de identidade,
  sem reler `meta.xml`, sem somar trilhas do `.cue`). Arquivo novo,
  alterado ou removido é tratado individualmente; removidos só
  somem da lista após varredura **completa**.
- Progresso honesto: status mostra pasta atual, `n/42 pastas` e
  percentual de pastas (não é estimativa de tempo). **B cancela**
  na home/biblioteca: a lista parcial continua utilizável, nada é
  compactado e o índice gravado não é tocado (retomada = próxima
  varredura reaproveita o índice anterior).
- Limites: FAT tem resolução de `mtime` de 2 s — trocar um arquivo
  por outro de mesmo tamanho dentro da mesma janela pode
  reaproveitar metadados velhos. `meta.xml` alterado sem mudar o
  `boot.dol`, e trilha `.bin` alterada sem mudar o `.cue`, idem.
  Reindexar após uma mudança dessas força a releitura só do que
  mudou de tamanho/`mtime`; para forçar tudo, apague
  `library-index.tsv`.

## CP-09 — duplicados

Regra: mesmo sistema **e** (ID de disco verificado de 6 caracteres
igual, ou — sem ID — título dobrado sem acento/pontuação igual).
ISO e WBFS do mesmo título, e SD × USB, agrupam; IDs de região
diferentes (`RMCE01` × `RMCP01`) nunca agrupam. Duplicado é só
**marcado** (`dup_of` → cópia primária: maior arquivo, depois USB,
depois primeiro visto) e aparece no detalhe como
`DUPLICADO DE <caminho>`. Nada some da prateleira e
favorito/perfil continuam apontando para a cópia escolhida.
BIN com CUE ao lado continua suprimido como antes (é a mesma
cópia, não um duplicado). Limite: sem ID, dois jogos diferentes
com o mesmo título dobrado no mesmo sistema serão marcados como
duplicados (visível e reversível, nunca oculto).

## CP-15 — limpeza de cache órfão

Guide (START) → **LIMPAR CACHE ORFAO**. Primeiro toque só relata
quantos arquivos e quantos KB; segundo toque na mesma linha
confirma (B/navegar cancela). Só são candidatos arquivos dentro
de `maizo/covers[/<sistema>]`: `.gxt` sem jogo correspondente e
`.part` abandonado. Ícones de plataforma e qualquer outro arquivo
do usuário nunca são tocados. Com biblioteca vazia ou ainda
indexando a limpeza é recusada (toda capa pareceria órfã). O
resultado informa arquivos apagados e KB realmente liberados.
