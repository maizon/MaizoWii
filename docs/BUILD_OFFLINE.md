# Compilar tudo a partir do repo (sem baixar nada)

Diretiva do Maicon (2026-12-25): **todos os módulos moram no repo
MaizoWii** — código-fonte integrado em `vendor/`, nenhum DOL pronto
baixado depois, nem no CI nem local, nem como reserva silenciosa.
Um clone + toolchain instalada = compila tudo offline.

## Como compilar

Pré-requisito único externo: **devkitPPC** (compilador + libogc),
grande demais para morar no repo. Instale uma vez pelo devkitPro
(https://devkitpro.org/wiki/Getting_Started) e defina `DEVKITPRO`
(ou use `/opt/devkitpro`).

```sh
git clone https://github.com/maizon/MaizoWii
cd MaizoWii
python3 tools/build_all.py            # frontend + módulos + pacote
python3 tools/build_all.py --only frontend
python3 tools/build_all.py --only snes9xgx,fceugx,yawm
python3 tools/vendor_materialize.py --list
```

Saídas: `boot.dol` (frontend), `build/modules/apps/<modulo>/boot.dol`,
`dist/` (ALL-IN-ONE). Se faltar módulo, o empacotador para com erro
claro listando o que falta — ele **não baixa** DOL oficial de reserva.

## O que mora no repo (`vendor/`)

| Módulo | Upstream | Ref pinada | Licença |
|---|---|---|---|
| usbloader_gx | wiidev/usbloadergx | e25c4f35 | GPL-3.0 |
| WiiSXRX | niuus/WiiSXRX | 2244789a | GPL |
| WiiSX | emukidid/pcsxgc | 322d8db0 | GPL-2.0 |
| snes9xgx | dborth/snes9xgx | b90c17a7 | GPL |
| fceugx | dborth/fceugx | 6d8d49da | GPL |
| vbagx | dborth/vbagx | d162dc62 | GPL |
| WiiMC | SuperrSonic/WiiMC-SSLC | b1f212ae | GPL-3.0 |
| yawm | modmii/YAWM-ModMii-Edition | 62205f9a | GPL-2.0 |
| libsmb2 | dborth/libsmb2 | 30b3f7b8 | LGPL-2.1/BSD |
| libwupc | FIX94/libwupc | 24145b35 | sem licença declarada |
| libwiidrc | FIX94/libwiidrc | 4e156201 | MIT |
| MaizoGameCube | maizon/MaizoNintendont (overlay) + FIX94/Nintendont (kernel) | 35a6a0b9 + c683db30 | GPL-2.0 (kernel) + overlay Maizo |

Refs completas, tamanhos e SHA-256 de cada binário:
`vendor/MANIFEST.json`. Cada tree tem `VENDOR_PROVENANCE.md`.

Formato: arquivos de texto são cópia fiel do upstream. Arquivos
binários (fontes, imagens, `.a` que o próprio upstream distribui)
ficam como `<nome>.b64` (base64), porque o canal de push deste
projeto só aceita UTF-8; binários grandes ficam como
`<nome>.xz.b64` (xz antes do base64, ~4x menor).
`tools/vendor_materialize.py` decodifica e confere o SHA-256 dos
bytes originais antes de compilar.

**WiiMC é uma poda cirúrgica** (aprovada pelo Maicon em 2026-12-25),
não a árvore inteira de 7.590 arquivos / ~124 MiB: moram no repo a
GUI (`source/` sem `mplayer/`), os headers do MPlayer que a GUI
inclui, os arquivos que o adaptador HID reescreve, os **cinco
arquivos `.a` originais do motor** (byte a byte, conferidos por
`tools/verify_wiimc_engine.py` — recompilar FFmpeg/MPlayer com GCC
moderno quebrou a reprodução no Wii real) e as dependências
históricas ABI-pareadas podadas em `vendor/WiiMC/deps/` (headers +
só as libs Wii que a GUI linka; libogc moderno com o motor antigo
deu tela preta). Fora da poda: fontes FFmpeg/MPlayer, DOCS, testes,
WADs, mídia de exemplo, SDL/wiirrlicht, libs de GameCube e
ferramentas de host — a fonte correspondente completa continua no
upstream pinado (`b1f212ae`). O alvo `WiiMC` do `build_all.py`
compila GUI/input com HID contra esse motor e essas deps num
prefixo privado, sem tocar na toolchain instalada. As fontes CJK idênticas do trio
GX moram uma vez só em `vendor/shared/gx-fonts/`. Adaptadores HID
MAIZO são aplicados na compilação (`tools/patch_upstreams.py`,
`tools/patch_yawm.py`) sobre a cópia materializada — o tree
vendorizado continua sendo o upstream puro pinado.

**MaizoGameCube mora no repo desde 2026-12-25** (o Maicon tornou o
maizon/MaizoNintendont público e aprovou processar a fonte):
`vendor/MaizoGameCube/overlay/` é o overlay dele (`src/` + scripts
`tools/integrate_*.py` + assets, ref `35a6a0b9`) e
`vendor/MaizoGameCube/upstream/` é o kernel/loader FIX94/Nintendont
pinado (`c683db30`, GPL-2.0), podado de `controllerconfigs/` (já
vendorizado à parte), do `loader.dol` pronto e dos binários host
`bin2h` (a fonte `main.c` fica; o build compila com o `cc` do host).
O passo inline de UI base do workflow do overlay virou
`tools/maizogamecube_base_patch.py`, e os 29 ícones PNG que o CI do
overlay rasterizava com cairosvg moram pré-renderizados em
`overlay/assets/generated/` (SVGs-fonte em `overlay/assets/icons/`,
Lucide ISC) — o build offline não precisa de cairosvg nem de rede.
O alvo `MaizoGameCube` do `build_all.py` reproduz a receita do CI
do overlay na mesma ordem (testes intercalados) e roda
`make forced`; pré-requisitos de toolchain: **devkitPPC** (loader) +
**devkitARM** (kernel). Saída em
`build/modules/apps/MaizoGameCube/boot.dol`, que o empacotador usa
por padrão (`--maizogamecube-dol` virou só override opcional).

Também vendorizados:

- `vendor/nintendont-controllers/` — 33 perfis `controller.ini`
  (texto) do FIX94/Nintendont no ref do kernel pinado.
- `vendor/wii-curl/` — pacotes portlib wii-curl/mbedtls/libwiisocket
  (`.b64` + `PACKAGES.json` com SHA-256) usados pelo frontend para
  baixar capas via HTTPS. São bibliotecas pré-compiladas do
  AndrewPiroli/wii-curl (curl é MIT-like, mbedTLS Apache-2.0);
  exceção binária documentada, instalada offline pelo build.
- `data/cacert.pem` — raízes CA Mozilla (já morava no repo).
- Ícones/assets-fonte em `assets/` (já moravam no repo).
- Brainslug HID: fonte própria em `integrations/brainslug_hid/`,
  alvo `brainslug` do `build_all.py`.

## O que ainda NÃO mora no repo (exato, sem silêncio)

1. **Toolchain devkitPPC/devkitARM/libogc e imagens de container
   do CI**: pré-requisito de instalação, não fonte do projeto. (O
   CI do overlay MaizoGameCube usava a imagem histórica
   `devkitpro/devkitppc:20210619`; compilar com toolchain atual
   ainda precisa de prova no Wii físico.)
2. **CI**: os workflows (`.github/workflows/`) foram apontados para
   `vendor/` + `tools/build_all.py` em 2026-12-25 (aprovação
   permanente do Maicon): nenhum job clona upstream nem baixa DOL;
   módulo que não compila falha o job, sem fallback silencioso, e o
   ALL-IN-ONE roda `verify_bundle.py --require-adapted`. Atenção: os
   runs de 2026-12-25 pararam em `startup_failure` com a anotação
   "Please verify your email address to run GitHub Actions
   workflows" — é verificação de e-mail da conta
   (https://github.com/settings/emails), não erro de workflow; sem
   verificar, nenhum run inicia.

## Atualizar um pin (mantenedor)

```sh
git clone <upstream> /tmp/mod && git -C /tmp/mod checkout <ref>
python3 tools/vendor_import.py <modulo> /tmp/mod \
    --upstream <owner/repo> --ref <ref> --license <licenca>
```

Isso regenera `vendor/<modulo>/` e `vendor/MANIFEST.json`. Build
nunca roda isso e nunca toca a rede.
