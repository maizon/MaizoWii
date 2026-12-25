# WiiSX — fonte vendorizada

- Upstream: https://github.com/emukidid/pcsxgc
- Ref pinada: `322d8db0bcc9ae09f6b776b5930452360ea02863`
- Licenca: GPL-2.0 (texto no proprio tree, quando o upstream o inclui; ver THIRD_PARTY.md)
- Arquivos de texto: copia fiel do upstream.
- Arquivos binarios: guardados como `<nome>.b64` (base64) porque o canal de push deste projeto so aceita UTF-8; `tools/vendor_materialize.py` decodifica e confere o SHA-256 contra `vendor/MANIFEST.json`.
- Adaptacoes MAIZO (HID etc.) NAO sao aplicadas aqui: sao aplicadas na hora de compilar por `tools/patch_upstreams.py` / `tools/patch_yawm.py` sobre a copia materializada.
- Arquivos podados na importacao (metadados de IDE/VCS, executaveis prontos, ferramentas Windows): 27
