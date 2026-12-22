# Estado do projeto (para retomar numa nova sessão)

Atualizado em 22/12/2026. Leia isto, depois `CLAUDE.md`, `docs/ESPECIFICACAO.md` e `docs/DECISOES.md` (D-001 a D-036).

## Branches e PRs

| Marco | Branch | PR | Situação |
| --- | --- | --- | --- |
| M0 Fundação | `m0-fundacao` | #1 | No `main`. Testado no PSP-3000, ARK 5.2.2. |
| M1 Popup | `m1-popup` | #2 | No `main`. Desenho pela CPU (modo automático); limitações em D-027. |
| M2 Dados | `m2-dados` | #3 | No `main`. Falta o teste de reset forçado no hardware (roteiro em `docs/TESTE_M3.md`, passo 5). |
| M3 Detecção | `m3-deteccao` | #4 (base `main`) | Aberto. **Falta um desbloqueio real no PSP.** |
| M4 Gerenciador | `m4-gerenciador` | #5 (base `m3-deteccao`) | Aberto. Testado no PSP: nomes e velocidade ok (D-032, D-033). |
| M5 Sync por PC | `m5-sync-pc` | #6 (base `m4-gerenciador`) | Aberto. Testado só contra RA falso; falta teste com conta de teste do RA (`docs/TESTE_M5.md`). Inclui a revisão de segurança (D-035) e o catálogo só texto (D-036). |

Os PRs estão encadeados: juntar na ordem #4, #5, #6.

## Último pacote do CI

Workflow `build`, run 50914632329 (commit do catálogo, branch `m5-sync-pc`). Artefato `ntrophy-psp-<commit>` com `seplugins/ntrophy.prx` (127 KB), `PSP/GAME/NTrophy/EBOOT.PBP` e `pc/` (conversor, ntdump, pc_sync).

## Pendências com o usuário

1. **Teste do M3** no PSP: desbloqueio real, agora usando `pc_sync jogos` ou `catalogo` em vez do conversor manual.
2. **Teste do M5** com uma conta de teste do RA.
3. **Print público:** `docs/relatos/2026-12-22_inicio_sem_nomes.bmp` mostra o usuário do RA num repositório público. Perguntado se deve sair só da versão atual ou também do histórico (reescrever histórico exige confirmação explícita).
4. **Decisões do M6.1** (perguntadas, sem resposta ainda):
   - Entropia do TLS: gerador KIRK por um módulo kernel pequeno carregado pelo gerenciador via KUBridge do ARK (`kuKernelLoadModule`, `third_party/ark4/common/include/kubridge.h:48`) — **recomendado**; ou só fontes de modo usuário.
   - Certificados: o CI (que tem internet) busca a cadeia atual de `retroachievements.org`; o pacote embute as raízes e aceita um `cacert.pem` no cartão para atualizar.

## Plano do M6 (aguardando as decisões acima)

- **M6.1 Conexão:** `sceUtilityNetconf` para escolher o Wi-Fi, mbedTLS 3.6 (`third_party/mbedtls`) compilado para o EBOOT, TLS 1.2 com verificação, NTP se o ano estiver errado, tela "Testar conexão" com tempo do handshake e memória.
- **M6.2 Conta e conjuntos:** login pelo OSK, token cifrado (AES-GCM) com chave derivada do OpenPSID (`sceOpenPSIDGetOpenPSID`, pspsdk `src/openpsid/pspopenpsid.h:24`); Web API Key na mesma cifra; download de conjuntos e ícones pelo `rc_api_*`.
- **M6.3 Envio e amigos:** envio com as regras de `tools/pc_sync/sync.py`; amigos por `getfriendlist` (só token, `third_party/rcheevos/src/rapi/rc_api_user.c`); comparação por jogo exige a Web API Key.

## Ambiente desta sandbox (para quem continuar aqui)

- Docker não funciona e o pspdev pré-compilado exige glibc 2.38: o build PSP só roda no CI (job `psp`).
- Sem acesso ao site do RA: testes de rede usam o servidor falso de `tests/test_pc_sync.py`.
- Referências somente leitura: `tools/fetch_refs.sh` (pspsdk, ARK-4, rcheevos) e `refs/PSP-HUD`, `refs/ppsspp` (sparse).
- Host: `cmake -S . -B build-host -DNTROPHY_SANITIZE=OFF && cmake --build build-host && ctest --test-dir build-host` (19 testes). Os sanitizers rodam no CI.
