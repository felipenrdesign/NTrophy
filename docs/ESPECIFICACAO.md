# Especificação: plugin de troféus para PSP (ARK) com RetroAchievements

20 de dez. de 2026 · @Felipe

## 1. Visão geral

NTrophy (nome provisório) é um sistema de troféus para PSP que reaproveita as conquistas do RetroAchievements (RA), funciona sem internet e sincroniza quando houver Wi-Fi ou um PC por perto.

São três partes:

- **Plugin (PRX de kernel):** roda dentro do jogo no ARK, detecta conquistas lendo a RAM e mostra o popup de troféu.
- **Gerenciador (EBOOT.PBP):** homebrew para listar jogos e troféus, baixar conjuntos de conquistas, configurar e sincronizar.
- **Save data:** guarda os troféus conquistados no formato nativo do PSP, visível no XMB e fácil de copiar para backup.

### Objetivos

- Dar ao PSP um sistema de troféus próprio, com visual sóbrio inspirado em PS3 e PS4.
- Usar o catálogo do RA como fonte das conquistas, sem recriar listas à mão.
- Funcionar 100% offline e sincronizar depois, sem perder nenhum desbloqueio.
- Rodar em todos os modelos de PSP, com ARK-2 e ARK-4.

### Princípios de projeto

1. **Offline primeiro:** nada durante o jogo depende de rede.
2. **Nunca atrapalhar o jogo:** se algo falhar, o plugin se desativa em silêncio em vez de travar o console.
3. **Dados à prova de queda de energia:** cada troféu é gravado com checksum antes de qualquer outra coisa.
4. **Núcleo portável:** a lógica fica em C puro, sem SDK do PSP, e é testada no PC.
5. **Estética sóbria:** sem partículas, flashes ou sons altos; só um popup discreto.
6. **Respeito ao RA:** cliente identificado, sem hardcore, sem enviar desbloqueios assistidos por cheats.

## 2. Escopo e requisitos

A versão 1 entrega detecção, popup, armazenamento offline, gerenciador e sincronização. Som, progresso parcial e extras ficam para a versão 2.

### Requisitos funcionais

| ID | Requisito | Versão |
| --- | --- | --- |
| RF-01 | Detectar desbloqueios do RA lendo a RAM do jogo em tempo real | v1 |
| RF-02 | Mostrar popup sóbrio com ícone, título, pontos e tier | v1 |
| RF-03 | Gravar cada troféu de forma imediata e segura, sem internet | v1 |
| RF-04 | Gerenciador com jogos, conquistas, progresso e troféus recentes | v1 |
| RF-05 | Guardar os troféus no save data do PSP | v1 |
| RF-06 | Baixar e atualizar conjuntos de conquistas e ícones | v1 |
| RF-07 | Sincronizar desbloqueios pendentes com o RA por Wi-Fi | v1 |
| RF-08 | Sincronizar por PC quando não houver Wi-Fi (PSP Street, redes incompatíveis) | v1 |
| RF-09 | Troféu de Platina ao completar 100% do conjunto de um jogo | v1 |
| RF-10 | Configurar posição, duração e ativar ou desativar por jogo | v1 |
| RF-11 | Som opcional ao desbloquear | v2 |
| RF-12 | Barras de progresso parcial nas conquistas | v2 |

### Requisitos não funcionais

- **CPU:** o plugin usa em média menos de 1% do tempo de frame (cerca de 0,16 ms a 60 fps); o desenho do popup leva menos de 1 ms.
- **Memória:** PRX com até 150 KB; heap de até 256 KB na PSP-1000 e até 1 MB nos demais modelos.
- **Início do jogo:** carregar o conjunto de conquistas em thread própria, sem atraso perceptível.
- **Armazenamento:** escrever apenas no Memory Stick, nunca na flash interna.
- **Durabilidade:** nenhum troféu perdido em queda de energia ou reset forçado.
- **Idiomas:** interface em português e inglês.

### Fora do escopo da v1

Modo hardcore, placares (leaderboards), rich presence, jogos de PS1 via POPS e conquistas para homebrew sem conjunto no RA.

## 3. Compatibilidade de hardware e firmware

O alvo de desenvolvimento é a PSP-3000 com ARK-2, mas nenhum recurso pode depender de um modelo específico.

| Modelo | Código | RAM total | Armazenamento | Pontos de atenção |
| --- | --- | --- | --- | --- |
| PSP-1000 | 01g | 32 MB | ms0: | Menos memória; orçamento do plugin mais apertado |
| PSP-2000 | 02g | 64 MB | ms0: | Referência intermediária |
| PSP-3000 | 03g, 04g, 07g, 09g | 64 MB | ms0: | Alvo principal de testes (ARK-2) |
| PSP Go | N1000 (05g) | 64 MB | ef0: interno, ms0: se houver cartão M2 | Caminhos diferentes; sem UMD |
| PSP Street | E1000 (11g) | 64 MB | ms0: | Sem Wi-Fi: sincronização só por PC |

