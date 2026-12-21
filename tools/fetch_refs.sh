#!/bin/sh
# Clona em refs/ as referências somente leitura citadas no CLAUDE.md
# (ESPECIFICACAO.md, seção 16, "Preparação"). refs/ fica fora do git.
#
# O ARK-4 e o rcheevos já estão fixados em third_party/; aqui entram também o
# pspsdk e os exemplos, que não são dependências de build.
set -eu

cd "$(dirname "$0")/.."
mkdir -p refs

clone() {
    name=$1
    url=$2
    if [ -d "refs/$name/.git" ]; then
        echo "refs/$name já existe; atualizando"
        git -C "refs/$name" pull --ff-only --quiet
    else
        git clone --depth 1 --quiet "$url" "refs/$name"
    fi
    echo "refs/$name @ $(git -C "refs/$name" rev-parse --short HEAD)"
}

clone pspsdk   https://github.com/pspdev/pspsdk.git
clone ARK-4    https://github.com/PSP-Archive/ARK-4.git
clone rcheevos https://github.com/RetroAchievements/rcheevos.git
