# libsmb2 — fonte vendorizada

- Upstream: https://github.com/dborth/libsmb2
- Ref pinada: `30b3f7b852f530082ad5675c65e7e0401d6db2d9`
- Licenca: LGPL-2.1/BSD-2-Clause (texto no proprio tree, quando o upstream o inclui; ver THIRD_PARTY.md)
- Arquivos de texto: copia fiel do upstream.
- Arquivos binarios: guardados como `<nome>.b64` (base64) porque o canal de push deste projeto so aceita UTF-8; `tools/vendor_materialize.py` decodifica e confere o SHA-256 contra `vendor/MANIFEST.json`.
- Adaptacoes MAIZO (HID etc.) NAO sao aplicadas aqui: sao aplicadas na hora de compilar por `tools/patch_upstreams.py` / `tools/patch_yawm.py` sobre a copia materializada.
- Arquivos podados na importacao (metadados de IDE/VCS, executaveis prontos, ferramentas Windows): 4
