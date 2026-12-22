**Versão de teste (beta).** A detecção de conquistas ainda está sendo validada em jogos reais. Relatos são bem-vindos em [Issues](https://github.com/felipenrdesign/NTrophy/issues).

## Arquivos

| Arquivo | Para quê |
| --- | --- |
| `NTrophy-<versão>-PSP.zip` | Plugin e gerenciador. Extraia na raiz do Memory Stick. |
| `ntrophy-sync-<versão>-windows.exe` | Sincronização pelo PC, Windows. |
| `ntrophy-sync-<versão>-linux.tar.gz` | Sincronização pelo PC, Linux. |
| `ntrophy-sync-<versão>-macos.tar.gz` | Sincronização pelo PC, macOS com Apple Silicon (se não estiver na lista, use o zip Python). |
| `ntrophy-sync-<versão>-python.zip` | Sincronização com Python 3.8+ (qualquer sistema, inclusive Mac com Intel). |
| `SHA256SUMS.txt` | Somas para conferir os downloads. |

Tutorial: [docs/INSTALAR.md](https://github.com/felipenrdesign/NTrophy/blob/main/docs/INSTALAR.md) (também vai dentro do zip, como `LEIA-ME.md`).

## Limitações desta versão

- O envio de troféus ao RetroAchievements fica desligado até o NTrophy ser aprovado pela equipe do RA. Tudo funciona offline e fica guardado para enviar depois.
- Sincronização só pelo PC. Pelo Wi-Fi do PSP fica para uma próxima versão.
- O popup é desenhado pela CPU: pode piscar levemente em jogos de buffer único.
- Só jogos com conjunto de conquistas no RA. Sem modo hardcore, placares ou rich presence.

O NTrophy não é afiliado ao RetroAchievements nem à Sony.
