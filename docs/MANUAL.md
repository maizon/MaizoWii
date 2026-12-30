# Manual do usuário MAIZO Wii

## Instalar e organizar
Extraia o pacote na raiz do USB/SD FAT32, abra `apps/maizo/boot.dol`
pelo Homebrew Channel. Pastas por sistema estão no README; a biblioteca
reindexa sozinha e reaproveita o índice quando nada mudou (B cancela a
varredura mantendo a lista parcial). Duplicados aparecem marcados no
detalhe, nunca somem sozinhos.

## Capas
START > Central de capas baixa via HTTPS (GameTDB/Libretro). O que sai
do Wii é só o ID/título do jogo para achar a capa; modo totalmente
offline funciona sem penalidade. Capa corrompida vira `.gxt.bad` e pode
ser baixada de novo. Limpar cache órfão fica no Guide, com confirmação.

## Controles
Wiimote/Nunchuk/Classic, GameCube, USB HID e teclado: A confirma,
B volta, START Guide, Y favoritos, X busca global, Z favorito.
Remapeamento global/sistema/jogo e perfil HID assistido ficam no
diagnóstico de controles (aperte o botão quando pedido). Controle
desconhecido: gere o perfil assistido e ele salva em `controllers/`.

## Vídeo e CRT
AUTO primeiro. GX é o padrão; VI seguro é fallback (segurar B no boot).
Calibração tem mira (borda/círculo/grade). Tela preta após ajuste:
crie `maizo/recovery.txt` no USB/SD e reinicie — volta ao seguro.
Ajuste do frontend não muda o vídeo interno de cada módulo/jogo.

## Problemas por sintoma
- **Tela preta**: B segurado no boot (VI) ou `maizo/recovery.txt`.
- **USB não monta**: FAT32, outra porta, reindexar pelo Guide.
- **Menu do módulo abre em vez do jogo**: módulo ausente/desatualizado;
  o detalhe declara PRESENTE/AUSENTE e qual módulo abre.
- **Sem capa**: confira rede ou coloque a capa em `maizo/covers/<sistema>/`.
- **Erro de certificado (curl 60)**: atualize o pacote (bundle CA) ou
  use o modo legado rotulado só para capas, ciente do risco.
- **DSI/crash**: envie `maizo/diagnostico.log` com o que estava fazendo.
- **Jogo não aparece**: pasta/formato da tabela do README; CHD/M3U PS1
  não são listados como jogáveis.

## Acessibilidade
Configurações gerais > Acessibilidade movimento/texto: NORMAL, CALMO
(sem partículas/pulse/transições) ou CALMO + TEXTO GRANDE. Foco tem
contorno claro além da cor; contraste medido em `tools/contrast_check.py`.

## Desenvolvedor
Testes: `python3 -m unittest discover -s tools -p 'test_*.py'` e
`-s tests`. Build Wii via CI (job frontend) ou devkitPPC local com o
Makefile da raiz. Módulos adaptados e licenças: `THIRD_PARTY.md` e
`vendor/MANIFEST.json`. Atributos e pendências: `docs/PARA_99_PORCENTO.md`.
