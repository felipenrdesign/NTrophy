# Roteiro de teste no hardware: M0

Critério de aceitação (seção 13): o PRX e o EBOOT vazios carregam sem erro no PSP-3000.

## Onde baixar os arquivos

No GitHub, abra **Actions**, escolha a execução mais recente do workflow `build` no branch e baixe o artefato `ntrophy-psp-<commit>`. Ele tem o layout da raiz do Memory Stick:

```text
seplugins/ntrophy.prx
PSP/GAME/NTrophy/EBOOT.PBP
```

## Teste 1: gerenciador

1. Copie `PSP/GAME/NTrophy/` para `ms0:/PSP/GAME/`.
2. No XMB, abra **Jogo > Memory Stick > NTrophy**.
3. **Esperado:** tela preta com `NTrophy 0.0.1 (M0)` e duas linhas de texto.
4. Aperte HOME e saia.
5. **Esperado:** volta ao XMB sem travar.

## Teste 2: plugin

1. Copie `seplugins/ntrophy.prx` para `ms0:/seplugins/`.
2. Ative o plugin só em jogos. No ARK-4, adicione ao arquivo de plugins (`ms0:/SEPLUGINS/PLUGINS.TXT`; confirme o nome na sua versão do ARK) a linha:
   ```text
   game, ms0:/seplugins/ntrophy.prx, on
   ```
   No ARK-2, use o arquivo de plugins da sua instalação e anote qual foi.
3. Reinicie o console e abra qualquer jogo de PSP.
4. Jogue por pelo menos 10 segundos e saia para o XMB.
5. Veja `ms0:/PSP/COMMON/NTROPHY/ntrophy.log` (pelo PC ou pelo gerenciador de arquivos do ARK).
6. **Esperado:** uma linha `NTrophy 0.0.1 M0 carregado, modelo 03g` (ou o código do seu modelo) por jogo aberto, e o jogo funcionando normalmente.
7. Abra o XMB e um homebrew qualquer. **Esperado:** nenhuma linha nova, porque o plugin só carrega em modo jogo.

## Relato

```text
Modelo, firmware e CFW:
Jogo (ID) e versão:
Marco testado: M0
Arquivo e linha de plugins usados:
Passos:
Esperado:
Observado:
Log (ntrophy.log) e foto ou vídeo:
```

Se o jogo travar ou a linha não aparecer, desative o plugin (`off`) e mande o relato.

## Resultados

| Data | Console e CFW | Jogo | Teste 1 (gerenciador) | Teste 2 (plugin) |
| --- | --- | --- | --- | --- |
| 21/12/2026 | PSP-3000, ARK 5.2.2 | Midnight Club: L.A. Remix | Passou: texto correto, HOME volta ao XMB | Passou: jogo normal por mais de 20 s, linha gravada em `ms0:/PSP/COMMON/NTROPHY/ntrophy.log` |

Linha de plugins usada: `game, ms0:/SEPLUGINS/ntrophy.prx, on` em `ms0:/SEPLUGINS/PLUGINS.TXT`.