- **Firmware:** 6.60 ou 6.61 com ARK. Testar primeiro ARK-2 no 3000, depois ARK-4; confirmar em cada um qual arquivo lista os plugins e o formato das linhas.
- **Tela:** 480×272 em todos os modelos, mas o formato de pixel do framebuffer varia por jogo (565, 5551, 4444 ou 8888).
- **Armazenamento:** detectar o modelo com `sceKernelGetModel` e usar `ms0:` por padrão e `ef0:` no Go, com opção de sobrescrever em arquivo de configuração.
- **Memória livre para o jogo:** cerca de 24 MB na PSP-1000 e 52 MB nos demais (valores aproximados); o plugin não pode competir com o jogo por RAM.
- **Wi-Fi:** o PSP usa 802.11b em 2,4 GHz. Redes só em 5 GHz e WPA3 não funcionam, e o modo misto WPA/WPA2 pode falhar.

## 4. Arquitetura

O plugin e o gerenciador nunca se falam diretamente: trocam informação apenas por arquivos no Memory Stick. Isso isola o jogo de qualquer falha de rede ou de interface.

```text
            Memory Stick (ms0: / ef0:)
  ┌────────────┐   lê .set e index.dat   ┌──────────────────────────┐
  │  Plugin    │ ◄────────────────────── │  PSP/COMMON/NTROPHY/     │
  │  (jogo)    │ ──── grava journal ───► │  journal, sets, ícones   │
  └────────────┘                         └────────────┬─────────────┘
                                                      │ lê e escreve
  ┌────────────┐ ◄────────────────────────────────────┘
  │ Gerenciador│ ── save data (TROPHY.BIN) ──► PSP/SAVEDATA/NTRO00001DATA/
  │ ou pc_sync │ ── HTTPS ──► RetroAchievements
  └────────────┘
```

O plugin lê o conjunto e o índice e só escreve o journal. O gerenciador faz todo o resto, inclusive o save data e a rede.

### Responsabilidades

| Parte | Faz | Não faz |
| --- | --- | --- |
| Plugin | Hook de vídeo, popup, avaliação das conquistas, journal | Rede, interface, save data |
| Gerenciador | Interface, download de conjuntos e ícones, índice, configuração, save data, sincronização | Rodar durante o jogo |
| pc\_sync | Mesmo trabalho de sincronização, pelo PC | Rodar no PSP |
| core/ | Formatos, regras de tier, fila e renderer do popup, compartilhados por plugin e gerenciador | Depender do SDK do PSP |

### Decisões

- **Comunicação só por arquivos:** simples de testar no PC e sem falhas entre processos.
- **Plugin pequeno:** a parte pesada (JSON, rede, imagens) fica fora do jogo.
- **Uma fonte da verdade:** o save data. O journal é só trânsito.
- **Formatos simples:** texto TSV e binário com CRC, para parsers curtos e fáceis de testar com fuzzing.

## 5. Toolchain e estrutura do repositório

O projeto compila com o pspdev em Docker e mantém a lógica em um núcleo C portável, para que o Claude Opus consiga compilar e testar no PC sem hardware.

- **Toolchain:** pspdev (psp-gcc e psp-cmake), imagem Docker `pspdev/pspdev`, CMake 3.20 ou superior, GitHub Actions para build automático.
- **Dependências fixadas por submódulo:** rcheevos (MIT), mbedTLS (Apache-2.0), stb\_image e stb\_truetype (domínio público) e os headers do SystemCtrl do repositório ARK-4.
- **Dois alvos de build:** `psp` (PRX e EBOOT) e `host` (gcc ou clang no PC, com ASan e UBSan, para os testes).
- **Regra de ouro:** nada em `core/` inclui header do pspsdk. Tempo, arquivos e memória entram por uma struct de callbacks (`nt_platform_t`).
- **Convenções:** C11, sem alocação dinâmica no caminho de cada frame, logs em buffer circular.

```text
ntrophy/
├─ core/          C portável: formatos, journal, fila, popup, lógica de tiers
├─ third_party/   rcheevos, mbedtls, stb (submódulos)
├─ plugin/        PRX de kernel: hooks, thread, I/O do PSP
├─ manager/       EBOOT.PBP: interface, rede, sincronização
├─ tools/         sync de PC (Python), gerador de fonte e ícones
├─ tests/         testes de host (CTest + sanitizers)
├─ assets/        fonte, ícone ICON0, PARAM.SFO, ícones de tier
└─ docs/          decisões, formatos, roteiro de testes
```

```bash
# build para PSP
docker run --rm -v "$PWD":/src -w /src pspdev/pspdev \
  sh -c "psp-cmake -S . -B build-psp && cmake --build build-psp"

# build e testes no PC
cmake -S . -B build-host -DNTROPHY_HOST=ON
cmake --build build-host && ctest --test-dir build-host --output-on-failure
```

Parâmetros do plugin: módulo em modo kernel, firmware 6.61 (`PSP_FW_VERSION=661`), `-Os`, sem exceções e sem libc de usuário.

## 6. Plugin kernel

O plugin só observa: lê a RAM do jogo, avalia as conquistas e desenha o popup. Nunca escreve na memória do jogo.

### Ciclo de vida

1. O ARK carrega o PRX apenas em modo jogo (linha `game` no arquivo de plugins). O `module_start` cria uma thread de baixa prioridade e retorna rápido.
2. A thread espera o ID do jogo ficar disponível, lê `config.ini`, resolve o conjunto de conquistas pelo índice e inicializa o rcheevos.
3. O hook de vídeo marca o fim de cada frame; a thread avalia as conquistas uma vez por frame.
4. Ao desbloquear: grava no journal, enfileira o popup e marca o troféu como exibido.
5. Em suspensão ou desligamento: descarrega os buffers de escrita (`sceKernelRegisterSysEventHandler`).

