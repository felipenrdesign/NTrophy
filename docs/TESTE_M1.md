# Roteiro de teste no hardware: M1

Critério de aceitação (seção 13): o popup aparece em 3 jogos sem falhas visuais e o desenho leva menos de 1 ms. Situação em 21/12/2026: ver docs/DECISOES.md, D-027.

## Instalação

1. Baixe o artefato `ntrophy-psp-<commit>` da execução mais recente do workflow `build` (aba **Actions** do GitHub).
2. Copie `seplugins/ntrophy.prx` para `ms0:/SEPLUGINS/`. A linha do `PLUGINS.TXT`:
   ```text
   game, ms0:/SEPLUGINS/ntrophy.prx, on
   ```
3. Apague `ms0:/PSP/COMMON/NTROPHY/ntrophy.log` para começar com o log limpo.

## Teste em cada jogo

1. Abra o jogo e espere chegar a uma tela com imagem em movimento.
2. Segure **L + R** e aperte **baixo** no direcional. Um popup entra pela esquerda, fica 4 segundos e sai.
3. Repita mais 4 vezes, esperando cada popup sumir. A sequência é: bronze, prata, ouro, platina e um nome longo cortado com "…".
4. Feche o jogo com um popup na tela. O PSP não deve travar.

Observe se o popup pisca, se as cores estão certas e se o jogo fica mais lento.

## Log esperado

```text
NTrophy 0.0.1 M1 carregado, modelo 03g, hook ok, saida ok
fb novo: 0x04088000 stride 512 formato 3 sync 1, chamadas ate agora 2
teste: popup 1 enfileirado
popup (troca de buffer): trocas 270, desenhos 268, media 2300 us, max 3000 us, reparos 4, recusados 0, fb 0x04110000 stride 512 formato 3
```

- `troca de buffer` ou `buffer unico`: a estratégia que o plugin escolheu para o jogo.
- `media` e `max`: tempo de cada desenho.
- `reparos` (troca de buffer) ou `passadas/pixels` (buffer único): quanto o jogo apagou o popup e o plugin repôs.
- `linha inicio/fim/max` (buffer único): linha de varredura no começo e no fim do desenho. O popup termina na linha 54; passar disso causa a piscada leve.

## Relato (um por jogo)

```text
Modelo, firmware e CFW:
Jogo (ID) e versão:
Marco testado: M1
O popup apareceu? Piscou ou teve falha visual?
O jogo ficou lento ou travou?
Log (ntrophy.log):
```
