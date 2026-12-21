# PSPTrophy (NTrophy)

Sistema de troféus para PSP com ARK que usa as conquistas do RetroAchievements, funciona offline e sincroniza depois. A especificação completa está em [docs/ESPECIFICACAO.md](docs/ESPECIFICACAO.md).

**Estado:** marco M0 (fundação). O plugin e o gerenciador compilam e só provam que carregam. Ainda não há popup, detecção nem sincronização.

O projeto não é afiliado ao RetroAchievements nem à Sony.

## Estrutura

```text
core/          C11 portável: formatos, journal, fila, popup, tiers
third_party/   rcheevos, mbedtls, stb, ARK-4 (submódulos fixados)
plugin/        PRX de kernel
manager/       EBOOT.PBP
tools/         sync de PC, geradores, fetch_refs.sh
tests/         testes de host (CTest + ASan/UBSan)
assets/        fonte, ícones, PARAM.SFO
docs/          especificação, decisões, roteiros de teste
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

O build PSP gera `build-psp/out/` no layout da raiz do Memory Stick. O CI do GitHub publica o mesmo conteúdo como artefato `ntrophy-psp-<commit>` em cada push.

## Testar no PSP

Siga [docs/TESTE_M0.md](docs/TESTE_M0.md).