### Hook de vídeo

- Intercepta `sceDisplaySetFrameBuf` (NID `0x289D82FE`) no módulo `sceDisplay_Service`, usando `sctrlHENFindFunction` e `sctrlHENPatchSyscall` do SystemCtrl. Confirmar nomes e NIDs nos headers do ARK-4.
- O hook recebe endereço, largura do buffer (stride) e formato de pixel, desenha o popup e chama a função original.
- Dentro do hook: sem I/O, sem `malloc`, sem bloqueio. Framebuffer nulo ou formato desconhecido significa não desenhar.
- Plugins de overlay existentes servem de referência para a técnica e para possíveis conflitos de hook.

### Leitura de RAM e rcheevos

- Usar `rc_runtime` do rcheevos. O callback de leitura converte o endereço do RA para o endereço real do PSP e lê direto por ponteiro (modo kernel), com checagem de limites.
- O console PSP tem ID próprio no RA (41, confirmar) e a tabela de regiões está em `consoleinfo.c` do rcheevos. Validar o mapeamento com um jogo de conjunto conhecido antes de seguir.
- Avaliar uma vez por frame; se o custo passar do orçamento, avaliar a cada 2 frames.
- Não carregar placares nem rich presence na v1.

### Identificação do jogo

- O gerenciador gera `index.dat` com ID do jogo, tamanho do EBOOT.BIN, hash do RA e arquivo do conjunto. Assim o plugin não precisa calcular hash a cada início.
- O plugin lê o ID do jogo (por exemplo `sceKernelGetGameInfo`, confirmar) e procura no índice.
- Sem entrada no índice: calcular o hash do RA em thread de fundo (MD5 de `PARAM.SFO` e `EBOOT.BIN` lidos de `disc0:`) e tentar de novo.
- Sem conjunto de conquistas para o jogo: o plugin fica dormente.

### Segurança e integridade

- Se CWCheat ou outro módulo de cheats estiver carregado, marcar os desbloqueios como assistidos e nunca enviá-los ao RA.
- Qualquer erro na inicialização desativa o hook e deixa o jogo seguir normalmente.
- Log opcional em `ntrophy.log`, rotativo e limitado a 64 KB.

### Esqueleto ilustrativo

```c
PSP_MODULE_INFO("NTrophy", PSP_MODULE_KERNEL, 1, 0);
PSP_NO_CREATE_MAIN_THREAD();

static int (*orig_SetFrameBuf)(void *fb, int stride, int fmt, int sync);

static int hook_SetFrameBuf(void *fb, int stride, int fmt, int sync) {
    nt_overlay_draw(fb, stride, fmt);   // core/: C puro, sem SDK
    return orig_SetFrameBuf(fb, stride, fmt, sync);
}

int module_start(SceSize args, void *argp) {
    SceUID th = sceKernelCreateThread("ntrophy", nt_main, 0x30, 0x4000, 0, NULL);
    if (th >= 0) sceKernelStartThread(th, 0, NULL);
    return 0;
}
```

O código acima é só um guia de forma. Nomes e assinaturas devem ser conferidos nos headers antes de compilar.

## 7. Popup de troféu

O popup segue a linguagem do PS3: faixa escura e translúcida que entra pela lateral da tela, ícone à esquerda e duas linhas de texto. Layout revisado em 21/12/2026 (docs/DECISOES.md, D-011).

| Elemento | Especificação |
| --- | --- |
| Tamanho | 256×44 px, cantos retos (tela de 480×272) |
| Posição padrão | Encostado na borda esquerda, a 10 px do topo; entra e sai pela esquerda |
| Posições opcionais | Encostado na borda direita (entra pela direita), superior central, inferior central |
| Fundo | #15171C com 88% de opacidade e contorno de 1 px em branco a 10%, sem contorno no lado encostado na tela |
| Ícone | Badge do RA em 36×36 px, pré-processado pelo gerenciador |
| Ícone padrão | Sem badge: degradê claro (branco para cinza-azulado, como a tela de início do PSP) com o troféu na cor do fundo do popup, igual para todos os tiers |
| Linha 1 | “Troféu Conquistado!” (“Trophy Earned!”), #F2F2F2, 12 px |
| Linha 2 | Troféu do tier (12 px, na cor do tier) seguido do nome da conquista, #D5D8DE, 12 px, com reticências se não couber |
| Fonte | M PLUS 1p (SIL OFL), Bold na linha 1 e Medium na linha 2 |
| Cores do tier | Bronze #B87333, prata #C0C5CE, ouro #D4AF37, platina #8FD3E8 |
| Animação | Entra deslizando da borda com fade em 250 ms, fica 4 s, sai em 300 ms |
| Fila | Até 5 pendentes, com 400 ms entre popups |
| Platina | Mesmo popup, com o nome do jogo na linha 2 e o troféu de platina |

### Tiers

Pontos do RA de 0 a 5 valem bronze, 10 vale prata e 25 ou mais vale ouro. A platina é reservada à maestria: todas as conquistas do conjunto desbloqueadas.

### Renderização

