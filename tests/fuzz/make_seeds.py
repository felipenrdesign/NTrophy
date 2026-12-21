#!/usr/bin/env python3
"""Gera sementes válidas para os alvos do libFuzzer (formatos em docs/FORMATOS.md)."""
import os
import struct
import zlib

here = os.path.dirname(os.path.abspath(__file__))


def record(game, ach, rtc, sess, pts, tier, flags):
    body = struct.pack("<IIQIHBB", game, ach, rtc, sess, pts, tier, flags)
    return body + struct.pack("<I", zlib.crc32(body))


def trophy_file(recs):
    body = b"".join(record(*r) for r in recs)
    return b"NTRP" + struct.pack("<HHII", 1, 0, len(recs), zlib.crc32(body)) + body


def entry(etype, payload):
    head = struct.pack("<HBBH", 0x4A4E, 1, etype, len(payload))
    return head + payload + struct.pack("<I", zlib.crc32(head + payload))


def session(sid, game, rtc, mono, flags):
    return entry(1, struct.pack("<IIQQI", sid, game, rtc, mono, flags))


def trophy(game, ach, rtc, sess, pts, tier, flags, mono):
    return entry(2, struct.pack("<IIQIHBBQ", game, ach, rtc, sess, pts, tier, flags, mono))


seeds_t = {
    "vazio.bin": trophy_file([]),
    "tres.bin": trophy_file([(100, 1, 1700000000, 7, 5, 0, 0),
                             (100, 2, 1700000060, 7, 10, 1, 1),
                             (200, 0, 1700000120, 8, 0, 3, 8)]),
}
seeds_j = {
    "sessao_e_trofeus.bin": session(7, 100, 1700000000, 1000000, 0)
    + trophy(100, 1, 1700000010, 7, 5, 0, 0, 11000000)
    + trophy(100, 2, 1700086400, 7, 10, 1, 0, 12000000),
    "cheats.bin": session(9, 300, 1700000000, 5, 1) + trophy(300, 4, 1700000001, 9, 25, 2, 0, 1000005),
}
for d, seeds in (("corpus_trophy", seeds_t), ("corpus_journal", seeds_j)):
    for name, data in seeds.items():
        with open(os.path.join(here, d, name), "wb") as f:
            f.write(data)
print("sementes geradas")
