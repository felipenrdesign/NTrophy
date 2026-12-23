#!/usr/bin/env python3
"""Converte o JSON da API do RetroAchievements para .set e index.dat do NTrophy.

Entrada: a resposta de API_GetGameExtended (Web API do RA), salva num arquivo:
  https://retroachievements.org/API/API_GetGameExtended.php?i=<id do jogo>&y=<sua chave>

Uso:
  python3 ra_json_to_set.py jogo.json --serial ULUS10160 --out <raiz do Memory Stick>

Gera <out>/PSP/COMMON/NTROPHY/sets/<id>.set e acrescenta a linha do jogo ao
<out>/PSP/COMMON/NTROPHY/index.dat. Só entram conquistas oficiais (Flags 3).
Os dados são do RA e ficam só no seu Memory Stick (ESPECIFICACAO.md, seção 12).
Formato em docs/FORMATOS.md.
"""
import argparse
import json
import os
import re
import sys

CORE_FLAGS = 3


def clean(text):
    """Tira TAB, quebras de linha e caracteres de controle, que quebrariam o TSV."""
    text = "" if text is None else str(text)
    text = re.sub(r"[\t\r\n]+", " ", text)
    text = "".join(ch for ch in text if ch >= " ")
    return text.strip(" ")   # só espaço ASCII, como o gerenciador em C (D-044)


def safe_badge(name):
    """Badge vira nome de arquivo (icons/<badge>.raw): só [A-Za-z0-9_-], até 15 caracteres."""
    name = clean(name)
    if re.fullmatch(r"[A-Za-z0-9_-]{1,15}", name):
        return name
    return "00000"


def normalize_serial(serial):
    return re.sub(r"[-\s]", "", serial).upper()


# Aviso de emulador que o servidor do RA injeta (rcheevos src/rc_client.c:25).
RA_WARNING_ID = 101000001


def convert(data):
    """Retorna (game_id, texto do .set, quantidade de conquistas)."""
    game_id = int(data.get("ID") or data.get("GameID") or 0)
    if game_id <= 0:
        raise ValueError("JSON sem ID do jogo")
    console = int(data.get("ConsoleID") or 0)
    if console and console != 41:
        raise ValueError(f"jogo do console {console}, não do PSP (41)")
    achievements = data.get("Achievements") or {}
    if isinstance(achievements, dict):
        achievements = list(achievements.values())

    rows = []
    for a in achievements:
        flags = int(a.get("Flags") or CORE_FLAGS)
        memaddr = clean(a.get("MemAddr"))
        if flags != CORE_FLAGS or not memaddr or int(a.get("ID") or 0) == RA_WARNING_ID:
            continue
        rows.append((int(a.get("DisplayOrder") or 0), int(a["ID"]), int(a.get("Points") or 0),
                     clean(a.get("Title")), clean(a.get("Description")),
                     safe_badge(a.get("BadgeName")), memaddr))
    if not rows:
        raise ValueError("nenhuma conquista oficial com MemAddr no JSON")
    rows.sort()

    lines = ["V\t1",
             "\t".join(["G", str(game_id), clean(data.get("Title")) or f"Jogo {game_id}", "-", "1"])]
    for _, ach_id, points, title, desc, badge, memaddr in rows:
        lines.append("\t".join(["A", str(ach_id), str(points), title, desc, badge, memaddr]))
    return game_id, "\n".join(lines) + "\n", len(rows)


def update_index(text, serial, game_id, set_file):
    """Acrescenta ou troca a linha do serial no index.dat."""
    out = []
    for line in text.splitlines():
        parts = line.split("\t")
        if parts and parts[0] == "I" and len(parts) >= 2 and normalize_serial(parts[1]) == serial:
            continue
        if line.strip():
            out.append(line)
    if not out or out[0] != "V\t1":
        out = ["V\t1"] + [line for line in out if line != "V\t1"]
    out.append("\t".join(["I", serial, str(game_id), set_file]))
    return "\n".join(out) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("json", help="arquivo salvo da API_GetGameExtended")
    ap.add_argument("--serial", required=True, help="serial do jogo, como aparece no ntrophy.log")
    ap.add_argument("--out", required=True, help="raiz do Memory Stick (ou uma pasta de teste)")
    args = ap.parse_args(argv)

    with open(args.json, encoding="utf-8") as f:
        data = json.load(f)
    game_id, set_text, count = convert(data)
    serial = normalize_serial(args.serial)

    base = os.path.join(args.out, "PSP", "COMMON", "NTROPHY")
    os.makedirs(os.path.join(base, "sets"), exist_ok=True)
    set_file = f"{game_id}.set"
    with open(os.path.join(base, "sets", set_file), "w", encoding="utf-8", newline="\n") as f:
        f.write(set_text)
    index_path = os.path.join(base, "index.dat")
    old = ""
    if os.path.exists(index_path):
        with open(index_path, encoding="utf-8") as f:
            old = f.read()
    with open(index_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(update_index(old, serial, game_id, set_file))
    print(f"{count} conquistas de {game_id} gravadas em {set_file}; {serial} no index.dat")
    return 0


if __name__ == "__main__":
    sys.exit(main())
