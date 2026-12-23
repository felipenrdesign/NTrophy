# Decisões

Cada decisão com data, marco e motivo. A mais recente fica no fim.

## D-001 · Versões fixadas dos submódulos (M0)

| Submódulo | Versão | Commit |
| --- | --- | --- |
| `third_party/rcheevos` | v12.5.0 | `1433173` |
| `third_party/mbedtls` | v3.6.8 | `82e6999` |
| `third_party/stb` | master | `2186693` |
| `third_party/ark4` | master | `7c03c37` |

- **mbedTLS 3.6 LTS em vez de 4.x:** a 4.x move a criptografia para o TF-PSA-Crypto e muda a API para PSA, o que aumenta o código e a memória. A 3.6 tem suporte de longo prazo e cobre TLS 1.2 com ECDHE e AES-GCM, que é o que a seção 11 pede.
- **ARK-4 como submódulo inteiro:** são cerca de 100 MB, mas os headers do SystemCtrl (`common/include/systemctrl.h`) e os stubs (`libs/SystemCtrlForKernel`) ficam juntos e na mesma versão. O CI ainda não baixa submódulos; isso muda quando o M1 usar o SystemCtrl.
- **Licença:** o plugin vai linkar os stubs do SystemCtrl do ARK-4 (GPLv3) a partir do M1. A licença do projeto continua em aberto (seção 12).

## D-002 · Console PSP no rcheevos (M0)

Confirmado: `RC_CONSOLE_PSP = 41` em `third_party/rcheevos/include/rc_consoles.h:56`. A tabela de regiões fica em `src/rcheevos/consoleinfo.c:826-831`:

| Endereço RA | Endereço real | Região |
| --- | --- | --- |
| `0x00000000`-`0x007FFFFF` | `0x08000000` | Kernel RAM |
| `0x00800000`-`0x01FFFFFF` | `0x08800000` | System RAM |
| `0x02000000`-`0x03FFFFFF` | `0x0A000000` | Extended RAM |

A validação com um jogo real fica para o M3.

## D-003 · Build PSP com CMake do pspdev (M0)

- O plugin usa `add_prx_module` (`psp/share/AddPrxModule.cmake` do pspdev) com `-nostdlib` e as bibliotecas de `USE_KERNEL_LIBS=1` do `build.mak` (linhas 90-91). Assim ele importa `ThreadManForKernel` e `IoFileMgrForKernel`, não as versões de usuário.
- O `pspdev.cmake` define `_PSP_FW_VERSION=600`. O CMake do projeto remove essa definição e usa 661.
- Flags `-Os -G0 -fno-pic -fshort-wchar -mno-check-zero-division`, as mesmas dos módulos do ARK-4 (`extras/modules/deadef/Makefile`).
- O build falha se `ntrophy.prx` passar de 150 KB (`cmake/CheckSize.cmake`).

## D-004 · Build local sem Docker (M0)

O ambiente de desenvolvimento usado no M0 não tem Docker funcional, e o pacote binário do pspdev exige glibc 2.38. Por isso o build PSP do M0 foi verificado no GitHub Actions (job `psp`, imagem `pspdev/pspdev:latest`). O build de host roda localmente; os sanitizers rodam no CI, porque o ambiente local não tem as bibliotecas de runtime do ASan.

## D-005 · Prova de carga do plugin no M0

Sem hook ainda, o plugin precisa de um sinal visível de que carregou. Ele grava uma linha em `PSP/COMMON/NTROPHY/ntrophy.log` dois segundos depois de iniciar, em `ms0:` (ou `ef0:` no PSP Go, com o outro como alternativa). É uma escrita por início de jogo, fora de qualquer caminho de frame. A rotação de 64 KB entra junto com o log definitivo.

## D-006 · M0 aceito no hardware (M0)

Em 21/12/2026, no PSP-3000 com ARK 5.2.2, o gerenciador abriu e saiu sem erro, e o plugin carregou em Midnight Club: L.A. Remix sem afetar o jogo (`docs/TESTE_M0.md`, "Resultados"). Isso confirma, nessa versão do ARK, o arquivo `ms0:/SEPLUGINS/PLUGINS.TXT` e o formato de linha `game, <caminho>, on`. O critério de aceitação do M0 está cumprido.

## D-007 · Popup composto uma vez, misturado a cada frame (M1)

O popup é composto numa imagem RGBA pré-multiplicada de 236×44 (41 KB) quando começa a aparecer, na thread do plugin. O hook só mistura essa imagem no framebuffer, com a opacidade e o deslocamento do momento: uma leitura e uma escrita por pixel, sem texto nem formas no caminho do frame. A alternativa (desenhar tudo a cada frame) faria várias passadas pela VRAM, que é lenta para ler. O contrato entre thread e hook está em `core/include/nt/nt_overlay.h`.

## D-008 · Atlas de fonte versionado (M1)

`core/src/nt_font_data.c` é gerado por `tools/gen_font` (stb_truetype) e vai para o git. Gerar durante o build exigiria um compilador de host dentro do build cruzado do PSP. O teste `font_data_up_to_date` regenera o arquivo e falha se ele divergir. Detalhes:

- Fontes: Inter 4.1 no primeiro layout, trocada pela M PLUS 1p em D-010. Os tamanhos da seção 7 são tamanhos de em, como `font-size` em CSS.
- Alfa de 4 bits: cerca de 12 KB de bitmaps para as duas fontes, metade do que custaria com 8 bits, sem diferença visível em texto deste tamanho.
- Cobertura: ASCII, Latin-1 e U+2026. Caractere fora disso vira "?". Sem kerning na v1.

## D-009 · Regras do popup (M1)

- **Tiers:** a especificação lista 0-5, 10 e 25+. Os valores intermediários ficam: até 9 bronze, 10 a 24 prata, 25 ou mais ouro.
- **Fila cheia:** o sexto popup pendente é descartado e contado em `dropped`. O troféu continua gravado no journal; só o aviso visual se perde.
- **Formatos de pixel:** layout de bits conferido em `refs/pspsdk/src/debug/scr_printf.c:41-74`. O alfa de destino nunca é alterado.
- **Tempo:** contador de 32 bits em microssegundos, usando só diferenças, então a volta do contador (a cada 71 minutos) não quebra a animação. Os testes começam perto da volta de propósito.

## D-010 · Fonte M PLUS 1p (M1)

A fonte do sistema do PSP (FOT-NewRodin) é proprietária. A M PLUS 1p (SIL OFL 1.1) tem desenho próximo, de sans geométrica japonesa, e substitui a Inter. Para nitidez sem hinting na tela do PSP:

- Linha 1 em Bold e linha 2 em Medium, as duas com 12 px de em.
- `tools/gen_font` ajusta a escala para a altura-x cair num pixel inteiro e aplica gama 0,85 ao alfa, o que engrossa um pouco as bordas do texto claro sobre fundo escuro.
- As TTFs completas (cerca de 1,7 MB cada, por causa dos glifos japoneses) ficam em `assets/fonts/` porque o ambiente não tem ferramenta de subset. O PRX só leva o atlas gerado (cerca de 12 KB).

## D-011 · Novo layout do popup, pedido em 21/12/2026 (M1)

