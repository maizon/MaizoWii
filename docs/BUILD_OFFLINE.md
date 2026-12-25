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
| yawm | modmii/YAWM-ModMii-Edition | 62205f9a | GPL-2.0 |
| libsmb2 | dborth/libsmb2 | 30b3f7b8 | LGPL-2.1/BSD |
| libwupc | FIX94/libwupc | 24145b35 | sem licença declarada |
| libwiidrc | FIX94/libwiidrc | 4e156201 | MIT |

Refs completas, tamanhos e SHA-256 de cada binário:
`vendor/MANIFEST.json`. Cada tree tem `VENDOR_PROVENANCE.md`.

Formato: arquivos de texto são cópia fiel do upstream. Arquivos
binários (fontes, imagens, `.a` que o próprio upstream distribui)
ficam como `<nome>.b64` (base64), porque o canal de push deste
projeto só aceita UTF-8; `tools/vendor_materialize.py` decodifica e
confere o SHA-256 antes de compilar. As fontes CJK idênticas do trio
GX moram uma vez só em `vendor/shared/gx-fonts/`. Adaptadores HID
MAIZO são aplicados na compilação (`tools/patch_upstreams.py`,
`tools/patch_yawm.py`) sobre a cópia materializada — o tree
vendorizado continua sendo o upstream puro pinado.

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

1. **WiiMC** (SuperrSonic/WiiMC-SSLC @ b1f212ae, GPL-3.0): a árvore
   pinada tem **7.590 arquivos / ~124 MiB** (MPlayer+FFmpeg inteiros,
   `libavcodec.a` de 31 MiB, zip de portlibs/libogc históricas de
   21 MiB). Não cabe de forma sensata no canal de push UTF-8
   (≤2.000 arquivos/16 MiB por snapshot) nem faz sentido inflar o
   repo com isso sem poda cirúrgica do que o build realmente usa
   (GUI + headers + `.a` do MPlayer). Enquanto isso, o pacote exige
   um DOL do WiiMC **compilado da fonte pinada** em
   `build/modules/apps/WiiMC/boot.dol` — nunca o binário oficial
   baixado. Próximo passo: vendorizar a poda (GUI + libs) com
   aprovação do Maicon para processar a árvore upstream.
2. **MaizoGameCube** (loader do Maicon, repo privado
   maizon/MaizoNintendont): o conector GitHub lê o repo, mas só
   arquivo a arquivo — não há download em massa da árvore para
   importar. O gancho está pronto: `build_all.py
   --maizogamecube-dol <boot.dol compilado da fonte do loader>` e o
   empacotador falha fechado sem ele. Para morar no repo de verdade,
   o Maicon pode tornar o MaizoNintendont público ou autorizar uma
   importação arquivo a arquivo do loader.
3. **Toolchain devkitPPC/libogc e imagens de container do CI**:
   pré-requisito de instalação, não fonte do projeto.
4. **CI**: os workflows (`.github/workflows/`) ainda clonam os
   upstreams e o job ALL-IN-ONE chamava o empacotador esperando
   download de DOLs. O empacotador agora **não baixa nada** e falha
   claro se os módulos compilados não estiverem presentes; apontar
   os workflows para `vendor/` + `tools/build_all.py` exige editar
   workflow, que o conector não permite — precisa ser feito pelo
   Maicon no GitHub ou com permissão de workflow. O critério atual
   dele continua: job `frontend` verde.

## Atualizar um pin (mantenedor)

```sh
git clone <upstream> /tmp/mod && git -C /tmp/mod checkout <ref>
python3 tools/vendor_import.py <modulo> /tmp/mod \
    --upstream <owner/repo> --ref <ref> --license <licenca>
```

Isso regenera `vendor/<modulo>/` e `vendor/MANIFEST.json`. Build
nunca roda isso e nunca toca a rede.
