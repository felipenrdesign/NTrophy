# Estado do projeto (para retomar numa nova sessão)

Atualizado em 22/12/2026 (segunda sessão). Leia isto, depois `CLAUDE.md`, `docs/ESPECIFICACAO.md` e `docs/DECISOES.md` (D-001 a D-036).

## Branches e PRs

M0 a M5, o plugin completo e o `pc_sync` no navegador estão no `main` (PRs #1 a #7). A preparação do lançamento está na branch `lancamento-v0.9` (README para usuários, `docs/INSTALAR.md`, release automática por tag, versão 0.9.0).

- **M6 Sync no PSP:** branch `m6-wifi`. M6.1 (conexão segura, D-043) e M6.2 (login e conjuntos pelo Wi-Fi, D-044) prontas para teste no PSP (`docs/TESTE_M6.md`).

## Último pacote do CI

Releases: tag `v*` no `main` (docs/DESENVOLVIMENTO.md, "Publicar uma versão").

## Pendências com o usuário

1. **Teste do M3:** desbloqueio real no Midnight Club L.A. Remix (ULUS10383) com o pacote acima, e a linha de 60 s com o custo sem preempção.
2. **Teste da M6.1 e da M6.2** no PSP-3000: `docs/TESTE_M6.md`.
3. **Teste do executável** do `pc_sync` no Windows (e, se puder, Linux ou macOS).

## Plano do M6

Em `docs/PLANO_M6.md`.

## Ambiente desta sandbox (para quem continuar aqui)

- Docker não funciona e o pspdev pré-compilado exige glibc 2.38: o build PSP só roda no CI (job `psp`).
- Sem acesso ao site do RA: testes de rede usam o servidor falso de `tests/test_pc_sync.py`.
- Referências somente leitura: `tools/fetch_refs.sh` (pspsdk, ARK-4, rcheevos) e `refs/PSP-HUD`, `refs/ppsspp` (sparse).
- Host: `cmake -S . -B build-host -DNTROPHY_SANITIZE=OFF && cmake --build build-host && ctest --test-dir build-host` (19 testes). Os sanitizers rodam no CI.