- Faixa retangular de 256×44 encostada na borda esquerda, que entra e sai pela esquerda. Cantos retos e sem contorno no lado da tela.
- Linha 1 "Troféu Conquistado!"; linha 2 com o troféu do tier na frente do nome da conquista. Os pontos saem do popup.
- Ícone padrão igual para todos os tiers: degradê claro como o início do PSP, com o troféu na cor do fundo do popup.
- Translucidez mantida em 88%.
- **Logo do PlayStation não entra.** É marca registrada da Sony, e a seção 12 da especificação proíbe marcas e ícones da Sony no projeto. O lado direito fica vazio: a marca própria "NT" foi testada e removida a pedido, e o espaço extra vai para o nome da conquista.

## D-012 · Interface do gerenciador no estilo do PS3 (M4)

Pedido em 21/12/2026: a consulta de troféus no gerenciador segue o gerenciador de troféus do PS3 (lista de jogos com progresso; dentro do jogo, lista de troféus com ícone, nome, descrição, tier e data). Registrado na seção 10 da especificação para o M4, com arte própria.

## D-013 · Hook de vídeo no plugin (M1)

- `sceDisplaySetFrameBuf` (NID 0x289D82FE, `sceDisplay_Service`) é achada com `sctrlHENFindFunction` e trocada na tabela de syscalls com `sctrlHENPatchSyscall`, como o ARK-4 faz em `core/compat/vita/filesystem.c:146`. O hook pega só as chamadas do jogo (modo usuário).
- O desenho usa o espelho sem cache do framebuffer (endereço com o bit 0x40000000). Assim o display vê a escrita sem writeback de cache. Só são aceitos framebuffers inteiros na VRAM ou na RAM principal, com stride entre 480 e 1024.
- O módulo usa o atributo 0x1007 (kernel e sem descarregamento), como o `bsod` do ARK-4, porque a tabela de syscalls aponta para o código dele.
- O plugin não inclui `systemctrl.h`: a linha 163 declara `sceKernelQuerySystemCall` com tipo diferente do pspsdk atual. As duas funções usadas são declaradas em `plugin/hook.c`, copiadas das linhas 400 e 499 do header. Os stubs vêm de `libs/SystemCtrlForKernel/SystemCtrlForKernel.S`, compilados só para essas funções (`plugin/stubs/`).
- Memória: imagem do popup de 45 KB e estado da fila de 6 KB, estáticos no BSS do PRX. O arquivo `ntrophy.prx` tem 30 KB.
- Risco conhecido: se outro plugin trocar a mesma syscall antes, o `sctrlHENPatchSyscall` do NTrophy pode não achar a entrada. O log mostra `hook ok` mesmo assim; se o popup não aparecer num jogo com outro plugin de overlay, esse é o primeiro suspeito.

## D-014 · Medição do desenho no hardware (M1)

O hook mede cada quadro com `sceKernelGetSystemTimeLow` e acumula quadros, média e máximo. A thread grava uma linha no log quando o popup termina. É o dado para o critério "desenho em menos de 1 ms". Se passar disso, a otimização mais provável é pular os pixels de fundo puro com um caminho rápido por linha.

## D-015 · Combinação do popup de teste (M1)

A combinação L + R + START parecia conflitar com outro plugin no teste de 21/12/2026. Passou para L + R + baixo no direcional, que não usa START nem SELECT, os botões mais disputados por plugins de menu.

## D-016 · Popup apagado pelo GE e custo de 4 ms (M1)

Log do GTA: Vice City Stories no PSP-3000, em 21/12/2026. O jogo usa 3 buffers na VRAM (0x04088000, 0x04110000 e 0x04178000), com 512 de stride, formato 8888 e sync 1. O hook desenhava em todos os quadros (`chamadas` = `quadros desenhados`), e mesmo assim o popup só aparecia no menu de pausa. Cada desenho levava 4,2 ms, com máximo de 4,8 ms.

- **Causa provável do sumiço:** o jogo entrega o buffer ao display antes de o GE terminar de desenhar nele. O GE escreve depois e apaga o popup. No menu, o GE termina antes.
- **Correção:** com popup ativo, o hook chama `sceGeDrawSync(0)` antes de desenhar. A espera só acontece durante os 4,5 s do popup. O log passa a mostrar a espera média.
- **Causa do custo:** leitura da VRAM sem cache, pixel a pixel. Agora o hook lê e escreve pelo endereço com cache, invalida as linhas do popup antes e faz writeback depois. A mistura em 8888 passou a tratar dois canais por multiplicação, com resultado idêntico ao caminho geral (teste em `tests/test_pixel.c`).
- Alternativa, se a espera pelo GE derrubar o fps: desenhar pelo próprio GE, com uma lista enfileirada depois da do jogo. É mais complexo e fica para depois da medição.

## D-017 · Três modos de desenho em teste (M1)

Com a espera pelo GE (D-016), o popup passou a piscar no GTA VCS e sumiu do Midnight Club, que antes funcionava. Em vez de adivinhar a cada rodada no hardware, o plugin de diagnóstico tem três modos, trocados com L + R + cima. O modo aparece no título do popup e em cada linha do log:

1. **quadro:** desenha no hook de `sceDisplaySetFrameBuf`, sem esperar o GE (comportamento do primeiro teste, agora pelo cache).
2. **quadro+GE:** igual, mas espera o GE (D-016).
3. **vblank:** uma thread de prioridade 0x11 acorda no início de cada vblank e desenha no buffer que acabou de entrar na tela, lido com `sceDisplayGetFrameBuf`. O GE já terminou esse buffer. Cada buffer recebe o popup uma vez. É o modo inicial.

O modo que funcionar em mais jogos vira o padrão. Se nenhum servir, o próximo passo é desenhar pelo GE.

## D-018 · O que o log do modo 2 mostrou (M1)

O log enviado em 21/12/2026 ainda era da versão com espera pelo GE (sem "modo" nas linhas):

- **GTA VCS:** na maior parte dos quadros, `sceGeDrawSync` falhou (por exemplo, 69 recusados em 74 chamadas). Isso indica que o jogo troca o buffer num contexto em que não dá para esperar, provavelmente uma interrupção. Por isso o popup piscava.
- **Midnight Club:** 0 chamadas de troca de buffer durante os popups. O jogo desenha sempre no mesmo buffer (0x04000000), então os modos 1 e 2 não têm onde desenhar.
- **Custo:** cerca de 1,9 ms por quadro, ainda acima da meta de 1 ms.

Mudanças no modo 3 (vblank):

- Redesenha a cada vblank quando o jogo redesenha o buffer, inclusive em jogos de buffer único. Para não misturar o popup duas vezes no mesmo buffer, guarda 4 pixels de controle por buffer depois de desenhar e só redesenha se eles mudaram.
- O cache é tratado com 2 chamadas `sceKernelDcacheWritebackInvalidateAll` por quadro, em vez de 88 chamadas por linha.

## D-019 · Crash ao fechar o Midnight Club e popup piscando (M1)

Log de 21/12/2026, com o modo 3:

- **GTA VCS:** 3 buffers que se alternam. Popup estável.
- **Midnight Club:** buffer único em 0x04000000, com troca de buffer quase nunca chamada. O jogo escreve na tela depois do vblank e apaga parte do popup, que pisca.
- **Crash:** a sessão do Midnight Club termina com um popup enfileirado e sem a linha de estatística. Ou seja, o jogo foi fechado com o popup na tela, e o plugin continuou desenhando enquanto o sistema encerrava o vídeo. No GTA, o último popup já tinha terminado antes de fechar.
- **Custo:** cerca de 2 ms por quadro.

