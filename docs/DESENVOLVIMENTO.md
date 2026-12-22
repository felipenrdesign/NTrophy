# Desenvolvimento

Especificação: [ESPECIFICACAO.md](ESPECIFICACAO.md). Decisões: [DECISOES.md](DECISOES.md). Formatos de arquivo: [FORMATOS.md](FORMATOS.md). Estado atual e pendências: [ESTADO.md](ESTADO.md). Regras para quem contribui (inclusive agentes): [../CLAUDE.md](../CLAUDE.md).

## Estrutura

```text
core/          C11 portável: formatos, journal, fila, popup, tiers, interface
third_party/   rcheevos, mbedtls, stb, ARK-4 (submódulos fixados)
plugin/        PRX de kernel
manager/       EBOOT.PBP (gerenciador)
tools/         pc_sync (sincronização pelo PC), conversor, geradores, fetch_refs.sh
tests/         testes de host (CTest + ASan/UBSan) e fuzzing
assets/        fontes e imagens do EBOOT
docs/          especificação, decisões, roteiros de teste, tutorial
```

## Build

```bash
git clone --recurse-submodules https://github.com/felipenrdesign/PSPTrophy.git

# host: build e testes
cmake -S . -B build-host -DNTROPHY_HOST=ON
cmake --build build-host && ctest --test-dir build-host --output-on-failure

# psp: com Docker
docker build -t ntrophy-build .
docker run --rm -v "$PWD":/src -w /src ntrophy-build \
  sh -c "psp-cmake -S . -B build-psp && cmake --build build-psp"
```

O build PSP gera `build-psp/out/` no layout da raiz do Memory Stick. O CI publica o mesmo conteúdo como artefato `ntrophy-psp-<commit>` em cada push, e os executáveis do `pc_sync` como `ntrophy-sync-<sistema>-<commit>`.

## Publicar uma versão

1. Ajuste `core/include/nt/nt_version.h`, `project(... VERSION ...)` no `CMakeLists.txt`, `VERSION` em `manager/CMakeLists.txt` e `tools/pc_sync/raapi.py`, e `docs/NOTAS_DA_VERSAO.md`.
2. Crie e envie a tag: `git tag v0.9.0-beta && git push origin v0.9.0-beta`.
3. O job `release` do CI monta os pacotes e publica a release. Tag com hífen vira pré-lançamento.

## Testes no hardware

Roteiros em `docs/TESTE_M0.md` a `docs/TESTE_M5.md`.
