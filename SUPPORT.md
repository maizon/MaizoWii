# Suporte do MaizoWii

Canal oficial: https://github.com/maizon/MaizoWii/issues
(Não há suporte por comentário solto, DM ou rede social; bug sem issue
se perde.)

## Antes de reportar

1. Confira a versão em `apps/maizo/meta.xml` (ou no arquivo `VERSION`
   do pacote) e se já existe release mais nova.
2. Confira o SHA-256 do ZIP baixado (`sha256sum -c SHA256SUMS.txt`);
   pacote adulterado/corrompido não é bug do MaizoWii.
3. Teste sem o WAD de canal (o pacote oficial não inclui WAD; ver
   `docs/RELEASE_LICENCAS_SUPORTE.md`, LD-08).

## O que anexar num bug/DSI

- Versão exata (ex.: `1.0.0-rc1`) e de onde baixou.
- Modelo/região do Wii, tipo de TV/cabo (CRT/composite/componente),
  SD ou USB (tamanho/formato).
- Módulo envolvido (frontend, USB Loader GX, WiiMC, emulador...) e
  passos para reproduzir, do boot até a falha.
- `maizo/diagnostico.log` do SD/USB (sempre; DSI sem log não se
  corrige) e foto da tela de DSI/exception, se houver.
- Controle usado (Wiimote/Classic/GameCube/USB HID + VID:PID).

Não anexe ROM, BIOS, chave, NAND backup nem dado pessoal: issue é
pública e esse conteúdo é removido.

## Tempo de resposta esperado

Projeto mantido por uma pessoa, sem SLA: triagem em até 14 dias para
bugs com log completo; DSI reproduzível e falha de boot têm prioridade
sobre pedido de recurso. Sem log/versão, a issue pode ser fechada como
"precisa de informação" após 30 dias.

## Versões suportadas e fim de vida

- Só a release mais recente recebe correção; pré-releases (`-rcN`,
  `-alpha`) são substituídas sem backport.
- Ao sair `1.0.0` estável, a linha `1.0.x` recebe correções até a
  próxima minor; versões anteriores entram em fim de vida (sem
  correção, artefato e hash preservados na página de Releases).
- Módulo de terceiro (emulador/WiiMC/YAWM): bug do upstream é
  encaminhado com link; correção local só via patch documentado em
  `maizo/licenses/SOURCE.md`.