- **Fonte:** atlas antialiased gerado a partir de uma TTF livre (M PLUS 1p) com stb\_truetype, cobrindo Latin-1 para os acentos do português. A altura-x é alinhada ao pixel para o texto ficar nítido na densidade da tela do PSP.
- **Blend:** alpha por pixel nos quatro formatos (565, 5551, 4444, 8888), cada um testado contra imagens de referência.
- **Tempo:** medido com `sceKernelGetSystemTimeLow`, não por contagem de frames, para manter a duração em jogos a 30 fps.
- **Stride:** respeitar `bufferwidth`, que pode ser maior que 480 pixels.
- **Sobriedade:** sem sombras pesadas, brilho ou partículas. O único movimento é o deslize e o fade.
- **Arte original:** nada de ícones, fontes ou marcas da Sony. O troféu do tier é desenhado por código.
- **Som:** opcional e só na v2, para não conflitar com o áudio do jogo.
- **Pré-visualização no PC:** o renderer do popup também gera PNGs nos quatro formatos, para revisar o design sem hardware.

## 8. Formatos de dados e save data

Os troféus ficam em dois lugares: o plugin só acrescenta registros a um journal, e o gerenciador os incorpora ao save data, que é a fonte oficial.

| Local | Arquivo | Quem escreve | Conteúdo |
| --- | --- | --- | --- |
| `PSP/SAVEDATA/NTRO00001DATA/` | `PARAM.SFO`, `ICON0.PNG`, `PIC1.PNG`, `TROPHY.BIN` | Gerenciador | Troféus e perfil; aparece no XMB como “NTrophy” |
| `PSP/COMMON/NTROPHY/` | `journal.bin` | Plugin | Registros novos, somente acrescentados |
| `PSP/COMMON/NTROPHY/` | `config.ini` | Gerenciador | Configurações lidas pelo plugin |
| `PSP/COMMON/NTROPHY/` | `index.dat` | Gerenciador | Mapa: ID do jogo, hash do RA, arquivo do conjunto |
| `PSP/COMMON/NTROPHY/sets/` | `<game_id>.set` | Gerenciador | Conquistas do jogo em texto |
| `PSP/COMMON/NTROPHY/icons/` | `<badge>.raw` | Gerenciador | Ícones 36×36 em RGBA8888, prontos para desenhar |
| `PSP/COMMON/NTROPHY/` | `ntrophy.log` | Plugin | Log rotativo |

Os caminhos partem de `ms0:` (ou `ef0:` no PSP Go). O ID `NTRO00001` é provisório: nove caracteres mais o nome da pasta.

**Por que dois lugares:** gravar com `sceUtilitySavedata` de dentro de um jogo não é seguro, e o save data tem assinatura. Por isso o plugin grava um arquivo simples e o gerenciador faz a incorporação.

### TROPHY.BIN

Little-endian. Cabeçalho: magic `NTRP`, versão (u16), flags (u16), quantidade de registros (u32) e CRC32 do corpo (u32). Cada registro tem 28 bytes:

| Campo | Tipo | Observação |
| --- | --- | --- |
| game\_id | u32 | ID do jogo no RA |
| ach\_id | u32 | ID da conquista no RA; 0 indica Platina do jogo |
| unlock\_rtc | u64 | Segundos do RTC do PSP no desbloqueio |
| session\_id | u32 | Sessão do plugin que registrou |
| points | u16 | Pontos do RA |
| tier | u8 | 0 bronze, 1 prata, 2 ouro, 3 platina |
| flags | u8 | bit0 sincronizado, bit1 assistido por cheat, bit2 rejeitado pelo servidor, bit3 relógio suspeito |
| crc | u32 | CRC32 do registro |

### journal.bin

Cada entrada começa com um marcador de 2 bytes e carrega o próprio CRC, então uma escrita interrompida só invalida o último registro. Além dos troféus, o plugin grava um marcador de sessão no início de cada jogo, com o RTC e o tempo monotônico, usado para detectar ajustes de relógio.

### Regras de integridade

- **Escrita do save data:** gravar em arquivo temporário, validar o CRC e renomear. Manter `TROPHY.BAK` com a versão anterior.
- **Journal:** abrir, acrescentar, fechar a cada troféu. São poucos por hora, então o custo é desprezível.
- **Incorporação idempotente:** a chave é (game\_id, ach\_id); duplicados são ignorados e vale o mais antigo.
- **Após incorporar:** mover o journal para `journal.old`, mantido até a próxima incorporação bem-sucedida.
- **Versionamento:** campo de versão com migrações em `core/`, testadas com arquivos de exemplo de cada versão.
- **Corrupção:** CRC inválido leva ao `.BAK`; se falhar também, reconstruir a partir do `journal.old`.

### Arquivo de conjunto (.set)

Texto UTF-8, uma linha por item, campos separados por TAB. Só entram conquistas oficiais (core) do RA. Formato simples para o plugin ler sem JSON:

```text
G  <game_id>  <título do jogo>  <hash_ra>  <versão do conjunto>
A  <ach_id>  <pontos>  <título>  <descrição>  <badge>  <mem_addr do rcheevos>
```

## 9. Modo offline e sincronização

O gerenciador é o único agente de sincronização. O plugin nunca usa a rede.

### Fluxo

1. No jogo, o plugin grava o desbloqueio no journal como pendente e mostra o popup.
2. Ao abrir o gerenciador, o journal é incorporado ao save data.
3. Com Wi-Fi e login válido, o gerenciador envia cada pendente ao RA, do mais antigo ao mais novo.
4. A resposta atualiza o registro. Troféus sincronizados são marcados e nunca reenviados.
5. Sem Wi-Fi, a ferramenta `tools/pc_sync` faz o mesmo sobre o Memory Stick montado no PC.

