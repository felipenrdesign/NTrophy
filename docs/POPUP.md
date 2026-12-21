# Popup de troféu: design para aprovação (M1)

Prévias geradas no PC pelo mesmo código que vai rodar no PSP (`core/`). Para regenerar: `cmake --build build-host --target update_popup_refs`.

| Arquivo | O que mostra |
| --- | --- |
| `docs/popup/tela_2x.png` | Uma tela inteira (480×272) ampliada 2×, para ver a proporção |
| `docs/popup/posicoes.png` | As 4 posições em tamanho real: borda esquerda, borda direita, superior central e inferior central |
| `docs/popup/folha.png` | Recortes ampliados 3×, de cima para baixo: formatos 565, 5551, 4444 e 8888; bronze, prata, ouro e platina com o ícone padrão; nome longo; inglês; acentos em 565; quadros da animação em 20, 60 e 125 ms (entrada) e 4400 ms (saída) |
| `tests/ref/popup/*.png` | Cada cena em 480×272, usada como referência pelo teste `test_popup_ref` |

O fundo imita um jogo e tem uma faixa branca e uma vermelha sob os popups de cima, para mostrar a translucidez de 88%. O ícone colorido de losango é sintético: os badges do RA não são redistribuídos.

## Medidas

| Elemento | Valor |
| --- | --- |
| Caixa | 256×44, cantos retos, #15171C a 88%, contorno de 1 px branco a 10% sem o lado encostado na tela |
| Posição padrão | x = 0, y = 10; entra e sai pela esquerda |
| Ícone | 36×36 em (4, 4) |
| Linha 1 | "Troféu Conquistado!", M PLUS 1p Bold 12 px, #F2F2F2, linha de base em y = 18 |
| Linha 2 | Troféu do tier 12×12 em (48, 25) e o nome em x = 64, M PLUS 1p Medium 12 px, #D5D8DE, linha de base em y = 35, até 156 px |
| Marca | 22×22 em (226, 11): quadrado vazado com "NT", branco translúcido |
| Animação | Entrada 250 ms (fade e deslize da borda, curva cúbica), 4 s parado, saída 300 ms |
| Fila | 5 pendentes, 400 ms entre popups |
