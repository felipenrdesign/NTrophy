# pc_sync: sincronizar o NTrophy pelo PC

Precisa só do Python 3.8 ou mais novo (https://www.python.org). Não instala nada além disso.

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
