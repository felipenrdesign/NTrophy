# pc_sync: sincronizar o NTrophy pelo PC

Serve para qualquer PSP, inclusive o PSP Street, que não tem Wi-Fi.

## Pelo navegador (recomendado)

Baixe o arquivo do seu sistema no pacote `ntrophy-sync-<sistema>` do CI. Não precisa instalar nada.

| Sistema | Arquivo | Como abrir |
| --- | --- | --- |
| Windows | `ntrophy-sync.exe` | Dois cliques. Se o Windows avisar "O Windows protegeu o computador", clique em **Mais informações** e depois em **Executar assim mesmo** (o programa não tem assinatura digital paga). |
| Linux | `ntrophy-sync-linux.tar.gz` | Extraia e rode `./ntrophy-sync` no terminal, ou dois cliques no gerenciador de arquivos. |
| macOS (Apple Silicon) | `ntrophy-sync-macos.tar.gz` | Extraia. Na primeira vez, clique com o botão direito em `ntrophy-sync` e escolha **Abrir**; o macOS pede confirmação porque o programa não é assinado. Em Macs com Intel, use o Python (abaixo). |

1. Ligue o PSP no PC pelo USB (**Configurações > Conexão USB**) ou ponha o Memory Stick num leitor.
2. Abra o programa. Uma janela de texto aparece e o navegador abre a página do NTrophy. Deixe a janela aberta enquanto usa.
3. Escolha o Memory Stick na lista (ou digite a pasta), entre com a conta do RetroAchievements e clique em **Sincronizar**.
4. No fim, clique em **Fechar o programa**.

A página só funciona neste PC: o programa escuta apenas em 127.0.0.1 e exige uma chave aleatória criada a cada abertura.

Com Python 3.8 ou mais novo instalado (https://www.python.org), `python pc_sync` (sem mais nada) abre a mesma página.

## Pelo terminal

Precisa do Python 3.8 ou mais novo. Não instala nada além disso.

1. Ligue o PSP no PC pelo USB (**Configurações > Conexão USB**) ou ponha o Memory Stick num leitor. Anote a letra da unidade, por exemplo `E:`.
2. Abra o terminal (no Windows, **Prompt de Comando**) na pasta `pc` do pacote do NTrophy.
3. Faça login uma vez. A senha não fica guardada; só um token, no save do NTrophy:
   ```text
   python pc_sync E:\ entrar
   ```
4. Sincronize:
   ```text
   python pc_sync E:\ sincronizar
   ```
   Isso junta os troféus do plugin, acha os jogos em `ISO/` e `PSP/GAME/` pelo hash do RetroAchievements e baixa os conjuntos e ícones. **Nada é enviado.**
5. Para enviar os troféus pendentes ao RetroAchievements, acrescente `--enviar`. Use só depois que o NTrophy for aprovado pela equipe do RA:
   ```text
   python pc_sync E:\ sincronizar --enviar
   ```
6. Para já ter o texto de **todos** os conjuntos de PSP no cartão (sem ícones), rode uma vez:
   ```text
   python pc_sync E:\ catalogo
   ```
   Leva alguns minutos (uma requisição por segundo, para não sobrecarregar o RA) e pode ser interrompido; rodando de novo, continua de onde parou. Depois disso o plugin reconhece qualquer jogo de UMD, ISO ou CSO sozinho, sem rodar `jogos`. Os ícones chegam quando você rodar `sincronizar`.
7. `python pc_sync E:\ status` mostra quantos troféus estão pendentes.

Troféus feitos com cheat e a Platina (que é só do NTrophy) nunca são enviados.