### Tratamento das respostas

| Situação | Tratamento |
| --- | --- |
| Sucesso | Marcar como sincronizado |
| Já concedida no servidor | Marcar como sincronizado, sem erro |
| Token inválido ou expirado | Pedir novo login; manter pendente |
| Falha de rede ou timeout | Manter pendente; até 3 tentativas por execução, com espera crescente |
| Rejeição definitiva (conquista removida, jogo não reconhecido) | Marcar como rejeitado; o troféu continua valendo localmente |
| Desbloqueio assistido por cheat | Nunca enviar; o troféu local fica marcado |

### Regras

- **Tempo do desbloqueio:** o RA aceita quantos segundos se passaram desde a conquista. Calcular como RTC no momento do sync menos RTC no desbloqueio. Funciona mesmo com o relógio do PSP errado, desde que não tenha sido ajustado entre os dois. Se os marcadores de sessão indicarem um salto, enviar 0 e marcar relógio suspeito.
- **Conflitos:** se a conquista já foi obtida pelo site, o RA ignora o duplicado. O gerenciador baixa os desbloqueios existentes do jogo para mostrá-los como “já conquistado no site”.
- **Idempotência:** reenviar nunca causa dano.
- **Conjuntos atualizados:** a chave continua sendo (game\_id, ach\_id). Conquistas removidas do conjunto ficam arquivadas, não apagadas.
- **Quando sincronizar:** ao abrir o gerenciador (opção automática) ou manualmente. Nunca dentro do jogo.
- **Modo somente local:** guarda troféus sem enviar nada. É o padrão até o cliente ser aprovado pelo RA.

## 10. Homebrew gerenciador

O gerenciador é um EBOOT.PBP que cuida de tudo o que não pode acontecer dentro do jogo: ver, baixar, configurar e sincronizar.

A interface de consulta dos troféus segue a do gerenciador de troféus do PlayStation 3: lista de jogos com progresso e, ao entrar num jogo, a lista de troféus com ícone, nome, descrição, tier e data. Arte e marcas continuam próprias (seção 12).

### Telas

| Tela | Conteúdo | Ações |
| --- | --- | --- |
| Início | Jogos com conjunto baixado, progresso (barra, x de y, pontos) e troféus recentes | ✕ abre o jogo; △ abre o menu |
| Detalhe do jogo | Conquistas com ícone, título, descrição, pontos, tier e data | L e R alternam o filtro: todas, conquistadas, pendentes |
| Troféus recentes | Linha do tempo dos últimos desbloqueios, com marca de sincronizado | ○ volta |
| Jogos instalados | Varre ISO, CSO e PBP no Memory Stick e o UMD, calcula hashes e mostra quais têm conjunto no RA | ✕ baixa o conjunto |
| Sincronização | Pendentes, último sync, resultado de cada envio | ✕ sincroniza agora |
| Configurações | Login do RA, posição e duração do popup, idioma, enviar ao RA (liga ou desliga), instalar ou remover o plugin | ✕ edita |
| Sobre | Versão, licenças e créditos ao RetroAchievements | ○ volta |

Navegação por direcional. A confirmação segue a configuração de botões do sistema (`sceUtilityGetSystemParamInt`), pois no console japonês ○ confirma e ✕ cancela.

### Notas de implementação

- **Visual:** tema escuro igual ao do popup, com o mesmo atlas de fonte. Meta de 60 fps.
- **Rede:** o diálogo nativo `sceUtilityNetconf` escolhe a conexão Wi-Fi; depois entra o mbedTLS para HTTPS.
- **Varredura:** pastas `ms0:/ISO`, `ms0:/PSP/GAME` e `disc0:`. Cache por tamanho e data de modificação para não recalcular hashes.
- **Instalação do plugin:** editar o arquivo de plugins do ARK com backup e confirmação, ou mostrar a linha para o usuário copiar. Linha modelo: `game, ms0:/seplugins/ntrophy.prx, on`. Confirmar o formato em cada versão do ARK.
- **Save data:** usar `sceUtilitySavedata` em modo de autosave para gravar `TROPHY.BIN`, ícone e título. Se a assinatura impedir a gravação, gravar os arquivos direto na pasta e documentar como o XMB reage.
- **Login:** pedir usuário e senha uma única vez, trocar por token e nunca guardar a senha.
- **Primeira execução:** aviso curto sobre o que é lido, guardado e enviado.

## 11. Integração com a API do RetroAchievements

O gerenciador fala com o RA pelo mesmo protocolo dos emuladores, usando as funções `rc_api_*` do rcheevos, com HTTPS via mbedTLS.

| Operação | Uso | Quando |
| --- | --- | --- |
| Login (`login2`) | Trocar usuário e senha por token | Uma vez |
| ID do jogo (`gameid`) | Descobrir o jogo pelo hash | Ao baixar um conjunto |
| Dados do conjunto (`patch` ou `achievementsets`) | Baixar conquistas e condições (MemAddr) | Ao baixar ou atualizar |
| Iniciar sessão (`startsession`) | Registrar a sessão ao sincronizar | Opcional |
| Conceder conquista (`awardachievement`) | Enviar pendentes, com segundos desde o desbloqueio e hash de validação | Sync |
| Desbloqueios do usuário (`unlocks`) | Saber o que já foi conquistado | Sync |
| Ícones | `https://media.retroachievements.org/Badge/<badge>.png`, convertidos para `.raw` | Download |

