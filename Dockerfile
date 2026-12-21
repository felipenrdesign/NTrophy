# Ambiente de build para PSP, igual ao job "psp" do CI.
#
#   docker build -t ntrophy-build .
#   docker run --rm -v "$PWD":/src -w /src ntrophy-build \
#     sh -c "psp-cmake -S . -B build-psp && cmake --build build-psp"
#
# Saída: build-psp/out/seplugins/ntrophy.prx e build-psp/out/PSP/GAME/NTrophy/EBOOT.PBP
FROM pspdev/pspdev:latest

RUN if command -v apk >/dev/null; then apk add --no-cache git cmake make python3; fi

WORKDIR /src
