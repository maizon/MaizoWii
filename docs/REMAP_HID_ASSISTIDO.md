# Remapeamento (IN-08) e perfil HID assistido (IN-14)

Implementação host da Frente A. Nada aqui é prova de hardware: captura
real, reconexão e respeito dentro de cada módulo exigem Wii físico.

## IN-08 — remapeamento por global / sistema / jogo

Entrada: Opções Gerais → Diagnóstico de Controles → **Remapear Botões**.
Escopo cicla com esquerda/direita na primeira linha: GLOBAL, SISTEMA
(sistema atual) ou JOGO (jogo dos Detalhes; sem jogo selecionado a tela
avisa). `A` numa linha abre a captura "aperte o botão": solte tudo,
aperte um botão só; HOME ou 10 s cancela; dois botões juntos são
recusados e pede de novo.

Modelo (`integrations/maizo_remap.h`, via `include/input_remap.h`):
permutação das 15 ações abstratas do frontend. Capturar troca as fontes
de duas ações, então nenhuma ação some ou duplica e CONFIRMAR/VOLTAR
sempre existem em algum botão. **HOME é fixo** (recuperação). Linha
"Restaurar padrão do escopo" apaga a camada.

Persistência validada na leitura (linha inválida é ignorada, nunca
aplicada pela metade):

- global e por sistema: `remap_global=` / `remap_sys_<n>=` em
  `maizo/settings.ini`;
- por jogo: `remap_game=` no perfil do jogo
  (`maizo/game-profiles/<hash>.ini`);
- resolução: jogo > sistema > global > identidade;
- no lançamento, o efetivo vai no `maizo-launch.txt`
  (`input_remap=` + `input_remap_scope=`).

### Onde respeita / onde NÃO respeita (declarado também na tela)

| Contexto | Respeita? |
| --- | --- |
| Frontend (Wiimote, Nunchuk, Classic, GameCube, USB HID, teclado) | **Sim**, na máscara abstrata comum. Dois botões físicos que já produzem a mesma ação são indistinguíveis; direção analógica captura como ação de direção. |
| Módulos adaptados PS1/SNES/NES/GBA/GB/WiiMC | **Só o USB HID** do shim adaptado (`maizo_hid.inc` lê o launch record e troca os bits PAD). Wiimote/Classic/GameCube nativos do módulo **não** são remapeados. PAGINA ACIMA/ABAIXO não têm bit PAD: alvo alimentado por elas não faz nada no módulo. |
| Wii (USB Loader GX + jogo) | **Não.** Só o frontend usa. |
| GameCube (MaizoGameCube) | **Não** o remapeamento; ele usa o `controller.ini` dele (que o assistente abaixo grava). |
| Homebrew qualquer | **Não.** Só o frontend usa. |

Módulo adaptado lançado fora do Maizo pode ler um `maizo-launch.txt`
velho (mesmo contrato já usado por vídeo/TV): o remapeamento HID pode
valer até o próximo lançamento pelo Maizo sobrescrever o registro.

## IN-14 — perfil HID assistido (`controller.ini`)

Entrada: Diagnóstico de Controles → **Perfil HID Assistido**. Navegue
com Wiimote/GameCube/teclado (o controle USB sendo perfilado não dirige
a tela); conecte o controle USB, solte tudo e confirme o neutro com
`A` no outro controle. Depois aperte, um por passo: A, B, X, Y, L, R,
Z/Select, Start, Power/Home, D-pad (4), analógicos (direita/baixo).
Direita pula, esquerda volta e limpa o passo. Candidato precisa repetir
em 2 relatórios iguais; duplicado e ambíguo são recusados.

Ao salvar: valida com a semântica do loader, grava
`controllers/VID_PID.ini` (USB e SD montados; perfil anterior vira
`.bak`), desarma a captura e força re-attach do HID para usar sem
reiniciar — se não pegar, reiniciar o Maizo é o caminho declarado.
Formato é o dialeto Nintendont que o loader do frontend e o
MaizoGameCube já leem (VID/PID hex, offset decimal + máscara hex,
`DPAD=0/1`, eixos `StickX=<hex>,10,00`).

Controle desconhecido: enquanto o assistente está armado, uma interface
**HID-class** sem perfil/descritor é aberta só para captura crua
(relatórios nunca viram botões no menu). Teclado/mouse boot são
excluídos; um segundo controle HID não é capturado (vale o já aberto).

### Limites honestos do assistente

- Botão precisa ser **um bit que liga** contra o neutro; botão
  multi-bit ou gatilho analógico é recusado como ambíguo.
- D-pad: bits individuais ou **hat padrão de 8 vias** (cardeais em
  passos 0/2/4/6 do nibble; diagonais derivadas só nesse padrão).
  Hat fora do padrão ou parcial não salva como `DPAD=1`.
- Eixo precisa ser **byte único 8 bits, centro ~128, crescente** para
  direita/baixo (convenção do loader). Invertido, fora do centro ou
  16 bits é recusado, nunca salvo errado.
- Exige A, B e pelo menos 4 botões/direções (mínimo do loader).
- **Não gera perfil**: XInput/vendor-class sem interface HID,
  Bluetooth genérico, receptor com inicialização especial, MultiIn e
  relatório com report-ID multiplexado.
- Select vira a tecla **Z** e Power/Home vira **Power** (HOME no
  frontend); o dialeto não tem Select separado no parser atual.
