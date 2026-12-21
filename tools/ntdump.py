#!/usr/bin/env python3
"""Mostra o conteúdo de journal.bin ou TROPHY.BIN do NTrophy, para diagnóstico.

Uso: python3 ntdump.py journal.bin [TROPHY.BIN ...]
Formatos em docs/FORMATOS.md.
"""
import datetime
import struct
import sys
import zlib

TIERS = ["bronze", "prata", "ouro", "platina"]


def when(rtc):
    try:
        return datetime.datetime.utcfromtimestamp(rtc).strftime("%Y-%m-%d %H:%M:%S")
    except (OverflowError, OSError, ValueError):
        return str(rtc)


def flags_text(flags):
    names = ["sincronizado", "assistido", "rejeitado", "relogio suspeito"]
    return ",".join(n for i, n in enumerate(names) if flags & (1 << i)) or "-"


def dump_trophy(data):
    if len(data) < 16 or data[:4] != b"NTRP":
        return False
    ver, flags, count, crc = struct.unpack_from("<HHII", data, 4)
    body = data[16:]
    ok = len(data) == 16 + 28 * count and zlib.crc32(body) == crc
    print(f"TROPHY.BIN versao {ver}, {count} registros, CRC do corpo {'ok' if ok else 'INVALIDO'}")
    for i in range(len(body) // 28):
        r = body[i * 28:(i + 1) * 28]
        g, a, rtc, sess, pts, tier, fl, rcrc = struct.unpack("<IIQIHBBI", r)
        mark = "" if zlib.crc32(r[:24]) == rcrc else "  CRC INVALIDO"
        print(f"  jogo {g} conquista {a} {TIERS[tier] if tier < 4 else tier} {pts} pts "
              f"{when(rtc)} sessao {sess:08x} {flags_text(fl)}{mark}")
    return True


def dump_journal(data):
    i, bad = 0, 0
    print("journal.bin")
    while i + 10 <= len(data):
        marker, ver, etype, plen = struct.unpack_from("<HBBH", data, i)
        total = 6 + plen + 4
        if marker != 0x4A4E or i + total > len(data) \
                or zlib.crc32(data[i:i + 6 + plen]) != struct.unpack_from("<I", data, i + 6 + plen)[0]:
            i += 1
            bad += 1
            continue
        p = data[i + 6:i + 6 + plen]
        if etype == 1 and plen == 28:
            sid, g, rtc, mono, fl = struct.unpack("<IIQQI", p)
            print(f"  sessao {sid:08x} jogo {g} {when(rtc)} mono {mono / 1e6:.1f} s"
                  f"{' CHEATS' if fl & 1 else ''}")
        elif etype == 2 and plen == 32:
            g, a, rtc, sid, pts, tier, fl, mono = struct.unpack("<IIQIHBBQ", p)
            tag = " (teste)" if g == 0 else ""
            print(f"  trofeu jogo {g} conquista {a} {TIERS[tier] if tier < 4 else tier} {pts} pts "
                  f"{when(rtc)} sessao {sid:08x} mono {mono / 1e6:.1f} s {flags_text(fl)}{tag}")
        else:
            print(f"  entrada desconhecida: versao {ver} tipo {etype}")
        i += total
    if bad or i < len(data):
        print(f"  {bad + (len(data) - i)} bytes ignorados (entrada truncada ou corrompida)")


def main(paths):
    for path in paths:
        with open(path, "rb") as f:
            data = f.read()
        if not dump_trophy(data):
            dump_journal(data)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
