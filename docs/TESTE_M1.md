# Roteiro de teste no hardware: M1

Critério de aceitação (seção 13): o popup aparece em 3 jogos sem falhas visuais e o desenho leva menos de 1 ms.

## Instalação

1. Baixe o artefato `ntrophy-psp-<commit>` da execução mais recente do workflow `build` no branch `m1-popup` (aba **Actions** do GitHub).
2. Copie `seplugins/ntrophy.prx` para `ms0:/SEPLUGINS/`, substituindo o do M0. A linha do `PLUGINS.TXT` continua a mesma:
   ```text
   game, ms0:/SEPLUGINS/ntrophy.prx, on
   ```
3. Apague `ms0:/PSP/COMMON/NTROPHY/ntrophy.log` para começar com o log limpo.

## Teste em cada jogo

1. Abra o jogo e espere chegar a uma tela com imagem em movimento (menu ou corrida).
2. Segure **L + R** e aperte **baixo** no direcional.
3. **Esperado:** um popup entra pela esquerda, no alto da tela, fica 4 segundos e sai pela esquerda.
4. Repita mais 4 vezes. A sequência é: bronze, prata, ouro, platina e um nome longo cortado com "…".
5. Teste a fila: aperte a combinação 3 vezes seguidas, rápido. Os popups devem aparecer um depois do outro, com uma pausa curta entre eles.
6. Saia do jogo.

Observe em cada popup:
- se o popup pisca, some em alguns quadros ou aparece em cima de imagem errada;
- se as cores estão certas (fundo escuro, troféus nas cores do tier);
- se o jogo fica mais lento ou trava.

## Modos de desenho (diagnóstico)

**L + R + cima** troca o modo de desenho e mostra um popup no modo novo. O título do popup começa com "Modo 1" a "Modo 4". O plugin começa no modo 4 (fim do GE). Teste os três em cada jogo e anote em quais o popup fica estável.

## Log esperado

Em `ms0:/PSP/COMMON/NTROPHY/ntrophy.log`:

```text
NTrophy 0.0.1 M1 carregado, modelo 03g, hook ok
fb novo: 0x04000000 stride 512 formato 3 sync 1, chamadas ate agora 1
fb novo: 0x04088000 stride 512 formato 3 sync 1, chamadas ate agora 2
teste: popup 1 enfileirado
popup: chamadas do jogo 273, quadros desenhados 273, media 600 us, max 900 us, espera GE media 2000 us, recusados 0, fb 0x04088000 stride 512 formato 3
```

- `hook ok`: o hook foi instalado. `hook FALHOU` significa que o plugin desistiu e o jogo seguiu sem popup.
- `fb novo`: cada combinação diferente de framebuffer que o jogo usou. Jogos com troca de buffer mostram 2 ou 3 endereços.
- `chamadas do jogo`: quantas vezes o jogo trocou a imagem da tela enquanto o popup estava ativo. Perto de 0 significa que o jogo não troca a imagem por esse caminho naquele momento.
- `quadros desenhados`: quantos quadros o popup apareceu. A 60 fps, cerca de 270; a 30 fps, cerca de 135.
- `media` e `max`: tempo de desenho por quadro. A meta é média abaixo de 1000 us.
- `espera GE media`: quanto o jogo esperou o chip gráfico terminar antes do desenho. Só acontece com popup na tela.
- `recusados`: quadros em que o framebuffer não era reconhecido. Deve ser 0.
- `formato`: 0 = 565, 1 = 5551, 2 = 4444, 3 = 8888.

## Relato (um por jogo)

```text
Modelo, firmware e CFW:
Jogo (ID) e versão:
Marco testado: M1
O popup apareceu? Piscou ou teve falha visual?
O jogo ficou lento ou travou?
Foto ou vídeo do popup:
Log (ntrophy.log):
```

Se algo travar, troque `on` por `off` no `PLUGINS.TXT` e mande o relato.
