# Estudo de dashboards — Aurora, Freestyle, PS4, PS5, Xbox Series

Base homebrew, sem produto comercial: replicamos **layout e
funcionamento (UX)**, sem assets, artes, fontes, sons ou marcas
proprietárias de Microsoft/Sony. Tudo desenhado proceduralmente no
teto do Wii: 640×480, GX padrão, VI fallback, CRT 240p/480i.
Método ECC (poder máximo): plan → test (TDD) → implement → review →
verify. Skills usadas nesta rodada estão no relatório da rodada.

## O que cada referência faz × o que o MaizoWii replica

| Referência | Funcionamento | Replicado | Wii não sustenta (honesto) |
|---|---|---|---|
| **Aurora Dashboard** (Xbox 360) | coverflow 3D inclinado, capas grandes, filtros, quick-view, file manager, settings | coverflow de 7 capas com wrap, chão/reflexo, chips de filtro (sistema/favoritos/posição), deck com jogo em foco | blur/reflexo em tempo real, skins XML livres, TU/DLC, file manager completo |
| **Freestyle Dash** (Xbox 360) | NXE-like, coverflow, menus por categoria, capas | categorias = sistemas na topbar, coverflow, Guide com categorias | rede social/Link, skins livres |
| **PS4** | fileira horizontal de tiles (Dynamic Menu), fundo dinâmico, Library com filtros, Quick Menu lateral | fileira tile grande + tiles, fundo = capa do jogo focado escurecida, Quick Menu = Guide lateral | vídeo de fundo, overlay sobre jogo rodando |
| **PS5** | fundo full-screen da arte do jogo, ícones no topo, Control Center (cards), busca global | crossfade de fundo GX (véu no VI), cards focáveis Continuar/Favoritos, busca em todos os sistemas, scrim de título | Activity Cards sociais, suspensão/Quick Resume real |
| **Xbox Series X/S** | tiles Fluent quadrados, Guide overlay lateral, grupos/pins, Quick Resume conceitual | tiles quadrados com glow de foco, Guide glass sobre a página, pins = favoritos, Continuar jogando = recentes reais | Quick Resume real (suspender vários jogos), loja/nuvem |

## Decisões desta rodada

1. **Prateleira de cards focável** na home Moderno: Baixo entra nos
   cards (Continuar jogando / Favoritos / Meus jogos / Configurações),
   Cima volta, A executa. Antes os cards eram só desenho
   (affordance falsa). L/R continua trocando plataforma.
2. **Guide / Control Center**: START/HOME abre painel glass à direita
   sobre a página atual (home/biblioteca/detalhe/busca visíveis
   atrás), com status USB/SD/GX-VI. B/START fecha, foco contido.
3. **Coverflow Aurora** (layout Original): 7 capas inclinadas com
   wrap nas pontas, linha de chão, reflexo no centro, chips de
   filtro. Mesmo código GX/VI (tilt é transform de quad).
4. **Busca global**: busca varre todos os sistemas
   (`SYSTEM_COUNT` = wildcard em `library_visible/total`), resultado
   lança/detalha/favorita no sistema certo.
5. **Tokens + scrim adaptativo**: linguagem única de raio/gutter/
   scrim; véu do fundo fica mais forte sobre capa clara
   (luminância de `cover_tint`) para contraste em CRT; `title_scrim`
   atrás do bloco de título.

Tudo pelo `Input` abstrato: Wiimote/Nunchuk/Classic, GameCube
nativo, USB HID genérico e teclado USB navegam igual.

## Limites conhecidos

- Sem blur real (GX/VI): glass é alpha em camadas.
- VI não faz crossfade de fanart (orçamento de frame): véu escuro.
- Quick Resume/Activity/loja: conceitual apenas (recentes/favoritos
  locais), sem suspensão de jogos.
- Validação visual final precisa do Wii físico (GX e VI, CRT e LCD).

## Nota CI (2026-12-30)

Runs completos ficaram presos/cancelados no grupo de concorrência
`maizo-build-refs/heads/main`. Diretiva vigente: CI compila só o
frontend por enquanto — commits com `[frontend-only]` na mensagem
pulam adapted/all-in-one/smoke e provam o job `frontend` isolado.
