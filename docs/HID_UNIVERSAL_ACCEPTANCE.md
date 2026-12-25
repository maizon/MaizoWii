# Compatibilidade USB HID universal — contrato de aceite

O alvo é a **classe de gamepads USB HID**, não um VID/PID específico. Microntek 0079:0006 e Twin 0810:0001 são fixtures de teste, não exceções codificadas. A referência comportamental é o Nintendont; sua implementação IOS/HID não pode ser transplantada automaticamente para qualquer homebrew.

## Requisitos verificáveis

1. Enumerar dispositivos HID, interfaces, endpoints e descritores; registrar VID/PID e interface, sem presumir que um VID/PID representa sempre um gamepad.
2. Interpretar report descriptors HID e report IDs quando suportados; perfis compatíveis com controller.ini do Nintendont como fallback explícito. Não declarar suporte automático a protocolos proprietários.
3. Tratar eixos, D-pad/hat, botões, deadzone, gatilhos, múltiplos report IDs, MultiIn, desconexão e reconexão sem bloquear o loop de interface.
4. Exibir diagnóstico: estado, VID/PID, interface, report ID, perfil ativo, erro de abertura/leitura e limites do IOS.
5. Frontend, WiiMC, WiiSXRX, SNES9x GX, FCE Ultra GX, VBA GX, USB Loader GX e instalador devem aceitar navegação HID no Wii real. Nintendont mantém sua implementação nativa, sem regressões.
6. Cada módulo exige: build DOL adaptado sem fallback, teste automatizado de parser/mapeamento com fixtures, teste de botões e reconexão no Wii, registro de evidência. CI verde com fallback **não** atende ao aceite HID.
7. O instalador nunca grava NAND sem confirmação e mecanismo documentado de recuperação. WAD requer validação independente do forwarder HBC DOL.

## Matriz de teste no console

Para cada módulo: registrar build SHA, IOS ativo, porta USB, controle, VID/PID, descriptor/report ID, entrada de todos os botões, D-pad, analógicos, unplug/replug, retorno ao frontend e resultado PASS/FAIL. Testar ao menos um gamepad HID padrão além dos dois dispositivos de referência. Se não houver Wii físico, marcar NOT TESTED.

## Estado observado em 04/11/2026

Workflow 41816282992: compilação de WiiSXRX e outros adapters com estágio DOL; WiiMC executou etapa de fallback (Stage patched DOL: skipped; Report fallback: success). Portanto o sucesso do workflow não prova WiiMC adaptado, compatibilidade HID física nem aceite universal. Nenhum item de compatibilidade física deve ser encerrado com base apenas nessa execução.


## Nova implementação de base (candidato de integração)
- `integrations/maizo_report.h`: parser C portátil de descritor
  gamepad/joystick padrão, com report ID, deslocamentos em bits, campos
  de botões, eixos e hat; limites de leitura e rejeição de mouse.
- `integrations/maizo_hid.inc`: prioriza perfis Nintendont/local quando
  presentes; sem perfil, consulta descritor USB HID e só aceita Gamepad
  convencional. O código passou a ser compartilhado pelo frontend e adapters.
- O instalador YAWM possui patch de navegação HID mantendo confirmação de
  WAD. A variante só poderá ser marcada adaptada após build sem fallback.
- Escopo NÃO fechado: periféricos de múltiplas interfaces, vários receptores
  físicos simultâneos, arrays complexos, layouts proprietários e retorno
  seguro após trocas de IOS exigem testes extras.

## Roteamento MultiIn 0–4
O roteador `integrations/maizo_multi.h` implementa exatamente os formatos
documentados no Nintendont: modo 1 filtra relatório por primeiro byte; modo
2 usa o primeiro byte como porta; modo 3 carrega N pads no mesmo relatório,
onde `MultiInValue` é o tamanho de cada bloco em BYTES (não número de
controles); modo 4 usa pacotes separados indexados de 1 até
`MultiInValue`. São validados número de portas, tamanho do buffer e
limites individuais. Isso não significa que receptores com protocolo
proprietário ou XInput passem a ser reconhecidos sem driver.