Os nomes acima devem ser conferidos nos headers do rcheevos. As requisições são montadas e interpretadas pelas funções `rc_api_*`, nunca escritas à mão.

### Autenticação e boa conduta

- Usuário e senha só aparecem no login. O token fica no perfil do save data e nunca no `config.ini` que o plugin lê.
- O User-Agent identifica o cliente: `NTrophy/<versão> (PSP; rcheevos/<versão>)`.
- Nenhuma chamada por frame ou durante o jogo; a rede só é usada na sincronização.
- Tokens e senhas nunca vão para o log.

### TLS com mbedTLS

- **Por que:** o `sceSsl` do PSP é antigo demais para o TLS exigido hoje pelo RA, então não serve.
- **Configuração:** TLS 1.2, suites ECDHE com AES-GCM, SNI ativo e verificação de certificado obrigatória.
- **Raízes de confiança:** descobrir a cadeia atual com `openssl s_client -connect retroachievements.org:443 -showcerts`, embutir as raízes e manter um `cacert.pem` atualizável no Memory Stick.
- **Memória:** buffers de 16 KB de entrada e de saída, com cerca de 60 KB por sessão, usando a RAM de usuário do homebrew.
- **Entropia:** usar o gerador do KIRK (`sceUtilsBufferCopyWithRange`, confirmar) misturado com temporizadores.
- **Relógio:** a validação de certificado precisa de data correta. Se o ano estiver absurdo, obter a hora por NTP (UDP 123) antes do handshake e oferecer o ajuste do RTC.
- **Desempenho:** o handshake leva alguns segundos num MIPS de 333 MHz; mostrar progresso na tela.

### Caminho alternativo por PC

- `tools/pc_sync` (Python 3 com `requests`) lê o Memory Stick montado por USB ou leitor, incorpora o journal, baixa conjuntos, envia pendentes e reescreve `TROPHY.BIN` no mesmo formato.
- É a primeira forma de sincronização a construir: valida protocolo e formatos sem depender do mbedTLS.
- Também é o único caminho de sincronização no PSP Street.

## 12. Conformidade com o RetroAchievements e licenças

### Regras do RA

- Falar com a equipe do RA (Discord ou fórum de desenvolvedores) antes de enviar desbloqueios. Clientes não oficiais precisam ser identificados e aprovados.
- Apenas modo softcore: no hardware real não dá para garantir as condições do hardcore.
- Padrão “somente local” até a aprovação do cliente.
- Desbloqueios feitos com cheats ativos nunca são enviados.
- Conjuntos e ícones ficam em cache local, para uso do próprio usuário. O projeto não os redistribui.
- Usar uma conta de teste durante o desenvolvimento.

### Marcas e conteúdo

- O projeto não é afiliado ao RetroAchievements nem à Sony. Nome, ícones e arte são próprios, sem a marca PlayStation ou ícones oficiais de troféu.
- Não distribui jogos, firmware nem BIOS.

### Licenças dos componentes

| Componente | Licença | Observação |
| --- | --- | --- |
| rcheevos | MIT | Incluir o aviso de copyright |
| mbedTLS | Apache-2.0 | Incluir aviso e arquivo NOTICE |
| stb\_image, stb\_truetype | Domínio público ou MIT | Sem exigência |
| Headers e libs do ARK-4 (SystemCtrl) | GPLv3 | Se o plugin incorporar código do ARK, avaliar GPLv3 para ele |
| pspsdk e pspdev | Estilo BSD | Conferir o texto |
| Fonte (Noto Sans ou Inter) | SIL OFL | Incluir a licença junto ao atlas |

A licença do projeto em si é uma decisão em aberto. Sugestão: GPLv3 para o plugin e MIT para o restante.

## 13. Roadmap em marcos

Cada marco só termina quando o critério de aceitação passa. A ordem põe o que dá para testar no PC antes do que exige hardware.

| Marco | Entregável | Critério de aceitação |
| --- | --- | --- |
| M0 Fundação | Repositório, CI com Docker, builds `host` e `psp`, estrutura de pastas, `CLAUDE.md` | `ctest` passa no PC; PRX e EBOOT vazios carregam sem erro no PSP-3000 |
| M1 Popup | Renderer em `core/` com os 4 formatos de pixel, PNGs de referência, hook que mostra um popup de teste por combinação de botões | Design aprovado por você; popup aparece em 3 jogos sem falhas visuais; desenho em menos de 1 ms |
| M2 Dados | Journal, `TROPHY.BIN`, incorporação, migrações, testes de corrupção | Testes de host com CRC adulterado e escrita truncada passam; reset forçado durante a gravação não perde troféu |
| M3 Detecção | rcheevos no plugin, leitura de RAM, `.set` manual de um jogo, `index.dat` | Desbloqueio real no jogo de teste dispara o popup e grava no journal; custo médio abaixo de 0,16 ms por frame |
| M4 Gerenciador | Telas principais, leitura do save data, incorporação do journal, instalação do plugin | Fluxo offline completo: jogar, desbloquear, abrir o gerenciador e ver o troféu |
| M5 Sync por PC | `pc_sync` com login, download de conjuntos e ícones e envio de pendentes | Troféus feitos offline aparecem no perfil de teste do RA |
| M6 Sync no PSP | mbedTLS, Wi-Fi e as mesmas operações do PC | Sincronização por Wi-Fi no PSP-3000 sem travar; erros de rede tratados |
| M7 Compatibilidade | Testes em 1000, 2000, Go e Street, ARK-4 e perfil de memória | Matriz de testes toda verde; 2 h de jogo sem falhas |
| M8 Lançamento | Documentação, instalador, licenças, versão 1.0 | Pacote ZIP instalável por qualquer pessoa seguindo o README |

