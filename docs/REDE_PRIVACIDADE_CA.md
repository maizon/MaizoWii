# Rede: CA, HTTP legado e privacidade (RD-04 / RD-05 / RD-12)

## RD-04 — Bundle CA e `cacert.pem` do usuário

- O bundle Mozilla embutido (`data/cacert.pem`) é **pinado** em
  `include/net_trust.h` (data dos dados, nº de certificados, SHA-256).
  Hoje: dados de 2024-09-24, 151 certificados — já passa de ~18 meses,
  então a tela de download avisa "CA EMBUTIDA ANTIGA" até atualizar.
- Atualização reproduzível (build nunca baixa CA; modelo offline):
  1. Baixar `https://curl.se/ca/cacert.pem` num PC.
  2. `python3 tools/ca_bundle.py --pin cacert-novo.pem` (valida e
     imprime as constantes do pin; candidato truncado/hostil recusa).
  3. Substituir `data/cacert.pem`, colar as constantes em
     `include/net_trust.h`, rodar `tools/test_frenteH_*.py`.
- `usb:/maizo/cacert.pem` ou `sd:/maizo/cacert.pem` do usuário só é
  confiado depois de validação estrutural completa
  (`mz_ca_pem_validate`: só blocos CERTIFICATE, base64 estrito, DER
  SEQUENCE com comprimento exato, limites de tamanho) **e** de
  parecer um bundle Mozilla (≥50 raízes). Inválido/truncado/hostil é
  ignorado com aviso na tela e o download segue com a CA embutida —
  PEM ruim não quebra download nem troca a confiança em silêncio.
  Verificação de par/hostname do TLS nunca é desligada.

## RD-05 — HTTP legado do GameTDB

- Só com opt-in explícito: modo `USB LOADER GX HTTP LEGADO SEM TLS
  (OPT-IN)` na central de capas. AUTO e HTTPS **nunca** usam HTTP,
  nem depois de erro de certificado (curl 60) — o gate é
  `mz_cover_transport_allows_http`, aplicado também na abertura da
  transferência, e só aceita URL de capa GameTDB exata.
- Rotulado na tela (central + tela de download) e no resultado:
  o resumo final conta quantas capas vieram **SEM TLS**.

## RD-12 — Privacidade e modo offline

- O que sai do Wii ao baixar capa: só o ID6 (Wii/GC) ou o título do
  jogo (clássicos), para `art.gametdb.com`, `thumbnails.libretro.com`
  ou `raw.githubusercontent.com` (espelho Libretro). Nada de saves,
  biblioteca inteira, serial ou conta. Texto declarado na central de
  capas (`mz_net_privacy_text`).
- **Modo offline** (`offline_mode` em `settings.ini`, alternável na
  central de capas): nenhuma conexão é aberta; download de capas é
  recusado com aviso, mas jogos, biblioteca, capas já baixadas e arte
  local (poster de mídia, `icon.png` de homebrew) funcionam igual —
  recusar rede não tem penalidade.