**Compatibilidade de splitters — correção posterior:** em MultiIn=2, valor mínimo 0 continua aceitando pacotes indexados de 1 a 4; em MultiIn=3, `MultiInValue` é o stride em bytes, blocos finais incompletos são ignorados e o recebimento nunca ultrapassa quatro portas. São limites de interpretação, não prova de compatibilidade com um receptor físico.

**Report IDs USB HID:** o interpretador de descritores aceita IDs de 1 a 255, conforme o campo de 8 bits do padrão HID, em vez de bloquear incorretamente valores acima de 15. O teste C exercita ID 0xFE e rejeita ID 0xFF quando ele não está no descritor. Isso melhora cobertura de dispositivos genéricos, mas não emula XInput.

**USB vendor-class fallback:** o driver consulta primeiro a interface USB HID e, em segunda tentativa, somente interfaces vendor-class de dispositivos com `controller.ini` coincidente. Isso pode ajudar adaptadores que expõem relatórios HID por endpoints de interrupt mesmo com classe de interface 0xFF, mas não emula comandos de inicialização XInput/proprietários. Largura wMaxPacketSize é validada antes da conversão para u8.

## HID dentro dos jogos de Wii (Brainslug)

`integrations/brainslug_hid/` implementa o caminho do wup-028-bslug
(Chadderz, MIT) generalizado: hooks PAD por símbolos + `/dev/usb/hid`
v4/v5 + parser de descritor do projeto, até 4 gamepads como portas
GameCube, lançado pelo USB Loader GX via alternative DOL. Detalhes,
limites e roteiro: `docs/HID_BRAINSLUG_JOGOS.md`. Estado: mapeamento
e empacotamento testados no host; **NOT TESTED** no Wii físico, `.mod`
ainda não compilado (sem toolchain PPC na rodada). Não fecha IN-15
(módulos adaptados) nem prova compatibilidade física.

**Modos WPAD emulados (v1.1, IN-18):** o mesmo módulo alterna por
gamepad entre GC, Wiimote+Nunchuk e Classic segurando o Select
(≥800 ms), hookando `WPADRead`/`WPADProbe`/`WPADSetDataFormat` do
SDK como substituições opcionais (símbolos do netslug MIT), com IR
absoluto no stick direito e shake sintético — conceito dos modelos
Fakemote (xerpi)/GC2Wiimote/ProMote, que emulam no IOS; aqui é no
WPAD do processo do jogo. MotionPlus/giroscópio não são emulados.
Mapeamentos e gesto testados no host; **NOT TESTED** no Wii físico.

## Correções WiiMC+HID (host, sem evidência física nova)

- `media_hid=0` era ignorado quando o filme estava em partição além de
  `usb1:`/`sd1:` (o preflight reescreve o caminho) e no modo navegador
  com padrão de TV forçado (DOL adaptado servindo o navegador). O
  registro de lançamento agora é validado (header exato, `system=7`,
  arquivo exato em qualquer `usbN:`/`sdN:`) e o frontend apaga o
  registro obsoleto do outro dispositivo.
- O snapshot de reprodução (`maizo_hid_tick_attached`, antes gerado por
  string no patch) ignorava `media_hid=0`; agora vive em
  `integrations/maizo_hid.inc`, respeita a preferência, zera botões na
  desconexão e não enumera USB/FAT no loop quente.
- Varredura de attach na GUI ganhou backoff (120→600 frames): sem
  controle, ela enumerava dispositivos e sondava `controller.ini` no
  FAT a cada 120 frames para sempre, ao lado do disco USB montado.
- Saída do WiiMC adaptado registra detach HID via `atexit` (fecha só o
  dispositivo HID; não derruba a pilha USB que o disco pode estar
  usando para gravar settings).
- Settings do WiiMC vindas do registro são clampadas às faixas da UI;
  registro truncado/adulterado não empurra `WiiSettings` fora do que a
  interface produz.
- Pacote sempre preserva `WiiMC-official` (também em fallback) e
  `verify_bundle.py --require-adapted` bloqueia release com fallback.
  CI verde com fallback continua **não** sendo aceite HID.
- Testes host: `tools/test_wiimc_hid_bugs.py` (lógica C real compilada
  com stubs USB + overlay/verify reais). **NOT TESTED** no Wii físico:
  navegar/reproduzir/sair só com HID, coexistência com disco USB e
  retorno ao frontend continuam pendentes de hardware (IN-15/MD-06).