Mudanças:

- Hook de `sceKernelExitGame` (LoadExecForUser 0x05572A5F): liga `g_stopping`, espera até 100 ms a thread de vblank sair do framebuffer e só então segue com o fechamento. As duas threads do plugin terminam.
- Endereços de framebuffer aceitos: VRAM ou RAM de usuário (a partir de 0x08800000). A RAM do kernel não é mais aceita.
- Reparo no meio do quadro: depois do vblank, a thread confere a cada 1 ms os pixels de controle. Se o jogo apagou o popup e o GE parou, redesenha. O log mostra quantos reparos houve.
- `nt_pixel.c` compilado com `-O2` no PSP, para reduzir o custo da mistura.
- Limite conhecido: se o jogo for fechado sem chamar `sceKernelExitGame` (encerramento forçado pelo sistema), o hook não pega. Se o crash voltar, o próximo passo é detectar o encerramento por evento de sistema.

## D-020 · Modo 4: desenhar no fim do quadro do GE (M1)

Log de 21/12/2026 com o modo 3 no Midnight Club: o fechamento com popup na tela não travou mais (D-019). O popup ainda piscava, com 12 a 81 reparos por popup e desenho de 1,5 a 2 ms em média. O jogo usa um buffer único (0x04000000) e quase não chama a troca de buffer. Desenhar no vblank e reparar depois sempre perde alguns quadros.

O modo 4 (agora o inicial) intercepta `sceGeDrawSync` e `sceGeListSync` do jogo (`sceGe_user`, módulo `sceGE_Manager`). Quando o jogo espera o GE e o GE está parado, o quadro está completo:

- se o buffer de desenho do GE (comandos 0x9C, 0x9D e 0xD2, lidos com `sceGeGetCmd`) é um dos buffers que o jogo já mandou para a tela, o popup vai nele antes de ele ser mostrado (troca de buffer, como no GTA VCS);
- senão, o popup vai no buffer em tela (buffer único, como no Midnight Club, que provavelmente desenha fora da tela e copia).

A proteção contra misturar duas vezes no mesmo buffer (pixels de controle, D-019) continua valendo. O desenho roda na thread do jogo; o custo por quadro continua o mesmo, mas sem reparos. Se o modo 4 funcionar nos dois jogos, ele vira o único modo, e a otimização do custo vem depois.

## D-021 · Modo 4 sem desenho e modo automático (M1)

Log de 21/12/2026 com o modo 4:

- **Midnight Club:** o hook de fim do GE disparou de 91 a 443 vezes por popup, todas pelo caminho do buffer em tela, mas nenhum quadro foi desenhado. Causa: o hook roda dentro da chamada do jogo, com o registrador k1 de usuário. Com isso, `sceDisplayGetFrameBuf` recusou os ponteiros da pilha do kernel e o desenho nunca começou. Correção: `pspSdkSetK1(0)` durante o desenho, restaurado depois, como o ARK-4 faz nos hooks dele.
- **GTA VCS:** 0 disparos (`0/0`). O jogo não espera o GE por `sceGeDrawSync` nem por `sceGeListSync` com espera. Para ele, o modo 3 (vblank) já era estável.

Novo modo inicial, **5 (auto)**: a thread de vblank conta as trocas de buffer a cada 500 ms. Com 5 ou mais, o jogo troca de buffer a cada quadro e o desenho é no vblank (GTA VCS). Com menos, é buffer único e o desenho é no fim do GE (Midnight Club). O título do popup mostra "Modo 5v" ou "Modo 5g", e o log registra qual caminho foi usado.

## D-022 · Modo HUD, com a técnica do PSP-HUD (M1)

