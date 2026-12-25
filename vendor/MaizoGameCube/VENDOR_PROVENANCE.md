# MaizoGameCube — fonte vendorizada

- Upstream: https://github.com/maizon/MaizoNintendont
- Ref pinada: `35a6a0b9ba3fe0577098e92bcc9534bb5db615d6`
- Licenca: GPL-2.0 (kernel FIX94/Nintendont) + overlay Maizo (Lucide ISC nos icones) (texto no proprio tree, quando o upstream o inclui; ver THIRD_PARTY.md)
- Arquivos de texto: copia fiel do upstream.
- Arquivos binarios: guardados como `<nome>.b64` (base64) porque o canal de push deste projeto so aceita UTF-8; `tools/vendor_materialize.py` decodifica e confere o SHA-256 contra `vendor/MANIFEST.json`.
- Adaptacoes MAIZO (HID etc.) NAO sao aplicadas aqui: sao aplicadas na hora de compilar por `tools/patch_upstreams.py` / `tools/patch_yawm.py` sobre a copia materializada.
- Arquivos podados na importacao (metadados de IDE/VCS, executaveis prontos, ferramentas Windows): 0

MaizoGameCube aprovado pelo Maicon em 2026-12-25 ("Aprovo processar o MaizoGameCube e vendorizar no MaizoWii"): overlay do Maicon + kernel/loader upstream pinado (overlay maizon/MaizoNintendont + 29 icones PNG pre-renderizados (cairosvg, uma vez); kernel/loader FIX94/Nintendont @ c683db301c94 podado (sem controllerconfigs, sem DOL pronto, sem bin2h precompilado)). O passo inline de UI base do workflow do overlay vive em tools/maizogamecube_base_patch.py; a receita completa de build offline esta em tools/build_all.py (build_maizogamecube).
- Kernel upstream: FIX94/Nintendont @ `c683db301c941a64e6fe5cef6ac079bd1a726074` (GPL-2.0), em upstream/.
- Overlay: maizon/MaizoNintendont @ `35a6a0b9ba3fe0577098e92bcc9534bb5db615d6`, em overlay/.
