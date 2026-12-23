# Roteiro de teste no hardware: M6 (sincronização pelo Wi-Fi)

Critério da etapa: o gerenciador conecta no retroachievements.org pelo Wi-Fi, com o certificado verificado, sem travar a interface.

## Preparar

1. Use o pacote do CI do commit indicado na conversa (`ntrophy-psp-<commit>`) e troque só `PSP/GAME/NTrophy/EBOOT.PBP`.
2. Tenha uma rede Wi-Fi 2,4 GHz com WPA2 (o PSP não conecta em WPA3 nem em 5 GHz).

## Teste 1: conexão

1. Abra o NTrophy, aperte △ e escolha **Sincronizar com o RA › Testar conexão (Wi-Fi)**.
2. Se o PSP não estiver conectado, aparece o diálogo de rede do sistema. Escolha a sua rede.
3. **Esperado:** "Testando a conexão..." e, em até uns 20 s, quatro linhas e a mensagem "Conexão com o RetroAchievements funcionando.":
   ```text
   Rede <sua rede>, IP 192.168..., DNS ... ms
   TCP ... ms, TLS ... ms a 333 MHz, memória ... KB, relógio ok
   TLS-ECDHE-...-WITH-..., raiz CN=...
   RA: HTTP 200 em ... ms, ... bytes
   ```
4. Durante o teste, mexa no direcional: a interface tem de continuar respondendo.

## Teste 2: cancelar e falhas

1. Comece o teste e aperte X de novo logo em seguida. **Esperado:** "Tempo esgotado" ou erro, sem travar.
2. Desligue o roteador (ou o interruptor de Wi-Fi do PSP) e teste. **Esperado:** erro de rede em até 45 s, sem travar.
3. Ajuste o relógio do PSP para 2020 (Configurações › Configurações do sistema › Data e hora) e teste. **Esperado:** "relógio pelo NTP" na segunda linha e conexão funcionando. Volte a data depois.

Mande o arquivo `PSP/COMMON/NTROPHY/net.log` (o mesmo texto da tela) e diga o modelo, o CFW e se a interface travou em algum momento.

## Teste 3: login (M6.2)

1. Em **Sincronizar com o RA**, escolha **Conta do RetroAchievements**. Digite o usuário e depois a senha.
2. **Esperado:** "Login ok como <usuário>." e a linha da conta mostra o seu usuário.
3. Feche e abra o NTrophy. **Esperado:** a conta continua lá, sem pedir senha.
4. Com o PSP no PC, abra `PSP/SAVEDATA/NTRO00001DATA/PROFILE.BIN` num editor de texto ou hexadecimal. **Esperado:** o usuário aparece; o token não.
5. Teste a senha errada uma vez. **Esperado:** "O RA recusou: Invalid user/password combination." e nada travado.

## Teste 4: sincronizar (M6.2)

1. Para ver o download, apague no PC o `PSP/COMMON/NTROPHY/sets/14204.set`, os `icons/*.raw` e o `hashes.dat` (faça uma cópia antes, se quiser).
2. No PSP, **Sincronizar com o RA › Sincronizar agora**.
3. **Esperado:** o andamento na tela ("Baixando o catálogo...", "Conjunto 1 de N", "Ícones de ... x de y") e, no fim, "Conjuntos e ícones atualizados." com três linhas de resumo (catálogo, conjuntos, ícones e tempo total).
4. Volte à lista de jogos. **Esperado:** o Midnight Club com o ícone do jogo e as conquistas com os ícones.
5. Abra o Midnight Club e confira no `ntrophy.log` a linha `rc: conjunto 14204 (...)`.
6. Comece outra sincronização e aperte X no meio. **Esperado:** "Sincronização interrompida..." sem travar, e o que já foi baixado continua no cartão.

## Relato

Mande o `net.log` de cada teste, o tempo total da sincronização e quantos jogos e ícones ela baixou.