## 14. Plano de testes

Como não há depurador no hardware, a maior parte da lógica é validada no PC e o PSP real serve para o que só ele mostra: hook, desempenho e rede.

| Camada | Como | O que valida |
| --- | --- | --- |
| Host (PC) | CTest com ASan e UBSan; fuzzing dos parsers de `.set`, `index.dat`, journal e `TROPHY.BIN` | Formatos, incorporação, migrações, tiers, fila do popup |
| Render | Imagens de referência do popup nos 4 formatos de pixel e nos 4 cantos | Visual e blend |
| RAM simulada | Host com buffer falso de memória e eventos sintéticos | rcheevos e avaliação por frame |
| PPSSPP | Gerenciador, sem o plugin de kernel | Interface, save data, varredura, fluxos de erro |
| PSP-3000 real (ARK-2) | Plugin em jogos reais e Wi-Fi | Hook, popup, desempenho, sincronização |
| Matriz de modelos | 1000 (memória), 2000, Go (ef0), Street (sem Wi-Fi) e ARK-4 | Compatibilidade |

### Cenários obrigatórios

- Jogo sem conjunto no RA: o plugin fica dormente, sem custo perceptível.
- Três jogos com conjunto no RA: um leve, um pesado, e ao menos um em cada formato de pixel (565 e 8888).
- Rajada de 5 desbloqueios seguidos, para a fila do popup.
- Uso totalmente offline por dias, seguido de sincronização.
- Reset forçado ou bateria removida durante a gravação do journal e do save data.
- Suspender e retomar o console durante um popup.
- Memory Stick cheio ou protegido contra gravação.
- Relógio do PSP ajustado entre o desbloqueio e a sincronização.
- Conjunto atualizado no servidor depois de troféus já ganhos.
- Plugin de cheats ativo.
- Sessão de 2 horas com medição de memória e tempo de frame.
- Instalação limpa seguindo apenas o README.

### Relato de teste (para colar na conversa com o Opus)

```text
Modelo, firmware e CFW:
Jogo (ID) e versão:
Marco testado:
Passos:
Esperado:
Observado:
Log (ntrophy.log) e foto ou vídeo:
```

O log em arquivo no Memory Stick é a ferramenta principal no hardware. Usar PSPLink quando estiver disponível.

## 15. Riscos, limitações e mitigações

Os maiores riscos são o mapeamento de memória por jogo, o TLS no PSP e a aprovação do RA. Todos têm um plano que mantém o produto útil mesmo se falharem.

| Risco | Mitigação | Plano B |
| --- | --- | --- |
| Mapeamento de endereços RA para PSP incorreto | Ler a tabela do rcheevos e validar com um jogo de conjunto conhecido já no M3 | Deslocamento ajustável por jogo no `config.ini` |
| Conflito de hook com outros plugins (como CWCheat) | Chamar sempre a função original e testar combinações | Hook em outro ponto do vídeo, escolhido após os testes |
| Memória apertada na PSP-1000 | Orçamento da seção 2 e medição a cada marco | Popup sem ícone nesse modelo |
| Save data assinado recusa a gravação | Testar já no M2 e no M4 | Gravar os arquivos direto na pasta |
| TLS: memória, tempo ou certificados | Construir primeiro o sync por PC; mbedTLS depois | PC como caminho oficial e Wi-Fi como extra |
| Aprovação do RA demorada ou negada | Contato cedo com a equipe; modo somente local | Manter o projeto em modo local, sem envio |
| Hash diferente do esperado (ISO alterada, CSO, versão regional) | Hash dos arquivos lidos de `disc0:` e exibição do hash no gerenciador | Associar o jogo ao conjunto manualmente |
| Relógio do PSP errado | Diferença de RTC e marcadores de sessão | Enviar 0 segundos e marcar como suspeito |
| Falso positivo de conquista por estado de memória diferente | Testar em jogos reais; só avaliar alguns segundos após o início do jogo | Lista local para desativar uma conquista problemática |
| O Opus inventar funções ou NIDs do SDK | Exigir citação de header e arquivo, e compilar sempre | Revisão manual dos trechos de kernel |

### Limitações conhecidas

- Só funcionam jogos de PSP que já tenham conjunto no RA.
- Wi-Fi limitado ao que o PSP suporta (802.11b, 2,4 GHz).
- Sem hardcore, placares e rich presence na v1.
- A aparência no XMB do save data depende do firmware e do CFW.
- O popup é desenhado pela CPU: 2,3 a 2,7 ms por quadro no PSP-3000, acima da meta de 1 ms, e com piscada leve em jogos de buffer único, como o Midnight Club. O desenho pelo GE travou o PSP e fica para depois (docs/DECISOES.md, D-027).

## 16. Roteiro de prompts para o Claude Opus

Use este documento como contexto fixo e trabalhe um marco por vez, sempre compilando e testando antes de avançar.

### Preparação

