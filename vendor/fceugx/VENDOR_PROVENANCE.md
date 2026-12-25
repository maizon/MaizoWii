# fceugx — fonte vendorizada

- Upstream: https://github.com/dborth/fceugx
- Ref pinada: `6d8d49dacf5a64877ad61fb742dbb0cff8026fdf`
- Licenca: GPL (texto no proprio tree, quando o upstream o inclui; ver THIRD_PARTY.md)
- Arquivos de texto: copia fiel do upstream.
- Arquivos binarios: guardados como `<nome>.b64` (base64) porque o canal de push deste projeto so aceita UTF-8; `tools/vendor_materialize.py` decodifica e confere o SHA-256 contra `vendor/MANIFEST.json`.
- Adaptacoes MAIZO (HID etc.) NAO sao aplicadas aqui: sao aplicadas na hora de compilar por `tools/patch_upstreams.py` / `tools/patch_yawm.py` sobre a copia materializada.
- Arquivos podados na importacao (metadados de IDE/VCS, executaveis prontos, ferramentas Windows): 5