O usuário usa o PSP-HUD (https://github.com/ErikPshat/PSP-HUD, commit 0f1396e), que desenha no Midnight Club sem piscar. Em `hud/main.c:1140-1180`, quando não há troca de buffer, a thread dele:

1. espera o início do vblank;
2. desenha no buffer em tela;
3. dorme quase o quadro inteiro (`vblank - 3 × tempo de desenho`, entre 10% e 90% do quadro);
4. desenha de novo.

A segunda passada repõe o que o jogo apagou durante o quadro. O HUD dele é texto opaco, então desenhar duas vezes não muda nada. O popup é translúcido, e uma segunda mistura no mesmo pixel deixaria o fundo mais escuro.

Por isso o NTrophy usa uma mistura idempotente (`nt_canvas_blend_marked` em `core/`). Cada pixel escrito guarda um resumo de 16 bits num buffer de marcas (9,8 KB). Na passada seguinte, um pixel que ainda tem o valor escrito é pulado, e só o que o jogo redesenhou é misturado de novo. A animação usa o mesmo instante nas duas passadas do quadro, para as marcas continuarem válidas.

No modo automático (5), jogos com troca de buffer usam o vblank (GTA VCS) e jogos de buffer único usam o modo HUD (Midnight Club). O modo HUD também pode ser escolhido sozinho (6). O código é próprio; do PSP-HUD vem só a ideia do tempo das passadas, sem cópia de código.

## D-023 · Popup com aspecto de glitch no modo HUD (M1)

Log de 21/12/2026: o popup aparece sempre nos dois jogos, mas tem falhas de quadro.

- Cada passada do modo HUD redesenha de 3.000 a 4.800 pixels (de 11.264), ou seja, o jogo apaga de 25% a 40% do popup entre as passadas.
- Cada passada leva de 3,4 a 4,5 ms, com máximo de 7 ms. O feixe de varredura percorre uma linha a cada cerca de 61 µs; o popup tem 44 linhas e começa na linha 10. Desenhando a 80 µs ou mais por linha, o feixe alcança o desenho e mostra linhas sem o popup, o que dá o aspecto de glitch.
- A mistura idempotente não tinha o caminho rápido de 8888 (formato dos dois jogos). Agora tem, com o mesmo arredondamento (teste em `tests/test_pixel.c`).
- O log passa a registrar a linha de varredura no início e no fim da primeira passada. Se o fim continuar depois da linha 54 (o fim do popup), o desenho por CPU não alcança o feixe, e o próximo passo é desenhar pelo GE.
- O PSP-HUD não rouba o hook: ele procura na tabela de syscalls o endereço original (`hud/apihook.c:143-200`), que o NTrophy já trocou no `module_start`. Sem achar, ele usa o próprio desenho por thread, no canto dele da tela.

## D-024 · Desenho pelo GE (modo 7, usado pelo auto em buffer único) (M1)

Log de 21/12/2026 do modo HUD: cerca de 80% estável. Cada passada pela CPU leva de 2,3 a 3 ms; no pior caso o desenho termina na linha 90 a 98, depois do fim do popup (linha 54), e o feixe mostra linhas sem popup. São 2 passadas por quadro, cerca de 30% da CPU enquanto o popup aparece. O critério do M1 (menos de 1 ms) não é alcançável pela CPU.

O modo GPU envia ao GE uma lista própria, logo depois de o jogo esperar o GE (`sceGeDrawSync`/`sceGeListSync`) e com o GE parado:

- Sprite 2D texturizado com a imagem do popup (256 × 64, 8888, sem swizzle), cor do vértice com a opacidade e mistura `FIX(1) + (1 − alfa da fonte)`, que é a mistura pré-multiplicada.
- A lista define o buffer de destino como o buffer em tela (`sceDisplayGetFrameBuf`), na VRAM. Buffer fora da VRAM não é desenhado pelo GE.
- `PspGeListArgs.context` aponta para um `PspGeContext` do plugin: o driver salva o estado do GE no início da lista e restaura no fim, e o jogo não vê nenhuma mudança (comportamento conferido no PPSSPP, `GPU/GPUCommon.cpp:652, 1014, 1461`).
- Profundidade, stencil, neblina, luz, recorte e teste de alfa desligados. O alfa/stencil do jogo é preservado (`MASK_ALPHA = 0xFF`).
- Para não misturar duas vezes no mesmo quadro, a lista só é enviada de novo se a anterior terminou e se o jogo apagou os pixels de controle (até 16 pixels opacos e claros do popup, lidos pelo espelho sem cache). Na animação de entrada e saída, sempre envia.

No modo automático: troca de buffer → vblank pela CPU (GTA VCS); buffer único com 10 ou mais esperas pelo GE em 500 ms → GPU (Midnight Club); senão → HUD pela CPU.

## D-025 · Midnight Club trava com o desenho pelo GE (M1)

No primeiro teste do modo GPU (D-024), o Midnight Club travou e o PSP reiniciou. Ainda não há log que mostre em que passo.

Mudanças, para achar a causa sem travar o uso normal:

- O modo automático voltou a usar o modo HUD em jogos de buffer único (D-022). O desenho pelo GE só roda no modo 7, escolhido à mão com L + R + cima.
- O plugin registra callbacks vazios com `sceGeSetCallback` e usa esse cbid na lista, em vez de -1. No PPSSPP o -1 vale "sem callback", mas no hardware isso não foi confirmado.
- Antes do primeiro envio da sessão, a thread do plugin grava "ge: vou enviar a primeira lista"; depois, "aceita" ou "recusada" e "terminou". Se travar, a última linha do log diz o passo: no envio, na execução da lista ou depois dela.

## D-026 · Travamento no envio da lista ao GE (M1)

Log de 21/12/2026, versão de D-025: duas sessões travaram logo depois de "ge: vou enviar a primeira lista", no modo 7. O modo 6 (HUD) funcionou nas duas. Como o GE executa a lista em microssegundos, o log não separa "travou no envio" de "travou ao executar a lista".

Mudanças:

- O envio sai da chamada `sceGeDrawSync`/`sceGeListSync` do jogo e passa para a thread de vblank do plugin. Depois de cada vblank, a cada 1 ms, se o GE está parado, a thread tenta enviar.
- Teste em passos, com uma linha no log antes de cada um: passo 1, lista vazia (só FINISH e END) com contexto e callback; passo 2, a lista do desenho. Se travar no passo 1, a causa é o envio (contexto, callback ou parâmetros de `sceGeListEnQueue`); se travar no passo 2, é o conteúdo da lista.

## D-027 · Fechamento do M1 com o desenho pela CPU (M1)

Log de 21/12/2026 (D-026): o PSP trava já no passo 1, ao enviar uma lista vazia ao GE. O problema é o envio em si (memória da lista, do contexto ou do callback, ou parâmetros de `sceGeListEnQueue`), não o conteúdo do desenho. Cada tentativa desliga o PSP e arrisca o Memory Stick. Decidido com o usuário: fechar o M1 com o desenho pela CPU e voltar ao GE depois, num homebrew de teste isolado, sem jogo.

O plugin fica só com o modo automático:

- **Troca de buffer** (5 ou mais trocas em 500 ms, como o GTA VCS): desenho no início do vblank no buffer em tela, com pixels de controle e reparo com o GE parado. Estável no teste.
- **Buffer único** (como o Midnight Club): duas passadas por quadro, no estilo do PSP-HUD, com a mistura idempotente. Pisca levemente, sem atrapalhar a leitura.

Saíram: os modos 1, 2, 4, 6 e 7, a troca de modo com L + R + cima, os hooks de `sceGeDrawSync`/`sceGeListSync` do jogo e o desenho pelo GE (`plugin/ge_draw.c`). O PRX voltou a 38 KB.

Critérios do M1:

| Critério | Resultado |
| --- | --- |
| Design aprovado | Sim (D-011, sem a marca NT) |
| Popup em 3 jogos sem falhas visuais | 2 jogos testados (GTA VCS estável; Midnight Club com piscada leve). Falta um terceiro. |
| Desenho em menos de 1 ms | Não: 2,3 a 2,7 ms em média pela CPU. Fica como limitação até o desenho pelo GE. |

## D-028 · Formatos e incorporação do M2

Detalhes em `docs/FORMATOS.md`.

- **Journal com versão por entrada:** cada entrada tem marcador, versão, tipo, tamanho e CRC. Assim uma entrada truncada perde só ela, e versões futuras podem acrescentar tipos sem quebrar leitores antigos.
- **Flags do cabeçalho do TROPHY.BIN:** a especificação põe o CRC só no corpo. O teste de bit trocado mostrou que as flags do cabeçalho passavam sem detecção. Na versão 1 elas são reservadas e precisam ser 0.
- **Recuperação:** BIN, depois TMP, depois BAK mais journal.old, depois só journal.old. O TMP entra porque uma queda entre "BIN → BAK" e "TMP → BIN" deixa o TMP como versão mais nova e já validada.
- **Popups de teste:** o plugin pode gravar entradas com game_id 0, que a incorporação ignora. Serve para testar a gravação no hardware sem sujar o save data.
- **Fuzzing:** `test_fuzz` roda 20.000 mutações no ctest, com ASan e UBSan. Os alvos do libFuzzer (`tests/fuzz/`) rodam 60 s cada no CI, porque o ambiente local não tem o runtime do libFuzzer.
- O RTC e o tempo monotônico no plugin, e a gravação do save data com `sceUtilitySavedata`, ficam para o M3 e o M4.

## D-029 · rcheevos dentro do plugin de kernel (M3)

- Entram só os arquivos do `rc_runtime` (13 de `src/rcheevos/`, mais `src/rhash/md5.c` e `src/rc_util.c`), com `RC_NO_THREADS` e `NDEBUG`. Fora: `rc_client`, rede e hash de discos. O PRX foi de 38 KB para 124 KB, dentro do limite de 150 KB.
- O plugin não tem libc de usuário. Funções de string e `snprintf` vêm do SysclibForKernel. `malloc`, `calloc`, `realloc` e `free` vêm de um heap de kernel do plugin (`plugin/rc_alloc.c`): 256 KB na PSP-1000 e 512 KB nos outros. `fmod` vem de `core/port/rc_psp_port.c`. As macros de ctype da newlib são trocadas por versões ASCII num header incluído à força em cada arquivo do rcheevos (`core/port/rc_psp_port.h`). As duas trocas são testadas no host contra a libc (`tests/test_port.c`).
- **Heap menor quando falta memória (22/12/2026):** no PSP-3000, o heap de 512 KB não foi criado na partição do kernel durante o jogo e o plugin ficou dormente. Agora cada partição é tentada com 512 KB, 256 KB e 128 KB (o pico medido é de 70 KB). A escolha da partição está em D-037.
- O link do plugin usa `--start-group`, porque o rcheevos depende do pspkernel e do libgcc (ponto flutuante em software para `double`).
- No host, o rcheevos fica fora do UBSan: `condset.c:236` usa `&((T*)0)->campo`, que o clang acusa. O ASan continua ligado.
- O motor portável (`core/src/nt_ach.c`) recebe a leitura de memória e o aviso de desbloqueio por callbacks. O mesmo código roda no PSP e no simulador de host (`tests/test_ach_sim.c`), com RAM falsa e o rcheevos de verdade.

## D-030 · Detecção no PSP (M3)

- **Jogo:** `sctrlGetInitPARAM("DISC_ID")` do ARK (o mesmo que o ARK usa em `core/systemctrl/src/gameinfo.c:54`), com `disc0:/UMD_DATA.BIN` como alternativa. O serial é procurado no `index.dat`. Sem entrada, sem `.set` ou sem conquista ativa, o plugin fica dormente e não grava nada.
- **Hash do RA:** no M3 a associação é manual, pelo serial. O hash (MD5 de `PARAM.SFO` e `EBOOT.BIN`) fica para o M4, no gerenciador.
- **Memória:** endereço do RA + 0x08000000, lido direto em modo kernel, com limite de 32 MB na PSP-1000 e 64 MB nos outros. O plugin nunca escreve na RAM do jogo.
- **Avaliação:** uma vez por quadro, na thread principal, logo depois do vblank. Como a thread tem prioridade baixa (0x60), ela roda quando o jogo já terminou o quadro. O log grava a cada 60 s o custo médio e o máximo.
- **Já conquistadas:** o plugin lê o `TROPHY.BIN` (só registros com CRC válido) e o `journal.bin` e não ativa o que já foi obtido. Isso evita popups repetidos.
- **Platina:** quando todas as conquistas avaliáveis do conjunto estão obtidas, o plugin grava `ach_id 0` e mostra o popup de platina. Conquistas com MemAddr recusado pelo rcheevos não entram na conta.
- **Journal:** a sessão é gravada só antes do primeiro troféu. Cada troféu é um `open`/`append`/`close`. O RTC vem de `sceRtcGetCurrentClockLocalTime` + `sceRtcGetTime_t` (hora local), e o tempo monotônico, de `sceKernelGetSystemTimeWide`.
- **Cheats:** o plugin procura por nome alguns módulos conhecidos (CWCheat, TempAR, nitePR e outros). Os nomes reais precisam ser confirmados no hardware: o log diz qual foi achado.
- **Popup de teste:** L + R + baixo também grava uma entrada com game_id 0 no journal, que a incorporação ignora. Serve para o teste de reset forçado do M2.
- **Conjuntos:** `tools/conversor.html` (no navegador) e `tools/ra_json_to_set.py` convertem a resposta de `API_GetGameExtended` do RA em `.set` e `index.dat`. Os dois dão o mesmo resultado, conferido contra o leitor em C. A chave da API fica só com o usuário, e os conjuntos não entram no repositório (seção 12).

## D-031 · Gerenciador do M4

Pedido em 21/12/2026: o gerenciador deve achar os jogos pelos saves, sem abrir um por um; ter uma interface para gerenciar os troféus; sincronizar com o RA (só enviar troféus); e comparar com amigos, com a Web API Key digitada no próprio homebrew.

- **Jogos pelos saves:** o gerenciador varre `PSP/SAVEDATA`. O nome de cada pasta começa com o serial do jogo (4 letras + 5 dígitos), e o `PARAM.SFO` dela traz o título (`core/src/nt_sfo.c`). A pasta do próprio NTrophy é ignorada. O serial ainda precisa ser ligado ao ID do RA: no M4 isso vem do `index.dat`; no M5/M6, do RA, pelo hash do jogo.
- **Interface portável:** as telas ficam em `core/src/nt_ui.c` e desenham num canvas, como o popup. O mesmo código gera as prévias no PC (`docs/gerenciador/*.png`) e roda no EBOOT, que só lê os controles e copia o canvas para a VRAM com `sceGuCopyImage`. A biblioteca `nt_ui` (com as fontes de 10 e 16 px, `core/src/nt_font_ui.c`) não entra no plugin.
- **Ao abrir:** incorpora o `journal.bin` ao `TROPHY.BIN` (`nt_store_incorporate`, do M2), depois varre os saves e lê `index.dat` e os `.set`.
- **Botões:** confirmar segue `PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP` (○ no Japão, ✕ no resto). Os símbolos da legenda são desenhados por código.
- **Configuração:** `config.ini` (posição e idioma, lido pelo plugin) e `PROFILE.BIN` no save data do NTrophy (usuário, token e Web API Key, com CRC). Os segredos nunca vão para o `config.ini` nem para o log. O envio ao RA começa desligado.
- **Plugin:** "Instalar" acrescenta `game, <dev>/SEPLUGINS/ntrophy.prx, on` ao `PLUGINS.TXT`, com cópia em `PLUGINS.BAK`.
- **Dispositivo:** `ms0:` se tiver a pasta `PSP`, senão `ef0:`. Em modo usuário, `sceKernelGetModel` não existe.
- **Ainda não feito:** login com senha, envio, download de conjuntos e ícones e a lista de amigos dependem de HTTPS (M5 pelo PC, M6 no PSP). As telas de sincronização e amigos já existem e guardam usuário e chave.
- **Plugin:** ainda não lê o `config.ini` (posição e idioma do popup). Isso entra junto com o teste do M3.

## D-032 · Nomes dos jogos e velocidade do gerenciador (M4)

Teste de 22/12/2026: os jogos apareceram só com o serial e a interface ficou lenta mesmo a 333 MHz. O usuário quer que fique rápida a 222 MHz.

- **Nomes:** o gerenciador só lia `PARAM.SFO` de até 4 KB, mas o de um save tem cerca de 4,8 KB, porque `SAVEDATA_FILE_LIST` reserva 99 entradas de 32 bytes (PPSSPP `Core/Dialog/SavedataParam.cpp:52-53`). O limite passou para 16 KB (`NT_SFO_MAX_SIZE`).
- **Velocidade:** o EBOOT redesenhava a tela inteira a cada vblank, pixel a pixel pelo caminho genérico. Mudanças:
  - redesenha só quando uma tecla ou ação muda algo; parado, só espera o vblank;
  - fundo desenhado uma vez e copiado;
  - mistura em 8888 direto no framebuffer, dois canais por multiplicação;
  - troféus vetoriais calculados uma vez por tamanho e guardados como máscara;
  - `nt_ui` compilada com `-O2` no PSP.
- **Medida no host** (`tests/ui/ui_bench.c`): de 1.192 µs para 108 µs por tela em média, ou seja, cerca de 11 vezes mais rápido. A conta para o PSP é uma estimativa; o tempo real precisa ser confirmado no hardware.

## D-033 · Segundo teste do M4: nomes ainda faltando (M4)

Print do usuário (tirado do repositório e do histórico porque mostrava o usuário do RA): todos os jogos com o serial no lugar do nome, e a interface ainda um pouco lenta.

- O leitor de `PARAM.SFO` segue o mesmo layout do PPSSPP (`Core/ELF/ParamSFO.cpp:31-46`) e passa nos testes. A causa no hardware ainda não é conhecida. O gerenciador agora grava `PSP/COMMON/NTROPHY/manager.log`, com cada pasta lida, o tamanho do `PARAM.SFO`, o TITLE encontrado ou os 4 primeiros bytes do arquivo.
- A barra de botões mostra versão, commit, clock da CPU e o tempo do último desenho. Isso confirma qual EBOOT está no PSP e mede a lentidão de verdade.
- Mais velocidade: retângulos com cor fixa calculam a parte da fonte uma vez; as barras de título e de botões entram no fundo pré-desenhado, copiado com `memcpy`. No host, 77 µs por tela em média (antes 108). A repetição do direcional ficou em 300 ms + 60 ms.

## D-034 · Sincronização pelo PC (M5)

`tools/pc_sync/` faz login, identificação dos jogos, download de conjuntos e ícones e envio dos pendentes, sobre o Memory Stick montado no PC.

- **Só stdlib** (urllib, zlib, hashlib), em vez do `requests` citado na seção 11, para o usuário não precisar instalar nada. Os PNG dos badges são lidos e reduzidos a 36×36 por código próprio (`pngsmall.py`).
- **Pedidos iguais aos do rcheevos:** `login2`, `gameid`, `patch`, `unlocks` e `awardachievement` em `dorequest.php`, com os mesmos parâmetros e a mesma assinatura `v` (MD5 de `<a><u><h>` e, com `o`, `<a><o>`), conferidos em `third_party/rcheevos/src/rapi/`. User-Agent `NTrophy/0.0.1 (PSP; pc_sync; rcheevos/12.5.0)`. Sempre softcore (`h=0`).
- **Hash do RA:** `pspgame.py` reimplementa `rc_hash_psp` (MD5 de `PSP_GAME/PARAM.SFO` + `PSP_GAME/SYSDIR/EBOOT.BIN` no disco; arquivo inteiro no PBP) e lê ISO e CSO. O teste compara com o próprio rhash do rcheevos compilado no host (`tests/pc/rc_hash_cli.c`), inclusive com diretório raiz de dois setores. ZSO e DAX não são lidos.
- **Associação:** o jogo identificado entra no `index.dat` pelo serial do `PARAM.SFO`, e o `.set` leva o hash na linha G. Isso substitui o conversor manual do M3.
- **Incorporação em Python:** mesmas regras do `nt_merge_journal`. O teste roda o C (`tests/pc/nt_merge_cli.c`) e o Python sobre o mesmo journal, com 150 mutações aleatórias, e exige o mesmo TROPHY.BIN byte a byte.
- **Envio** (seção 9): só com `--enviar`. Do mais antigo ao mais novo; antes, `unlocks` marca como sincronizado o que já está no site. Sucesso e "User already has" marcam sincronizado; `not_found` marca recusado; token inválido ou expirado para tudo e mantém pendente; falha de rede tenta 3 vezes com espera de 1, 2 e 4 s e para depois de 3 troféus seguidos sem conexão. Cheats, Platina (`ach_id 0`) e recusados nunca são enviados.
- **Segundos desde o desbloqueio:** o RTC do PSP guarda a hora local como se fosse UTC, então o PC usa a hora local no mesmo formato. Relógio suspeito, valor negativo ou acima de 10 anos mandam 0. Se o fuso do PC e o do PSP forem diferentes, o horário no site fica deslocado pela diferença; o troféu vale do mesmo jeito.
- **Token:** gravado no `PROFILE.BIN` do save (mesmo layout do gerenciador, `manager/mgr_config.c`), nunca a senha.
- **Gerenciador:** a Platina deixou de contar como pendente.

## D-035 · Revisão de segurança (M5)

Pedido em 22/12/2026: o processo mais seguro possível, sem dados vulneráveis.

**O que precisa de proteção:** a senha do RA (dá controle total da conta), o token de conexão (permite enviar desbloqueios e ler o progresso em nome do usuário; é invalidado ao trocar a senha), a Web API Key (só leitura de dados públicos e do perfil) e a integridade do PSP (o plugin roda em modo kernel).

**Já estava certo:** senha pedida só no login, nunca gravada nem logada; envio desligado por padrão; plugin só lê a RAM do jogo; parsers com CRC, limites e fuzzing; `index.dat` não aceita caminho para fora de `sets/`.

**Corrigido agora:**

- **Caminho pelo nome do badge:** o `BadgeName` que vem do servidor virava `icons/<badge>.raw` sem filtro, no `pc_sync`, no plugin (modo kernel) e no gerenciador. Um valor como `../../SEPLUGINS/x` gravaria ou leria fora da pasta. Agora o badge precisa ser `[A-Za-z0-9_-]{1,15}`, nos três lugares (`core/src/nt_set.c`, `tools/ra_json_to_set.py`, `tools/conversor.html`); senão vira o ícone padrão. Teste em `test_set` e `test_tools`.
- **Token fora do Memory Stick:** o `pc_sync` guardava o token no `PROFILE.BIN` do cartão, em texto. Quem copiasse o cartão (ou um backup do save) levava o token. Agora ele fica no PC, em `~/.ntrophy/credenciais.json` com permissão 0600; o cartão guarda só o nome do usuário. Um token antigo no cartão é apagado na primeira execução. Novo comando `sair`. O teste confere que nenhum arquivo do cartão contém o token.
- **Rede:** só HTTPS (HTTP só para 127.0.0.1, nos testes); TLS 1.2 ou mais novo com verificação de certificado e nome; nenhum redirecionamento é seguido, para a senha e o token não irem para outro host; respostas limitadas a 8 MB (JSON) e 1 MB (imagem).
- **Descompressão limitada:** PNG até 512×512, com zlib limitado ao tamanho da imagem; blocos de CSO limitados a um bloco. Arquivos montados para "explodir" na descompressão não esgotam a memória.
- **CI:** `actions/checkout` e `actions/upload-artifact` fixados por commit, não por tag.

**Fica para o M6, no PSP:** o gerenciador vai precisar de um token próprio para sincronizar pelo Wi-Fi. A proposta é cifrá-lo (AES-GCM do mbedTLS) com uma chave derivada do OpenPSID do console (`sceOpenPSIDGetOpenPSID`, pspsdk `src/openpsid/pspopenpsid.h:24`), para que o arquivo copiado para outro PSP ou PC não sirva. A Web API Key, hoje em texto no `PROFILE.BIN`, entra na mesma cifra. Cada aparelho (PC e PSP) faz o próprio login.

**Limites que não dá para eliminar:** um PSP com CFW não tem área protegida: quem tiver o console desbloqueado nas mãos consegue extrair o que estiver nele. A defesa real para isso é trocar a senha do RA, que invalida o token.

## D-036 · Catálogo de conjuntos só com texto (M5)

Pedido em 22/12/2026: baixar o texto de todos os conjuntos de PSP de uma vez e deixar os ícones para a sincronização.

- Os dados continuam **fora do pacote**: `pc_sync catalogo` baixa no cartão do próprio usuário (seção 12). O pacote do plugin não muda de tamanho.
- O comando baixa o `hashlibrary` (hash → jogo, gravado em `hashes.dat`) e a lista `systemgames`, e depois o `patch` de cada jogo com conquistas, **uma requisição por segundo**, para não sobrecarregar o RA. Pode ser interrompido e retomado; `--atualizar` baixa de novo.
- Para o catálogo servir sem rodar `jogos`, o plugin agora identifica o jogo sozinho quando o serial não está no `index.dat`: calcula o hash do RA lendo `disc0:/PSP_GAME/PARAM.SFO` e `SYSDIR/EBOOT.BIN` (até 64 MB, em blocos de 64 KB com pausa de 1 ms, como na seção 6 da especificação) e procura no `hashes.dat`. O log mostra o tempo do cálculo. Achando, grava uma entrada "jogo" no journal, e o gerenciador ou o `pc_sync` põem o serial no `index.dat`, para não calcular de novo.
- Jogos PSN (EBOOT.PBP) não montam `disc0:`; para eles continua valendo o `pc_sync jogos`.

## D-037 · Heap do plugin na partição 9 (M3)

- **Problema:** no PSP-3000 com ARK, a partição do kernel (1) não teve 512 KB livres durante o jogo, e o rcheevos ficou sem heap.
- **Opções:** (A) partição 9, a memória extra dos modelos 2000 em diante, onde o ARK põe o cache de ISO de 8 MB (ARK-4 `core/compat/psp/syspatch.c:237`); (B) partição 2, a memória de usuário, pelo topo, como o ARK faz em alocações pequenas (`core/systemctrl/src/oe_malloc.c:50`).
- **Escolha:** A, escolhida pelo usuário. A partição 9 não tira memória do jogo. A B foi descartada porque pode quebrar jogos que usam quase toda a memória de usuário.
- **Ordem:** fora da PSP-1000, partição 9 e depois a do kernel; na PSP-1000, só a do kernel. A do kernel continua como alternativa porque a partição 9 fica vazia quando o jogo usa memória alta (`core/compat/psp/high_mem.c`, `patch_partitions`) e porque o cache de ISO pode ocupá-la.
- **Log:** a linha `rc: heap ...` diz o tamanho, a partição usada, o erro da partição 9 se ela recusou, e a memória livre das partições 9 e 1. Funções: `sceKernelPartitionMaxFreeMemSize` e `sceKernelPartitionTotalFreeMemSize` (pspsdk `src/kernel/pspsysmem_kernel.h:144,135`).
- **A validar no hardware:** criação do heap na partição 9 com o cache de ISO ligado e desligado, e em um jogo com memória alta.

## D-038 · Primeiro desbloqueio no PSP: aviso do RA e medição do custo (M3)

- **Relato (22/12/2026, PSP-3000, Midnight Club L.A. Remix, ULUS10383):** conjunto 14204 carregado com heap de 512 KB na partição 9 (pico 127 KB). O único desbloqueio foi `101000001 (0 pts): Warning: Unknown Emulator`, e a média por quadro saiu 10 577 us, com máximo de 5 s.
- **Aviso do RA:** o servidor do RA acrescenta ao conjunto a conquista 101000001 quando não reconhece o cliente (rcheevos `src/rc_client.c:25`, `RC_CLIENT_ACHIEVEMENT_WARNING_ID`). Ela dispara no primeiro quadro. Agora é descartada no conversor (Python e HTML), no carregamento do `.set` no plugin (`core/src/nt_ach.c`), na incorporação em C e em Python, e nunca fica pendente de envio. Os `.set` já no cartão não precisam ser baixados de novo. O identificador certo para o NTrophy (User-Agent reconhecido) depende da aprovação do RA (seção 15).
- **Custo:** a média antiga era tempo de relógio. Como a thread do plugin tem prioridade baixa, o jogo a interrompe no meio da avaliação, e esse tempo entrava na conta. O desbloqueio também grava no Memory Stick dentro do quadro. Agora o log separa: todos os quadros (relógio), os quadros sem preempção (custo real, pelos contadores de `sceKernelReferThreadRunStatus`) e os quadros com desbloqueio. O critério de 160 us vale para os quadros sem preempção.
- **A observar:** 2211 quadros avaliados em 60 s (cerca de 37 por segundo). A thread perde vblanks quando o jogo ocupa a CPU. Conquistas com contagem de quadros (hits) podem demorar mais que no emulador. Decidir depois do próximo relato.
- **Hash do disco:** o UCJS10041 não teve o hash calculado. O log agora diz qual arquivo de `disc0:` falhou e o código do erro.

## D-039 · .set lido em fluxo e heap de 1 MB (plugin)

- **Problema:** o plugin lia o `.set` inteiro na memória, com limite de 128 KB. Cerca de 40 dos 372 conjuntos de PSP do catálogo passam disso (o maior tem 761 KB) e ficariam dormentes.
- **Opções avaliadas:** (A) ler em fluxo, uma linha por vez, sem mudar o formato; (B) `.set` compactado (deflate). A compactação reduz o espaço no cartão (os 372 conjuntos ocupam 21 MB), mas o plugin teria de descompactar do mesmo jeito antes de passar ao rcheevos, e o descompactador ocuparia de 10 a 20 KB do PRX, que já está em 127 de 150 KB. O que limita é a memória do rcheevos depois da leitura, que a compactação não muda.
- **Escolha:** A. `nt_set_parse_stream` (core) lê em blocos com um buffer de linha de 64 KB (32 KB na PSP-1000). Linha maior é descartada e contada em `longas demais` no log. São duas passadas: a primeira conta as conquistas para dimensionar a tabela.
- **Heap:** 1 MB fora da PSP-1000 (o máximo da seção 2), na partição 9, que tinha 24 MB livres (D-037). Continua caindo pela metade se não couber. Na PSP-1000, 256 KB: conjuntos grandes podem não caber, e o log mostra `sem memoria para o conjunto`.
- **A validar no hardware:** um conjunto grande do catálogo (o log mostra o pico do heap).

## D-040 · config.ini no plugin e início da avaliação (RF-10)

- O plugin agora lê o `config.ini`: posição, idioma, duração do popup, jogos desligados (`off=`) e conquistas desligadas (`ach_off=`). Formato em `docs/FORMATOS.md`.
- **Conquista desligada:** não é ativada e não conta para a Platina, como as que o rcheevos recusa. Serve para o falso positivo da seção 15, sem esperar nova versão do conjunto.
- **Jogo desligado:** o plugin fica dormente, sem custo, como num jogo sem conjunto.
- **Início:** a avaliação começa 5 s depois de o conjunto carregar (mitigação de falso positivo da seção 15). O log marca `rc: avaliacao iniciada`.
- O gerenciador ainda não tem telas para duração e desligamentos; ele mantém essas linhas ao salvar. As telas entram com o restante do M4.
- **Fora por ora:** deslocamento de RAM por jogo (plano B da seção 15), só se um jogo real precisar; tratamento de suspensão (`sceKernelRegisterSysEventHandler`). O journal já grava cada troféu com open/append/close, então não há buffer a descarregar. O comportamento do popup ao suspender e retomar entra no roteiro de teste.

## D-041 · Sincronização pelo PC com interface no navegador e executáveis (M5)

- **Motivo:** o PC continua como caminho oficial (RF-08) porque o PSP Street não tem Wi-Fi. O terminal é difícil para a maioria dos usuários.
- **Opções:** (A) página local servida pelo próprio `pc_sync`; (B) HTML puro, com a API de arquivos do Chrome e do Edge. A B só funcionaria se o site do RA aceitasse pedidos vindos de uma página (CORS), o que não deu para confirmar, e exigiria reescrever em JavaScript o hash das ISOs, o journal e o `TROPHY.BIN`. Escolhida a A, pelo usuário.
- **Como funciona:** `tools/pc_sync/web.py` sobe um servidor HTTP em 127.0.0.1, numa porta livre, e abre o navegador. A página (`web.html`) chama os mesmos comandos do terminal (`cli.py`), um por vez, e mostra a saída. Sem argumentos, `pc_sync` abre a página; com argumentos, é o terminal de antes.
- **Segurança:** só loopback; token aleatório por sessão no fragmento da URL (não vai para o servidor nem para o histórico de rede) e exigido no cabeçalho `X-NT-Token` de toda chamada, contra outro site mandar comandos; cabeçalho `Host` conferido, contra DNS rebinding; corpo limitado a 4 KB; CSP sem recursos externos; a senha não vai para o log nem para a linha de comando. Testado em `tests/test_pc_sync.py` (`WebTest`).
- **Executáveis:** PyInstaller 6.11.1 no CI, um arquivo por sistema: Windows, Linux (gerado no Ubuntu 22.04, para rodar em distribuições mais antigas) e macOS Apple Silicon. Macs com Intel usam o Python. Os binários não têm assinatura digital: Windows e macOS mostram um aviso na primeira vez, explicado no `LEIAME.md`. Linux e macOS vão em `.tar.gz` para não perder a permissão de execução.

## D-042 · Ícone do jogo na lista do gerenciador

- O `pc_sync` (`jogos` e `sincronizar`) baixa o ícone do jogo, campo `ImageIcon` do PatchData do RA, e grava `icons/g<game_id>.raw`, 36x36 RGBA como os das conquistas. O caminho só é aceito no formato `/Images/<número>.png`, no mesmo host de imagens do RA.
- O gerenciador mostra esse ícone na lista de jogos. Sem o arquivo, continua o troféu do melhor tier obtido.
- O `catalogo` continua só texto: o ícone chega quando o jogo é achado no cartão.

## D-043 · Conexão segura no PSP (M6.1)

- **Entropia:** opção A do `docs/PLANO_M6.md`. O gerenciador chama `sctrlKernelRand` do ARK (gerador do KIRK, SystemCtrlForUser 0xB364FBB4), 4 bytes por chamada, misturados com o relógio de alta resolução. Se o gerador repetir valores (ARK ausente), o TLS não abre.
- **Certificados:** 9 raízes embutidas (`core/src/nt_ca_data.c`, gerado por `tools/gen_ca.py` a partir do bundle da Mozilla): as autoridades que emitem para a Cloudflare, que serve o retroachievements.org (ISRG X1 e X2, GTS R1 e R4, SSL.com RSA e ECC), e três de reserva (USERTrust RSA e ECC, DigiCert Global G2). Um `PSP/COMMON/NTROPHY/cacert.pem` no cartão substitui as embutidas. O job `ca` do CI conecta no RA de verdade com o mesmo código do PSP e falha se a cadeia mudar para fora dessa lista. Foi trocada a proposta inicial (CI buscando a cadeia na hora do build) porque assim o build não depende da rede e a lista fica revisável.
- **TLS:** mbedTLS 3.6.8 com configuração própria (`core/port/nt_mbedtls_config.h`): só cliente TLS 1.2, ECDHE com ECDSA ou RSA, AES-GCM e ChaCha20-Poly1305, grupos X25519, P-256 e P-384, verificação obrigatória da cadeia e do nome. Sem modo sem verificação. Buffer de entrada de 16 KB e de saída de 4 KB.
- **Relógio:** o certificado só é verificado com a data certa. Se o RTC estiver fora de 2025 a 2099, o gerenciador pergunta a hora a `pool.ntp.org` (SNTP) e usa a diferença só para o TLS; o relógio do PSP não é alterado. `gmtime_r` próprio, sem fuso da newlib.
- **Código:** `core/src/nt_tls.c` (TLS), `core/src/nt_http.c` (POST de formulário, Content-Length e chunked, sem seguir redirecionamento, e SNTP), portáveis e testados no host contra um servidor TLS 1.2 local (`tests/test_tls.py`: certificado certo, nome errado, CA desconhecida, vencido, ainda não válido, relógio implausível, falta de memória) e em `tests/test_net.c`. `manager/mgr_net.c` tem só a parte do PSP: módulos de rede, DNS, sockets, SNTP e a thread do teste.
- **Sem travar:** o teste roda numa thread do gerenciador. Depois de 45 s, ou com X de novo, o laço principal fecha o socket e a thread termina com erro.
- **Memória medida no host:** 31 KB de pico para o handshake com cadeia ECDSA. Com as 9 raízes e uma cadeia RSA, o PSP mostra o número real na tela.
- **A validar no hardware:** tempo do handshake a 333 MHz, memória com a cadeia real, entropia do ARK, diálogo de Wi-Fi e o PSP Street (sem Wi-Fi: mensagem de rede indisponível).

## D-044 · Login e conjuntos pelo Wi-Fi do PSP (M6.2)

- **Login:** usuário e senha pelo teclado do sistema, pedido `r=login2` montado e lido pelo rcheevos (`rc_api_init_login_request`, `rc_api_process_login_server_response`). A senha só existe na memória até o pedido sair e é apagada em seguida; não vai para o log nem para o cartão.
- **Token guardado:** `PROFILE.BIN` versão 2 (`core/src/nt_profile.c`). Token e Web API Key vão cifrados com AES-256-GCM (`core/src/nt_secret.c`), chave SHA-256("NTrophy PROFILE v2" + OpenPSID do console), nonce novo do KIRK a cada gravação, rótulo do campo como dado autenticado. O save copiado para outro PSP não abre (o gerenciador avisa e pede login). Limite: quem tem o próprio console consegue abrir; protege contra cópia do cartão. Sem OpenPSID, o login vale só até fechar o NTrophy. A versão 1 (texto) é lida e regravada como 2. O `pc_sync` lê a versão 2 e preserva os blocos sem abri-los; `sair` e login com outra conta no PC apagam o login do PSP.
- **Sincronizar agora:** (1) `r=hashlibrary` para o `hashes.dat`, com o qual o plugin reconhece sozinho qualquer jogo de PSP do RA; (2) `r=patch` de cada jogo já associado (index.dat ou reconhecido pelo plugin) para `sets/<id>.set`, mantendo o hash da linha G que o `pc_sync` tinha gravado; (3) ícones das conquistas e do jogo de `media.retroachievements.org`. Arquivos gravados em `.tmp` e trocados, nunca pela metade. O envio de troféus continua fora (M6.3, depois da aprovação do RA).
- **Mesmo resultado do PC:** `core/src/nt_ra.c` usa o `rc_api` do rcheevos para ler as respostas e gera `.set`, `hashes.dat` e ícones conferidos byte a byte contra o `pc_sync` (`tests/test_ra.py`: textos com TAB, controle, acentos, escapes `\\u` com pares, filtros de conquista não oficial, sem MemAddr, aviso do RA e badge perigoso). Para bater em todos os casos, o `clean()` do Python passou a tirar só espaços ASCII das pontas (antes tirava também espaços Unicode). O `patch` não traz DisplayOrder: os dois ordenam por ID.
- **Rede:** uma conexão TLS por host, reaproveitada (HTTP keep-alive, `nt_http_complete` sabe onde a resposta termina). Se a conexão reaproveitada cair, reabre uma vez. Sem progresso por 45 s, desiste. X de novo cancela. O CI confere também a cadeia de `media.retroachievements.org`.
- **Ícones no PSP:** PNG pelo stb_image (`manager/stb_png.c`), até 1 MB e 1024x1024, reduzido para 36x36 pelo mesmo algoritmo do `pngsmall.py`.
- **Fora desta etapa:** varrer as ISOs do cartão para calcular o hash no próprio PSP (o `pc_sync` faz). Um jogo novo é reconhecido pelo `hashes.dat` na primeira vez que roda; o conjunto chega na sincronização seguinte.