1. Crie o repositório vazio e salve este documento em `docs/ESPECIFICACAO.md`, exportado em Markdown.
2. Abra o Claude Code com o Opus na raiz do repositório.
3. Clone como referência somente leitura o ARK-4, o rcheevos e os exemplos do pspsdk, em `refs/`.
4. Rode o prompt P0 para gerar o `CLAUDE.md`, que repete as regras abaixo em toda sessão.

### Regras fixas (conteúdo do CLAUDE.md)

```markdown
# NTrophy: regras do projeto
- Leia docs/ESPECIFICACAO.md antes de qualquer tarefa. Trabalhe em um marco por vez.
- Nunca invente função, NID ou struct do PSP. Confira em refs/ (pspsdk, ARK-4, rcheevos)
  e cite arquivo e linha. Se não achar, diga e pergunte.
- core/ é C11 portável: nenhum include do pspsdk. A plataforma entra só por nt_platform_t.
- Sem malloc no caminho de cada frame. O plugin nunca escreve na RAM do jogo.
- Todo formato de arquivo tem versão, CRC e teste de corrupção.
- Compile (host e psp) e rode ctest antes de dizer que terminou. Mostre a saída.
- O que só dá para validar no hardware sai com log e roteiro de teste para eu executar,
  sem afirmar que funciona.
- Commits pequenos, mensagem em português, um assunto por commit.
- Em dúvida de design, proponha 2 opções com prós e contras antes de codar.
```

### Prompts por marco

**P0 · Fundação (M0)**

```text
Leia docs/ESPECIFICACAO.md. Execute o marco M0: crie a estrutura de pastas da seção 5,
o CMake com alvos host e psp, o Dockerfile e o CI, os submódulos (rcheevos, mbedtls, stb)
e o CLAUDE.md com as regras fixas. Compile os dois alvos e rode ctest. Ao final, liste o
que tive de fazer manualmente e o que falta.
```

**P1 · Popup (M1)**

```text
Marco M1. Implemente em core/ o renderer do popup (seção 7): atlas de fonte, blend nos 4
formatos de pixel, animação por tempo e fila. Crie um programa de host que gera PNGs de
referência (4 formatos, 4 cantos, 4 tiers, título longo, platina). Pare e me mostre os PNGs
para aprovação antes de ligar o hook. Depois, no plugin, faça o hook de
sceDisplaySetFrameBuf e um popup de teste acionado por L+R+START. Cite nos headers cada
função e NID usados.
```

**P2 · Dados (M2)**

```text
Marco M2. Implemente journal.bin e TROPHY.BIN (seção 8) em core/, com versionamento, CRC,
incorporação idempotente, .BAK e recuperação a partir do journal.old. Escreva testes de
host com CRC adulterado, arquivo truncado, duplicados e migração de versão. Use fuzzing nos
parsers. Nada de rede nem de SDK do PSP aqui.
```

**P3 · Detecção (M3)**

```text
Marco M3. Integre o rc_runtime do rcheevos ao plugin. Implemente o leitor de .set e de
index.dat, o callback de leitura de RAM com o mapeamento RA para PSP (consulte
consoleinfo.c e cite o trecho), a identificação do jogo e a detecção de cheats. Crie um
simulador de host com RAM falsa para testar a avaliação. Entregue também um roteiro de
teste para eu rodar no PSP-3000 com [jogo], pedindo o ntrophy.log como evidência.
```

**P4 · Gerenciador (M4)**

```text
Marco M4. Construa o gerenciador (seção 10): telas, navegação com a configuração de botões
do sistema, leitura de TROPHY.BIN, incorporação do journal, varredura de jogos com cache de
hash, geração de index.dat e instalação do plugin com backup. Teste no PPSSPP o que for
possível e liste o que depende do hardware.
```

**P5 · Sync por PC (M5)**

```text
Marco M5. Crie tools/pc_sync em Python: login, download de conjuntos e ícones (convertendo
para .raw 36x36), envio de pendentes com segundos desde o desbloqueio e tratamento das
respostas da seção 9. Use conta de teste e o modo somente local por padrão. Inclua testes
com respostas gravadas (mocks).
```

**P6 · Sync no PSP (M6)**

```text
Marco M6. Porte a sincronização para o gerenciador usando rc_api e mbedTLS (seção 11):
conexão pelo sceUtilityNetconf, handshake TLS 1.2 com verificação, bundle de raízes, NTP
para o relógio e barra de progresso. Meça memória e tempo do handshake e relate os números.
```

**P7 · Compatibilidade (M7)**

```text
Marco M7. Revise a compatibilidade: caminhos ef0 e ms0 por modelo, orçamento de memória da
PSP-1000, formatos de pixel e ARK-4. Atualize a seção 15 e gere a matriz de testes da
seção 14 para eu preencher.
```

**P8 · Lançamento (M8)**

```text
Marco M8. Escreva README com instalação passo a passo, CHANGELOG, avisos de licença, script
de empacotamento do ZIP e checklist de lançamento.
```

### Boas práticas

- Uma conversa por marco. No início, peça: “resuma o estado do repositório e o próximo passo”.
- Use o modo de planejamento antes de M3 e M6, que são os mais arriscados.
- Quando algo falhar no hardware, cole o `ntrophy.log` e o relato de teste da seção 14.
- Peça uma revisão cética do código de kernel: use-after-free, I/O dentro do hook, corridas entre threads e estouro em parsers.
- Não aceite código de kernel sem citação de header.
- Mantenha `docs/DECISOES.md` com cada decisão e o motivo.
