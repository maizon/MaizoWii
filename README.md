# MAIZO Wii

Frontend/launcher homebrew para Nintendo Wii, inspirado no funcionamento
de Aurora/Freestyle (Xbox 360), PS4, PS5 e Xbox Series — arte e código
próprios, sem assets de terceiros. Renderizador GX por padrão (VI seguro
como fallback), pensado também para CRT (240p/480i, PAL-M, VI 704).

## Sistemas

Wii, GameCube, PlayStation 1, SNES, NES, Game Boy Advance, Game Boy/Color,
mídia (vídeo/música) e homebrews. O Maizo delega a execução aos módulos
(USB Loader GX, Nintendont/MaizoGameCube, WiiSXRX/WiiSX, Snes9x GX,
FCE Ultra GX, VBA GX, WiiMC) e declara na tela quando um módulo está
ausente ou não respeita uma opção.

## Instalação

1. Extraia o pacote ALL-IN-ONE na raiz do USB ou SD (FAT32).
2. Abra pelo Homebrew Channel (`apps/maizo/boot.dol`) ou pelo forwarder.
3. Na primeira execução, o guia de boas-vindas configura tema, layout e
   renderizador. Configurações ficam em `maizo/settings.ini`.

## Pastas de jogos (USB ou SD)

| Sistema | Pastas |
|---|---|
| Wii | `wbfs/`, `roms/wii/` |
| GameCube | `games/`, `roms/gamecube/` |
| PS1 | `ps1/`, `wiisxrx/isos/`, `roms/ps1/`, `PSXISOS/` |
| SNES | `snes9xgx/roms/`, `roms/snes/` |
| NES | `fceugx/roms/`, `roms/nes/` |
| GBA | `vbagx/roms/`, `roms/gba/` |
| GB/GBC | `vbagx/roms/`, `roms/gb/` |
| Mídia | `videos/`, `movies/`, `music/`, `media/` |
| Homebrews | `apps/` |

Capas ficam em `maizo/covers/<sistema>/` e podem ser baixadas pela
central de capas (HTTPS; o modo HTTP legado é opt-in rotulado).
Nenhuma ROM ou BIOS é distribuída com o Maizo.

## Controles

Wiimote, Nunchuk, Classic Controller, GameCube (4 portas), controle USB
HID genérico e teclado USB funcionam com o mesmo mapa: A confirma,
B volta, START abre o Guide, Y favoritos, X busca, Z favorito na
biblioteca, L/R troca de sistema. Segurar B no boot força o modo VI seguro.

## Limites honestos

- Blur real e Quick Resume não existem no hardware do Wii.
- Opções que o módulo não consome não são expostas como se funcionassem.
- Recuperação de vídeo: crie `maizo/recovery.txt` para voltar ao seguro.
- Log de diagnóstico: `maizo/diagnostico.log` (envie ao reportar falha).

## Versao, licencas e suporte

Versao atual: **1.0.0-rc1** (pre-release, nao e 1.0 estavel; fonte unica
em `VERSION`, conferida contra meta.xml/forwarder/changelog por teste).
Licencas de todos os componentes redistribuidos vao dentro do pacote em
`maizo/licenses/` (indice + fonte correspondente); pinos e hashes em
`release/PINS.json`. Processo de release, checksum e decisao sobre WAD:
`docs/RELEASE_LICENCAS_SUPORTE.md`. Suporte: `SUPPORT.md`; seguranca:
`SECURITY.md`.

## Desenvolvimento

Testes de host: `python3 -m unittest discover -s tools -p 'test_*.py'`.
A lista de atributos e o que falta provar no Wii físico estão em
`docs/PARA_99_PORCENTO.md`. Licenças de terceiros em `THIRD_PARTY.md`.
