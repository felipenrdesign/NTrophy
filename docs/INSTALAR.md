# Instalar o NTrophy

Precisa de um PSP com o CFW **ARK-4** (testado no PSP-3000) e de um PC para preparar o Memory Stick. No PSP Go, troque `ms0:` por `ef0:` em todo o texto.

## 1. Copiar os arquivos

1. Ligue o PSP no PC pelo USB (**Configurações › Conexão USB**) ou ponha o Memory Stick num leitor.
2. Extraia o `NTrophy-<versão>-PSP.zip` direto na raiz do Memory Stick. Ficam assim:
   ```text
   SEPLUGINS/ntrophy.prx           o plugin (troféus durante o jogo)
   PSP/GAME/NTrophy/EBOOT.PBP      o gerenciador (lista de troféus)
   ```

## 2. Ativar o plugin

1. Abra `SEPLUGINS/PLUGINS.TXT` no Memory Stick com o Bloco de Notas. Se não existir, crie.
2. Acrescente esta linha e salve:
   ```text
   game, ms0:/SEPLUGINS/ntrophy.prx, on
   ```
   No PSP Go com o jogo na memória interna, use `ef0:/SEPLUGINS/ntrophy.prx`.
3. Também dá para ativar pelo menu do ARK (**Plugins**), sem editar o arquivo.

## 3. Baixar as conquistas (no PC)

O plugin só reconhece jogos cujas conquistas estejam no Memory Stick. Use o programa de sincronização:

1. Baixe o arquivo do seu sistema na página da versão:
   - Windows: `ntrophy-sync-<versão>-windows.exe`;
   - Linux: `ntrophy-sync-<versão>-linux.tar.gz`;
   - macOS com Apple Silicon: `ntrophy-sync-<versão>-macos.tar.gz` (Macs com Intel: `ntrophy-sync-<versão>-python.zip`, com o Python 3.8 ou mais novo).
2. Abra o programa. O navegador abre a página do NTrophy.
   - **Windows:** se aparecer "O Windows protegeu o computador", clique em **Mais informações** e em **Executar assim mesmo**. O programa não tem assinatura digital paga.
   - **macOS:** na primeira vez, clique com o botão direito no programa e escolha **Abrir**.
   - **Linux:** extraia e rode `./ntrophy-sync`.
3. Escolha o Memory Stick na lista e entre com a sua conta do [RetroAchievements](https://retroachievements.org). A senha não fica guardada.
4. Clique em **Baixar catálogo**. Isso traz as conquistas de todos os jogos de PSP e leva alguns minutos (só na primeira vez).
5. Clique em **Sincronizar**. Isso acha os jogos do cartão (pastas `ISO/` e `PSP/GAME/`) e baixa os ícones das conquistas e dos jogos.
6. Clique em **Fechar o programa** e tire o PSP da Conexão USB.

## 4. Jogar

1. Abra um jogo que tenha conquistas no RetroAchievements.
2. Ao desbloquear uma conquista, o popup "Troféu Conquistado!" aparece no canto da tela. O troféu fica gravado no Memory Stick na hora, sem internet.
3. Para ver os troféus, abra **Jogo › Memory Stick › NTrophy** no XMB.

Para testar o popup em qualquer jogo, aperte **L + R + ↓**.

## Configurar (opcional)

Edite `PSP/COMMON/NTROPHY/config.ini` no PC. Posição e idioma também mudam no gerenciador.

```text
position=0        0 esquerda, 1 direita, 2 topo central, 3 base central
lang=pt           pt ou en
duration=4        segundos do popup na tela (2 a 10)
off=ULUS10383     desliga o plugin num jogo (uma linha por jogo)
ach_off=12345     desliga uma conquista com problema (uma linha por conquista)
```

## Problemas

- **Nada acontece no jogo:** veja `PSP/COMMON/NTROPHY/ntrophy.log`. A linha `rc: jogo ...` mostra o código do jogo. Se vier `plugin dormente`, a linha anterior diz o motivo (por exemplo, jogo sem conjunto no RA).
- **O jogo travou:** troque `on` por `off` na linha do `PLUGINS.TXT` e abra um relato em https://github.com/felipenrdesign/PSPTrophy/issues com o `ntrophy.log`.
- **Desinstalar:** apague a linha do `PLUGINS.TXT`, `SEPLUGINS/ntrophy.prx` e `PSP/GAME/NTrophy/`. Os troféus ficam em `PSP/SAVEDATA/NTRO00001DATA/` e `PSP/COMMON/NTROPHY/`.
