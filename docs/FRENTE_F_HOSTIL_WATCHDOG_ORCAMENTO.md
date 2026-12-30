# Frente F — ES-07 / ES-09 / PF-04 / PF-08 / HW-12 (host)

Implementação host-testável, fiada no código de produção. Nada aqui
foi provado no Wii físico; os limites honestos estão no fim.

## ES-07 Arquivos hostis (`include/hostile_guard.h`, `source/hostile_guard.c`)

- Probe limitado: no máximo 64 KiB de cabeçalho (meta.xml 256 KiB,
  CUE 64 KiB, capa PNG 3 MiB, diretório central ZIP limitado),
  tamanhos declarados conferidos contra o tamanho real em 64 bits.
- Cobre ISO Wii/GC truncada ou magic errado, WBFS, CISO, PS1
  vazio/incompleto, ZIP bomba (>256 MiB expandido, >128 MiB num
  arquivo, taxa >100:1 acima de 16 MiB, >1024 entradas, ZIP64,
  criptografado), meta.xml gigante, capa GXT/PNG inválida, CUE
  malformado/`..`, DOL inválido (seção fora do arquivo, fora de
  MEM1/MEM2, entry fora de texto, wrap de endereço).
- `library.c` sonda cada item novo/alterado, registra
  `hostile_error` só quando **bloqueante** (meta/capa ruim nunca
  condena o jogo), conta `hostile_bad` no status da indexação e
  persiste o erro no índice incremental. `main.c` recusa abrir item
  bloqueante com página de aviso e caminho de volta (A/B).
- DOL: `mz_dol_parse` é o validador compartilhado (big-endian
  byte a byte, host-safe); `launch.c` usa ele + checagem das
  regiões reservadas do bootstrap MEM2.

## ES-09 Watchdog / tela preta (`include/launch_watchdog.h`)

Arquitetura honesta: depois do handoff do bootstub o frontend não
existe, então nenhum watchdog em processo supervisiona o DOL filho.
O que é garantido:

1. Etapas pré-handoff (ler DOL, validar, gravar registro, entregar)
   com checkpoints contra deadline de 120 s; timeout/falha volta
   para a página de aviso nomeando módulo, etapa e erro.
2. Breadcrumb `maizo/launch-pending.txt` gravado no último momento
   reversível. No próximo boot, se existir, o frontend avisa qual
   foi o último lançamento, que o caminho de volta é HOME/RESET
   (sem desligar na tomada) e apaga o breadcrumb (sem loop de
   aviso). A tela "ABRINDO..." já anuncia esse caminho antes.

## PF-04 Orçamento de primitivas VI (`include/prim_budget.h`)

- `video_sw.c` conta cada primitiva emitida (rect/alpha/capa/ícone/
  clear) com área em pixels; `ui.c` abre/fecha o frame por página e
  backend, medindo só o desenho (present/vsync fora).
- Orçamento declarado: VI 2500 prims / 3×640×480 px por frame;
  GX 20000 / 24×640×480; frame 16667 µs. Estatísticas avg/p95/max
  e frames acima do orçamento (`mz_prim_format`).
- Degradação com histerese: tier reduzido corta partículas e
  reflexo; tier mínimo corta também glass/glow (painel chapado,
  borda nítida). Conteúdo essencial nunca é cortado.

## PF-08 Orçamento de módulo (`tools/module_budget.py`)

```
python3 tools/module_budget.py <dir-ou-dol...> [--format md|json]
  [--max-dol-mib 12] [--max-mem1-mib 24] [--max-mem2-mib 64]
  [--measure-read]
```

Tabela de release: tamanho, MEM1/MEM2 (seções+BSS do cabeçalho
DOL, mesmo contrato do validador de produção), SHA-256 e status;
exit ≠ 0 se inválido ou acima do orçamento. `--measure-read` mede
leitura+hash **no host** (proxy de tamanho, nunca tempo de launch
no Wii — coluna rotulada `host_read_ms`).

## HW-12 Testes comportamentais (`tools/test_frenteF_*.py`)

Compila o C de produção para host com ASan/UBSan e executa:
hostile scan/probe, DOL, watchdog (deadline, wrap de relógio,
breadcrumb hostil), orçamento de primitivas, `launch_args`
(Wii/GC/traversal), HID (`input_map`, remap com HOME fixo, wizard
com reports sintéticos) e config real (`config.c`+`settings.c`
compilados; `usb:/` é diretório relativo no Linux, então
load/save/clamp rodam de verdade).

## Limites (não provado)

- Sem Wii físico: tempos de launch, frametime real em 480i e o
  retorno HOME/RESET de um módulo travado seguem por provar.
- Orçamentos PF-04 são constantes declaradas, não medições no Wii.
- Breadcrumb aparece também após saída normal do jogo (o frontend
  não distingue); o aviso é neutro ("se abriu normal, ignore").
  Módulos adaptados apagarem o breadcrumb ao abrir é trabalho dos
  repos dos módulos.
- Probe ES-07 roda em item novo/alterado; item reaproveitado do
  índice carrega o erro persistido, sem re-sondar.
