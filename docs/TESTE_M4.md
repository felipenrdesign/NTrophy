# Roteiro de teste no hardware: M4

Critério (seção 13): fluxo offline completo, ou seja, jogar, desbloquear, abrir o gerenciador e ver o troféu. As telas estão em `docs/gerenciador/`.

## Instalação

Do artefato `ntrophy-psp-<commit>`, copie `PSP/GAME/NTrophy/EBOOT.PBP` para `ms0:/PSP/GAME/NTrophy/` e `seplugins/ntrophy.prx` para `ms0:/SEPLUGINS/`.

## Testes

1. **Abrir:** no XMB, abra **Jogo > Memory Stick > NTrophy**. A tela "Troféus" deve listar os jogos que têm save no Memory Stick, com o nome tirado do save. Jogos sem conjunto aparecem como "Sem conjunto do RA associado".
2. **Navegar:** ↑ e ↓ movem, ✕ abre um jogo, ○ volta, △ abre o menu. Num jogo com `.set` (do teste do M3), L e R trocam o filtro e ✕ mostra o detalhe do troféu.
3. **Fluxo offline:** desbloqueie uma conquista no jogo do M3, saia, abra o NTrophy. O troféu deve aparecer no jogo e em **△ > Troféus recentes**, como "Aguardando envio".
4. **Plugin:** em **△ > Configurações > Plugin do NTrophy no ARK**, aperte ✕. Deve aparecer "instalado" (ou "já está instalado"). Confira que o `PLUGINS.BAK` foi criado.
5. **Conta:** em **△ > Sincronizar com o RA > Conta do RetroAchievements**, digite o seu usuário no teclado. Em **Comparar com amigos**, digite a Web API Key. Saia e abra de novo: os dois devem continuar salvos.
6. **Idioma e posição:** em Configurações, troque o idioma para English e veja a interface mudar.

## O que mandar

Fotos das telas (início, um jogo, recentes), o que travou ou ficou estranho, e se algum jogo com save não apareceu na lista.
