# Política de segurança do MaizoWii

Reporte de vulnerabilidade: abra issue em
https://github.com/maizon/MaizoWii/issues com o título começando por
`[segurança]`, **sem** anexar exploit funcional, ROM/BIOS/chave nem
dado pessoal. Descreva versão, módulo, impacto e passos mínimos; o
mantenedor pede o restante pelo canal que julgar seguro. Se o GitHub
oferecer "Report a vulnerability" (private vulnerability reporting)
neste repo, prefira esse botão.

Anexe `maizo/diagnostico.log` quando a falha gerar log (remova
caminhos/nomes pessoais se houver).

## Escopo

- Parser de arquivo não confiável (meta.xml, capas, DAT, ini, ZIP de
  atualização), download de capas/atualização (HTTPS), instalador
  YAWM e qualquer escrita em NAND.
- Fora de escopo: Wii já modificado por terceiros, cIOS/WAD de origem
  desconhecida, e o fato de homebrew rodar com acesso total ao
  console (modelo do Homebrew Channel).

## Regras do pacote oficial

- Nenhum WAD de canal no pacote oficial (decisão LD-08 em
  `docs/RELEASE_LICENCAS_SUPORTE.md`); nada instala na NAND
  automaticamente.
- Release só vale com `SHA256SUMS.txt` publicado junto; confira com
  `sha256sum -c SHA256SUMS.txt` antes de extrair (LD-13).
- Sem ROM, BIOS, capa de jogo embutida ou chave no pacote (LD-07).

## Resposta

Sem SLA (mantenedor único): confirmação em até 14 dias; correção sai
na próxima release da linha suportada (ver `SUPPORT.md`, fim de vida)
e é citada nas notas sem detalhe explorável até a correção estar
publicada.
