# Roteiro de teste: M5 (sincronização pelo PC)

Critério (seção 13): troféus feitos offline aparecem no perfil de teste do RA. Use uma **conta de teste** do RA (seção 12).

1. Siga `pc/pc_sync/LEIAME.md` do pacote até o passo 4 (`sincronizar`, sem `--enviar`).
2. **Esperado:** a lista dos seus jogos com "jogo <id>, N conquistas". Jogos sem conjunto no RA aparecem como "sem conjunto no RA para este hash".
3. Abra o NTrophy no PSP: os jogos agora mostram o progresso e os ícones.
4. Jogue um desses jogos e faça uma conquista (é o teste do M3, agora sem o conversor manual).
5. No PC, rode `sincronizar --enviar` com a conta de teste.
6. **Esperado:** "Enviados: 1"; a conquista aparece no perfil da conta de teste no site, e no NTrophy o troféu muda para "Enviado ao RetroAchievements".

Mande a saída do terminal (pode apagar o usuário), e diga se algum jogo seu não foi reconhecido (nome do arquivo e se é ISO, CSO ou PBP).
