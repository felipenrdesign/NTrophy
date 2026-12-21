# Popup de troféu: design para aprovação (M1)

Prévias geradas no PC pelo mesmo código que vai rodar no PSP (`core/`). Para regenerar: `cmake --build build-host --target update_popup_refs`.

| Arquivo | O que mostra |
| --- | --- |
| `docs/popup/tela_2x.png` | Uma tela inteira (480×272) ampliada 2×, para ver a proporção |
| `docs/popup/posicoes.png` | As 4 posições em tamanho real: superior esquerdo, superior direito, superior central e inferior central |
| `docs/popup/folha.png` | Recortes ampliados 3×, de cima para baixo: formatos 565, 5551, 4444 e 8888; bronze, prata, ouro e platina com o ícone padrão; título longo; inglês; 1 ponto; quadros da animação em 20, 60 e 125 ms (entrada) e 4400 ms (saída) |
| `tests/ref/popup/*.png` | Cada cena em 480×272, usada como referência pelo teste `test_popup_ref` |

O fundo imita um jogo e tem uma faixa branca e uma vermelha sob os popups de cima, para mostrar a translucidez de 88%. O ícone colorido é sintético: os badges do RA não são redistribuídos.

## Medidas (seção 7)

| Elemento | Valor |
| --- | --- |
| Caixa | 236×44, cantos de 6 px, #15171C a 88%, borda de 1 px branca a 10% |
| Ícone | 36×36 em (4, 4), cantos de 4 px |
| Linha 1 | Inter SemiBold 12 px, #F2F2F2, linha de base em y = 19, até 160 px de largura |
| Linha 2 | Inter Regular 9 px, #A9ADB5, linha de base em y = 32, até 178 px |
| Troféu do tier | 12×12 em (214, 8), desenhado por código |
| Animação | Entrada 250 ms (fade e deslize de 12 px, curva cúbica), 4 s parado, saída 300 ms |
| Fila | 5 pendentes, 400 ms entre popups |

## Pontos para você decidir

1. **Platina:** linha 1 "Platina conquistada", linha 2 o nome do jogo. A alternativa é inverter (nome do jogo em destaque).
2. **Sem ícone do RA:** o popup mostra o troféu do tier num quadrado cinza. Também vale para a platina.
3. **Translucidez:** com 88%, uma faixa branca forte do jogo aparece atrás do texto (veja a linha 2 em `tela_2x.png`). Se incomodar, 92% resolve sem perder o efeito.
