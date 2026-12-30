# Acessibilidade e idiomas (AC-04/05/08/09/11)

## O que existe

- **AC-04 acentos**: a fonte embutida já carrega Latin-1 completo
  (GX e VI); as strings principais agora são acentuadas de verdade
  ("Configurações", "Opções", "Diagnóstico"), o wrap de avisos é
  seguro por codepoint UTF-8 e a busca é insensível a acento nos
  dois sentidos ("ACAO" acha "Ação", "ação" acha "Acao"), incluindo
  Latin-1 cru e marcas combinantes (`mz_search_match`/`text_fold.h`).
- **AC-05 idiomas**: pt-BR/en/es nas strings principais (87 ids em
  `source/i18n.c`), troca na primeira linha do welcome e na linha
  "Idioma" das configurações gerais (linha 15; total 23), persistida
  em `settings.ini` como `language=0|1|2` (também aceita
  `language=es`/`pt-BR`). Cada tradução respeita um orçamento de
  caracteres do seu slot e as linhas de configuração usam
  `clipped_fit` por pixel: tradução longa elipsiza, não transborda.
- **AC-08 feedback redundante**: `mz_feedback_plan` garante pelo
  menos dois canais por evento (som quando ligado, pill visual com
  ícone/cor próprios, texto e histórico), mesmo com som desligado
  ou movimento reduzido. Confirmar/voltar/erro/fim de download têm
  som, ícone e cor distintos; fim de download tem som próprio
  (`UI_SFX_DOWNLOAD`, sobe 880→1320 Hz).
- **AC-09 erros simples**: `mz_error_classify` + `mz_error_text`
  traduzem erros crus (CURL 60/28, HTTP 404/5xx, DOL inválido,
  módulo ausente, gravação, storage...) para causa provável +
  próximo passo em pt/en/es. O código técnico só aparece como
  sufixo quando informado; o erro cru continua no log de
  diagnóstico.
- **AC-11 avisos**: histórico dos últimos 12 avisos
  (`MzNoticeHistory`), persistido em `maizo/avisos.txt`, exibido na
  tela de aviso, com badge de não lidos. Tempo de leitura
  proporcional ao texto (mín. 3,5 s; download 6 s); erro é fixo
  até dispensar.

## Limites honestos

- Não é tradução da UI inteira: telas profundas (HID/remap/wizard,
  calibração, detalhes técnicos) seguem em pt-BR acentuado. As
  strings principais (home/busca/configurações/menu/welcome/avisos/
  erros) estão nos três idiomas.
- O teclado de busca na tela continua A-Z/0-9 (a busca dobra
  acentos, então não precisa de teclas acentuadas).
- Nada disto foi provado em Wii real nesta frente: GX/VI, som e
  persistência em FAT precisam de validação em hardware/CI.
