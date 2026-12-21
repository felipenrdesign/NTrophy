# NTrophy: regras do projeto
- Ao retomar, leia primeiro docs/ESTADO.md (onde paramos, PRs abertos e pendências).
- Leia docs/ESPECIFICACAO.md antes de qualquer tarefa. Trabalhe em um marco por vez.
- Nunca invente função, NID ou struct do PSP. Confira em refs/ (pspsdk, ARK-4, rcheevos)
  e cite arquivo e linha. Se não achar, diga e pergunte.
- core/ é C11 portável: nenhum include do pspsdk. A plataforma entra só por nt_platform_t.
- Sem malloc no caminho de cada frame. O plugin nunca escreve na RAM do jogo.
- Todo formato de arquivo tem versão, CRC e teste de corrupção.
- Compile (host e psp) e rode ctest antes de dizer que terminou. Mostre a saída.
- O que só dá para validar no hardware sai com log e roteiro de teste para eu executar,
  sem afirmar que funciona.
- Commits pequenos, mensagem em português, um assunto por commit.
- Em dúvida de design, proponha 2 opções com prós e contras antes de codar.

## Comandos

```bash
# referências somente leitura (uma vez)
tools/fetch_refs.sh

# host: build e testes (ASan + UBSan por padrão)
cmake -S . -B build-host -DNTROPHY_HOST=ON
cmake --build build-host && ctest --test-dir build-host --output-on-failure

# psp: via Docker (ou o job "psp" do CI)
docker build -t ntrophy-build .
docker run --rm -v "$PWD":/src -w /src ntrophy-build \
  sh -c "psp-cmake -S . -B build-psp && cmake --build build-psp"
```

Saída do build PSP em `build-psp/out/`, no layout da raiz do Memory Stick.

## Onde fica cada coisa

- `core/include/nt/`: API pública do núcleo. `nt_platform.h` é a fronteira com a plataforma.
- `plugin/`: PRX de kernel. Cada função do SDK usada tem referência no comentário do topo.
- `manager/`: EBOOT.PBP em modo usuário.
- `tests/`: um executável por assunto, registrado em `tests/CMakeLists.txt`.
- `third_party/`: submódulos fixados (versões em docs/DECISOES.md).
- `docs/DECISOES.md`: registrar cada decisão e o motivo.
