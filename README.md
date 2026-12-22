# NTrophy

Troféus no estilo do PS3 para o PSP, com as conquistas do [RetroAchievements](https://retroachievements.org). Funciona offline: o troféu fica gravado no Memory Stick na hora e é sincronizado depois, pelo PC.

![Popup de troféu nas quatro posições](docs/popup/posicoes.png)

> **Beta.** A detecção ainda está sendo validada em jogos reais e o envio ao RetroAchievements fica desligado até a aprovação da equipe do RA.

## Download

Baixe a versão mais recente em **[Releases](https://github.com/felipenrdesign/PSPTrophy/releases)**:

- `NTrophy-<versão>-PSP.zip`: plugin e gerenciador, para o Memory Stick;
- `ntrophy-sync`: programa de sincronização para Windows, Linux ou macOS (abre no navegador).

## Instalação rápida

1. Extraia o `NTrophy-<versão>-PSP.zip` na raiz do Memory Stick.
2. Acrescente ao `SEPLUGINS/PLUGINS.TXT`:
   ```text
   game, ms0:/SEPLUGINS/ntrophy.prx, on
   ```
3. No PC, abra o `ntrophy-sync`, entre com a conta do RetroAchievements e clique em **Baixar catálogo** e **Sincronizar**.
4. Jogue. Os troféus aparecem no jogo e no gerenciador (**Jogo › Memory Stick › NTrophy**).

Tutorial completo, com configuração e solução de problemas: **[docs/INSTALAR.md](docs/INSTALAR.md)**.

## Requisitos

- PSP com o CFW ARK-4. Testado no PSP-3000; os outros modelos devem funcionar, mas ainda não foram testados.
- Jogos de PSP (UMD, ISO ou CSO) com conjunto de conquistas no RetroAchievements.
- Um PC com Windows, Linux ou macOS para baixar as conquistas. Serve também para o PSP Street, que não tem Wi-Fi.

## O gerenciador

| | |
| --- | --- |
| ![Início](docs/gerenciador/1_inicio.png) | ![Jogo](docs/gerenciador/2_jogo.png) |
| ![Troféu](docs/gerenciador/4_trofeu.png) | ![Recentes](docs/gerenciador/6_recentes.png) |

Imagens geradas pelo renderizador do gerenciador no PC; no PSP a tela é a mesma.

## Limitações

- O popup é desenhado pela CPU e pode piscar levemente em jogos de buffer único.
- Sem modo hardcore, placares ou rich presence.
- Sincronização pelo Wi-Fi do PSP fica para uma próxima versão.

## Desenvolvimento

Build, testes e estrutura do código: [docs/DESENVOLVIMENTO.md](docs/DESENVOLVIMENTO.md).

## Licença e créditos

- [rcheevos](https://github.com/RetroAchievements/rcheevos) (MIT), [stb](https://github.com/nothings/stb) (domínio público), headers do [ARK-4](https://github.com/PSP-Archive/ARK-4), fonte M PLUS 1p (SIL OFL 1.1, `assets/fonts/OFL-MPLUS1p.txt`).

O NTrophy não é afiliado ao RetroAchievements nem à Sony. PSP é marca da Sony Interactive Entertainment.
