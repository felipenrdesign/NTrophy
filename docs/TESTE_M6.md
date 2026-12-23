# Roteiro de teste no hardware: M6.1 (conexão segura)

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

## Relato

Mande o arquivo `PSP/COMMON/NTROPHY/net.log` (o mesmo texto da tela) e diga o modelo, o CFW e se a interface travou em algum momento.
