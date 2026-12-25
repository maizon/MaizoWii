# WiiMC — fonte vendorizada

- Upstream: https://github.com/SuperrSonic/WiiMC-SSLC
- Ref pinada: `b1f212aeaa0638d654f949b9dc66d89df6d0be31`
- Licenca: GPL-3.0 (texto no proprio tree, quando o upstream o inclui; ver THIRD_PARTY.md)
- Arquivos de texto: copia fiel do upstream.
- Arquivos binarios: guardados como `<nome>.b64` (base64) porque o canal de push deste projeto so aceita UTF-8; `tools/vendor_materialize.py` decodifica e confere o SHA-256 contra `vendor/MANIFEST.json`.
- Adaptacoes MAIZO (HID etc.) NAO sao aplicadas aqui: sao aplicadas na hora de compilar por `tools/patch_upstreams.py` / `tools/patch_yawm.py` sobre a copia materializada.
- Arquivos podados na importacao (metadados de IDE/VCS, executaveis prontos, ferramentas Windows): 0

Poda cirurgica aprovada pelo Maicon em 2026-12-25: GUI + headers do MPlayer incluidos pela GUI + 5 arquivos .a originais do motor (byte a byte) + deps historicas portlibs/libogc podadas (libogc.zip: headers + 12 libs; portlibs.zip: headers + 10 libs). Fontes FFmpeg/MPlayer, DOCS, testes, WADs, midia de exemplo, SDL/wiirrlicht e libs de GameCube fora da poda; fonte correspondente completa no upstream pinado.
