# Release, licenças, fonte, WAD e suporte (Frente I)

Fecha no host o que dá para fechar de LD-02/03/04/05/06/08/09/10/13/14
sem publicar release, sem criar tag e sem mexer em workflow. Ferramenta:
`tools/release_kit.py`; testes: `tools/test_frenteI_release_licencas.py`.

## LD-09 — Versionamento único

Fonte única: arquivo `VERSION` na raiz (hoje `1.0.0-rc1`).
`apps/maizo/meta.xml`, `forwarder/meta.xml`, topo do `CHANGELOG.md` e
README conferem por teste; tag derivada `v<VERSION>` e ZIP
`MaizoWii-<VERSION>-ALL-IN-ONE.zip`. Critério para **1.0 estável**
(gate `release_kit.py gate --stable`): versão `>=1.0.0` sem sufixo,
zero fallback, zero bloqueador de licença/pino (abaixo) — e, fora do
host, a validação em Wii físico que esta frente não prova.

## LD-02 — Licenças dentro do pacote

`package_all.py` embute `maizo/licenses/` em todo ALL-IN-ONE:
`INDEX.md` (cada componente redistribuído × licença declarada × texto
× como é redistribuído), textos integrais (GPL-2.0, GPL-3.0, LGPL,
MIT, ISC, CC, OFL...), `THIRD_PARTY.md` e `SOURCE.md`. Não é só YAWM:
frontend, 7 módulos adaptados, MaizoGameCube, instalador, forwarder,
Brainslug, libs linkadas, portlibs curl/mbedTLS, perfis de controle,
ícones, fontes, base GameTDB e bundle CA têm entrada no registro
`COMPONENTS` de `tools/release_kit.py`. Onde o upstream não declara
versão da GPL (trio GX), o índice diz isso e os dois textos GPL vão no
pacote; os headers do fonte vendorizado são a declaração autoritativa.

**Bloqueador honesto:** `libwupc` não tem licença declarada no
upstream. Não inventamos uma: é bloqueador de 1.0 estável até resolver
o direito de redistribuir ou remover a lib.

## LD-03 — Fonte correspondente reproduzível

`maizo/licenses/SOURCE.md` (gerado do registro): por componente,
upstream, ref pinada, onde mora a fonte correspondente neste repo
(`vendor/<módulo>` = upstream puro pinado; patches Maizo em
`tools/patch_upstreams.py`/`patch_yawm.py` aplicados na compilação) e
o comando exato de reconstrução (`tools/build_all.py --only <alvo>`).
Exceções declaradas: poda do WiiMC (fonte completa FFmpeg/MPlayer no
upstream pinado `b1f212ae`), portlibs binários wii-curl/mbedTLS
(pacotes pinados por SHA-256, fonte nas versões 8.12.1/3.6.2) e
devkitPPC (toolchain externa, não redistribuída).

## LD-04 — Pinos por commit/hash

Refs de `vendor/` são commits de 40 hex conferidos contra
`vendor/MANIFEST.json` por teste (tag móvel/"latest" reprova).
`release/PINS.json` (gerado por `release_kit.py pins`, conferido por
teste contra o repo) traz, por componente: upstream, ref, licença,
hash SHA-256 determinístico da árvore vendorizada e nº de arquivos;
pacotes wii-curl trazem o SHA-256 do pacote. Snapshots de dado
(GameTDB, CA) e assets vendorizados são pinados pelo hash da árvore.
**Bloqueador honesto:** headers/símbolos Brainslug vendorizados não
têm ref upstream registrada — bloqueador de 1.0 até registrar.

## LD-05 — Pacote reproduzível

`release_kit.make_reproducible_zip`: membros ordenados, timestamp fixo
(`SOURCE_DATE_EPOCH` ou piso 1980), atributos fixos, sem extra da
máquina — mesmo conteúdo gera ZIP com o mesmo SHA-256 independente de
mtime/ordem do disco (testado). `release_kit.py compare a.zip b.zip`
explica divergência arquivo a arquivo (só em A/B, alterados). O que
isto **não** prova: duas compilações limpas dos DOLs com a toolchain
gerarem binários idênticos — isso exige rodar o build duas vezes fora
do host de teste e comparar com `compare`; divergência de DOL deve ser
justificada nas notas, não escondida.

## LD-06 — Gate de fallback

`verify_bundle.py --require-adapted` (existente) bloqueia fallback/YAWM
não adaptado. Novo: `verify_bundle.py --require-release` e
`release_kit.py gate dist/` bloqueiam também manifesto sem versão
coerente, sem bundle de licenças declarado, WAD incluído ou decisão
LD-08 ausente; `--stable` soma pré-release e bloqueadores. Ligar o
gate no workflow de release continua pendente (esta frente não mexe
em workflow por ordem expressa).

## LD-08 — Decisão WAD MIZN

**Decisão: WAD fora do pacote oficial.** O único canal cogitado é
`Maizo-Frontend-MIZN-SD-USB.wad` (Title ID MIZN, IOS58, SHA-256
conhecido `048df39a…e96c`, cópia enviada pelo Maicon e inspecionada
localmente; ver `docs/CHANNEL_WAD_SAFETY.md`). O binário não está no
repo, o direito de redistribuir não está documentado e não há teste
em Wii físico — instalar na NAND é o ato mais arriscado do projeto.
O pacote oficial entrega forwarder DOL (Homebrew Channel) e o YAWM
interativo, que nunca instala sozinho. A decisão vai gravada no
`MODULE_MANIFEST.json` (`channel_wad`) e o gate reprova pacote com
WAD. Revisitar só com: origem/direito documentados, hash publicado,
teste em Wii físico com backup NAND/BootMii/Priiloader e decisão
explícita do Maicon registrada aqui.

## LD-10/13 — Release e checksum (sem publicar)

`release_kit.py prepare dist/ release-out/` gera localmente, sem
publicar nada: `MaizoWii-<versão>-ALL-IN-ONE.zip` reproduzível,
`RELEASE_NOTES.md` (honesta: pré-release não é 1.0 estável,
bloqueadores listados) e `SHA256SUMS.txt`. Publicar é ato humano:
criar a tag `v<versão>` e a GitHub Release anexando ZIP +
`SHA256SUMS.txt` + notas, preservando releases antigas (artifact de CI
expira e não é distribuição). Usuário confere antes de extrair:
`sha256sum -c SHA256SUMS.txt` (Windows: `Get-FileHash`). Assinatura
criptográfica (minisign/GPG) fica como evolução: exige chave do
mantenedor, que não existe neste repo — checksum por canal separado
(página da release) é o mínimo entregue.

## LD-14 — Suporte e segurança

`SUPPORT.md` (onde reportar bug/DSI, o que anexar — versão, módulo,
`maizo/diagnostico.log` —, tempo de resposta esperado sem SLA, fim de
vida de versão) e `SECURITY.md`, linkados do README e copiados para
`maizo/` dentro do pacote.
