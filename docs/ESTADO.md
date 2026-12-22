# Estado do projeto (para retomar numa nova sessão)

Atualizado em 22/12/2026 (segunda sessão). Leia isto, depois `CLAUDE.md`, `docs/ESPECIFICACAO.md` e `docs/DECISOES.md` (D-001 a D-036).

## Branches e PRs

| Marco | Branch | PR | Situação |
| --- | --- | --- | --- |
| M0 Fundação | `m0-fundacao` | #1 | No `main`. Testado no PSP-3000, ARK 5.2.2. |
| M1 Popup | `m1-popup` | #2 | No `main`. Desenho pela CPU (modo automático); limitações em D-027. |
| M2 Dados | `m2-dados` | #3 | No `main`. Falta o teste de reset forçado no hardware (roteiro em `docs/TESTE_M3.md`, passo 5). |
| M3 Detecção | `m3-deteccao` | #4 (base `main`) | Aberto. No PSP: conjunto carregado, heap na partição 9 (D-037), popup e journal ok. **Falta um desbloqueio real** (o único foi o aviso do RA, agora ignorado, D-038) e a medição sem preempção. |
| M4 Gerenciador | `m4-gerenciador` | #5 (base `m3-deteccao`) | Aberto. Testado no PSP: nomes e velocidade ok (D-032, D-033). |
| M5 Sync por PC | `m5-sync-pc` | #6 (base `m4-gerenciador`) | Aberto. Login, catálogo (372 conjuntos) e `jogos` funcionaram contra o RA real. Envio não testado de propósito: espera a aprovação do RA. |
| M6 Sync no PSP | `m6-sync-psp` | — (base `m5-sync-pc`) | Planejamento em `docs/PLANO_M6.md`, aguardando duas decisões. |

Os PRs estão encadeados: juntar na ordem #4, #5, #6.

## Último pacote do CI

Workflow `build`, run 50987559003 (commit `0c070a0`, branch `m5-sync-pc`), artefato `ntrophy-psp-0c070a0…`.

## Pendências com o usuário

1. **Teste do M3:** desbloqueio real no Midnight Club L.A. Remix (ULUS10383) com o pacote acima, e a linha de 60 s com o custo sem preempção.
2. **Print público** com o usuário do RA (`docs/relatos/2026-12-22_inicio_sem_nomes.bmp`): tirar só da versão atual ou também do histórico.
3. **Decisões do M6** (entropia e certificados): `docs/PLANO_M6.md`.
4. **Limite de 128 KB do `.set` no plugin:** cerca de 40 dos 372 conjuntos do catálogo passam disso (até 761 KB) e ficariam dormentes.

## Plano do M6

Em `docs/PLANO_M6.md`.

## Ambiente desta sandbox (para quem continuar aqui)

- Docker não funciona e o pspdev pré-compilado exige glibc 2.38: o build PSP só roda no CI (job `psp`).
- Sem acesso ao site do RA: testes de rede usam o servidor falso de `tests/test_pc_sync.py`.
- Referências somente leitura: `tools/fetch_refs.sh` (pspsdk, ARK-4, rcheevos) e `refs/PSP-HUD`, `refs/ppsspp` (sparse).
- Host: `cmake -S . -B build-host -DNTROPHY_SANITIZE=OFF && cmake --build build-host && ctest --test-dir build-host` (19 testes). Os sanitizers rodam no CI.
