# Atualização segura (RD-11/HB-05), limites de download (RD-10) e fuzz de parsers (ES-14)

Núcleo implementado e testável em host. **Ainda não há tela de update
nem endpoint publicado**: nenhum manifesto real é buscado hoje, e nada
baixado é executado por este código. O que existe é a parte que precisa
estar certa antes de qualquer UI: manifesto, verificação, canal,
troca com backup e rollback — mais os limites de download já ligados
no download de capas e os parsers seguros ligados em `meta.xml`/CUE.

## Modelo de confiança — sem assinatura

**Sem assinatura**: não existe esquema de assinatura ainda, e o código
não finge que existe (um campo `signature=` no manifesto é rejeitado
como chave desconhecida). A confiança é exatamente esta:

1. O manifesto é buscado por HTTPS com verificação de certificado, de
   um host da allowlist (`github.com` e hosts de release do GitHub).
2. O manifesto fixa o payload por **tamanho exato + SHA-256**
   (`source/sha256.c`, FIPS 180-4, sem dependência de lib TLS).
3. Isso detecta download truncado/corrompido/trocado em relação ao
   manifesto. **Não prova autoria além da origem HTTPS do manifesto.**
   Assinatura de verdade (chave pública embutida) é trabalho futuro e
   só deve ser anunciada quando existir.

## Manifesto

Texto `chave=valor`, no máximo 8 KiB, todos os campos obrigatórios,
sem duplicados e sem chaves desconhecidas:

```
maizo-update=1
target=maizowii
channel=stable
version=1.2.0
url=https://github.com/maizon/MaizoWii/releases/download/v1.2.0/boot.dol
size=1234567
sha256=<64 hex>
```

- `target`: slug `[a-z0-9][a-z0-9_-]{0,47}` (frontend ou homebrew).
- `channel`: `stable` ou `test`. Usuário stable nunca recebe build
  test; usuário test pode receber stable ou test.
- `version`: `X.Y.Z` numérico. Downgrade pelo caminho de update é
  recusado — voltar é papel do rollback com o backup em disco.
- `size`: entre 1 KiB e 64 MiB (teto do `download_guard` de update).
- `url`: precisa passar na política HTTPS/host do guard.

## Aplicar e reverter

`maizo_update_apply()` (arquivo já baixado ao lado do alvo):

1. Exige alvo `.dol`, arquivo baixado na **mesma pasta** (rename no
   mesmo volume, sem cópia parcial) e sem componente `..` no caminho.
2. **Verifica tamanho + SHA-256 antes de tocar em qualquer coisa.**
   Download ruim não altera o alvo nem cria backup.
3. Move o atual para `<alvo>.maizo-bak` e o novo para o lugar; se a
   segunda troca falhar, o antigo volta.

`maizo_update_rollback()`: move o atual para `<alvo>.maizo-failed`
(preservado para diagnóstico) e o backup de volta ao lugar. Sem
backup, falha sem tocar no alvo. O backup é consumido no rollback.

## RD-10 — limites de download (ligado nas capas)

`source/download_guard.c`, usado por `source/cover_download.c`:

- URL HTTPS obrigatória, host exato da allowlist (GameTDB, Libretro
  thumbnails, raw do GitHub), sem userinfo, sem porta ≠ 443, sem
  fragmento, sem `\`/espaço/controle, sem segmento `..` (cru ou
  `%2e%2e`), sem host com ponto final.
- Redirect: só HTTPS, no máximo 3, e a **URL efetiva final** é
  revalidada contra a allowlist antes de gravar (redirect para fora
  ou downgrade para HTTP rejeita a capa).
- Tamanho: orçamento de bytes em streaming (3 MiB nas capas, falha
  permanente ao exceder) + `CURLOPT_MAXFILESIZE_LARGE`.
- Imagem: validação estrutural de PNG antes de gravar — assinatura,
  IHDR primeiro com CRC válido, 1–2048 por lado, ≤ 1M pixels,
  profundidade/cor legais, chunks limitados, IDAT presente, IEND no
  fim sem lixo depois. HTML de erro e corpo truncado são rejeitados
  sem gravar capa.
- O modo legado HTTP do GameTDB continua existindo como antes:
  opt-in, só capa, só endpoint exato do GameTDB. O guard em si nunca
  aceita HTTP, e a verificação TLS nunca é desligada.

## ES-14 — parsers seguros + fuzz

`source/safe_parse.c` (sem alocação, sempre `(texto,len)` limitado):

- `maizo_parse_meta_xml`: nome/autor (`<author>` ou `<coder>` do
  Homebrew Channel)/versão/descrição, entidades básicas decodificadas,
  campo com markup/controle/entidade desconhecida é descartado.
  Ligado em `source/library.c` no lugar do parse inline.
- `maizo_parse_cue_tracks` + `maizo_cue_track_name_ok`: trilhas FILE
  relativas, sem absoluto/drive/`..`. A checagem de nome está ligada
  em `source/ps1_cue.c` (cue não escapa mais da própria pasta).
- `maizo_kv_next`: iterador `chave=valor` estrito para
  settings/perfil (sem sinal, sem lixo após o número, sem overflow;
  linha ruim é pulada e contada). Ainda **não** substitui o
  `config_load` atual — é o núcleo fuzzado para essa migração.

Fuzz determinístico em `tools/test_frenteC_update_download_fuzz.py`:
mutações com seed fixa sobre manifesto/CUE/meta/settings/URL/PNG,
4.000 casos via ctypes conferindo o SHA-256 contra o `hashlib`, mais
60.000 iterações num harness compilado com ASan+UBSan. Crash = suíte
vermelha. Nenhum teste toca a rede.
