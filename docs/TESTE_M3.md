# Roteiro de teste no hardware: M3

Critério de aceitação (seção 13): um desbloqueio real no jogo de teste dispara o popup e grava no journal, com custo médio abaixo de 0,16 ms por quadro. Este roteiro também cobre o teste de reset forçado do M2.

## 1. Pegar as conquistas do jogo no RetroAchievements (no PC)

1. Entre em https://retroachievements.org com sua conta.
2. Abra **Settings** (configurações) e copie a **Web API Key**. Ela é sua; não mande para ninguém.
3. Procure o jogo no site e abra a página dele. O número no fim do endereço é o ID do jogo, por exemplo `retroachievements.org/game/1234`.
4. Abra no navegador, trocando `ID` e `CHAVE`:
   ```text
   https://retroachievements.org/API/API_GetGameExtended.php?i=ID&y=CHAVE
   ```
5. Salve a página (Ctrl+S) como `jogo.json`.

## 2. Descobrir o serial do jogo (no PSP)

1. Instale o plugin novo (artefato `ntrophy-psp-<commit>`, pasta `seplugins/`) e apague o `ntrophy.log`.
2. Abra o jogo, espere uns 10 segundos e saia.
3. No `ntrophy.log`, procure a linha `rc: jogo ULUS10160` (o código muda de jogo para jogo). Esse é o serial.

## 3. Converter e copiar (no PC)

1. Abra o `pc/conversor.html` do mesmo artefato no navegador (dois cliques).
2. Escolha o `jogo.json`, digite o serial e clique em **Converter**.
3. Baixe os dois arquivos e copie para o Memory Stick:
   - `<id>.set` em `PSP/COMMON/NTROPHY/sets/` (crie a pasta `sets`);
   - `index.dat` em `PSP/COMMON/NTROPHY/`.

## 4. Jogar e desbloquear

1. Apague o `ntrophy.log`.
2. Abra o jogo. Depois de uns 5 segundos o log deve ter as linhas abaixo (os números variam). Fora da PSP-1000, o esperado é `na particao 9`; `na particao 1` também serve, mas anote no relato (D-037). Se aparecer `heap nao criado`, mande o log inteiro.
   ```text
   rc: heap 512 KB na particao 9; particao 9 livre ... KB, maior bloco ... KB; particao 1 livre ... KB, maior bloco ... KB
   rc: conjunto 1234 (Nome do Jogo), conquistas 40, ja obtidas 0, ativas 40, recusadas 0, heap 60 KB (pico 70 KB)
   ```
3. Jogue até uma conquista fácil (a página do jogo no RA mostra as mais desbloqueadas).
4. **Esperado:** o popup "Troféu Conquistado!" aparece com o nome da conquista, e o log ganha:
   ```text
   rc: DESBLOQUEADA 5678 (5 pts): Nome da Conquista
   ```
5. Jogue pelo menos 1 minuto e saia. O log deve ter `rc: 60 s, quadros ..., media ... us`. A meta é média abaixo de 160 us.

## 5. Reset forçado durante a gravação (M2)

1. Abra o jogo e aperte **L + R + ↓**. Isso grava uma entrada de teste no journal.
2. Logo em seguida, segure o botão de energia até o PSP desligar.
3. Ligue o PSP, abra o jogo, aperte **L + R + ↓** mais uma vez e saia normalmente.
4. Mande o arquivo `PSP/COMMON/NTROPHY/journal.bin`. O esperado é que a entrada de antes do desligamento esteja lá, ou que só ela tenha se perdido, e que a de depois esteja inteira.

## O que mandar

- `ntrophy.log` e `journal.bin`;
- foto ou vídeo do popup do desbloqueio real;
- qual jogo, qual conquista e se o jogo ficou mais lento.

## 6. Configuração e conjuntos grandes (D-039, D-040)

1. Crie ou edite `PSP/COMMON/NTROPHY/config.ini` no PC (Bloco de Notas) e acrescente:
   ```text
   duration=8
   position=1
   ```
2. Abra o jogo e aperte **L + R + ↓**. **Esperado:** o popup de teste aparece à direita e fica uns 8 s parado.
3. Acrescente `off=ULUS10383`, abra o Midnight Club e confira no log `rc: jogo desligado no config.ini; plugin dormente`. Depois apague essa linha.
4. Abra um jogo cujo `.set` tenha mais de 128 KB (por exemplo o LUMINES II, 14203, de 127 KB, fica no limite; qualquer outro maior serve). **Esperado:** `rc: conjunto ...` com o pico do heap, e depois de 5 s `rc: avaliacao iniciada`.
5. Suspenda o PSP durante um popup de teste e retome. Anote se o popup continua, some ou trava.

