#!/usr/bin/env python3
"""O gerenciador (core/src/nt_ra.c, pelo rcheevos) gera os mesmos arquivos que o pc_sync.

Uso: test_ra.py <nt_ra_cli>

Para cada resposta de exemplo do RA: o .set do C é igual, byte a byte, ao de
tools/ra_json_to_set.convert (com o hash na linha G, como sync.write_set), o
hashes.dat é igual ao de sync.write_hashes, e o ícone 36x36 é igual ao de
pngsmall.resize.
"""
import json
import os
import random
import re
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools", "pc_sync"))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))
import pngsmall  # noqa: E402
import ra_json_to_set  # noqa: E402
import sync  # noqa: E402

CLI = None


def ach(i, **kw):
    a = {"ID": i, "Title": f"Conquista {i}", "Description": "Faça algo", "Points": 5, "MemAddr": f"0xH{i:06x}=1",
         "Author": "x", "BadgeName": f"{10000 + i}", "Created": 1700000000, "Modified": 1700000000, "Flags": 3}
    a.update(kw)
    return a


def patch(achs, **kw):
    p = {"ID": 3195, "Title": "Jogo de Teste", "ConsoleID": 41, "ImageIcon": "/Images/012345.png",
         "Achievements": achs, "Leaderboards": []}
    p.update(kw)
    return p


CASES = [
    patch([ach(3), ach(1), ach(2, Points=25)]),
    # Texto com TAB, quebras, controle, espaços nas pontas, acentos e escapes \\u.
    patch([ach(5, Title="  Primeira\tVitória \r\n\x01 ", Description="linha\n\n\tquebrada\x07\x7f")]),
    patch([ach(7, Title="Emoji \U0001F3C6 e \"aspas\" e \\barra", Description="ç ã é")]),
    # Filtros: não oficial, sem MemAddr, aviso do RA, badge perigoso, badge vazio.
    patch([ach(1), ach(2, Flags=5), ach(3, MemAddr="  "), ach(101000001, Points=0),
           ach(4, BadgeName="../../SEPLUGINS/x"), ach(5, BadgeName=""), ach(6, BadgeName="1234567890123456"),
           ach(8, BadgeName="10001")]),
    patch([ach(1)], Title="  \\t "),            # título vazio vira "Jogo <id>"
    patch([ach(1)], ImageIcon="/Images/../x.png"),
    patch([ach(i, Points=random.Random(i).choice([0, 1, 5, 10, 25, 50, 100])) for i in range(200, 0, -1)]),
]


def run(*args, data=None):
    p = subprocess.run([CLI] + list(args), capture_output=True, input=data)
    return p.returncode, p.stdout, p.stderr.decode()


class RaTest(unittest.TestCase):
    def write(self, obj):
        f = tempfile.NamedTemporaryFile("w", suffix=".json", delete=False, encoding="utf-8")
        f.write(obj if isinstance(obj, str) else json.dumps(obj, ensure_ascii=False))
        f.close()
        self.addCleanup(os.remove, f.name)
        return f.name

    def test_set_same_as_pc_sync(self):
        for case in CASES:
            for ascii_only in (False, True):   # UTF-8 direto e escapes \\uXXXX (inclusive pares)
                raw = json.dumps({"Success": True, "PatchData": case}, ensure_ascii=ascii_only)
                self.check_case(self.write(raw), json.loads(raw)["PatchData"])

    def check_case(self, path, data):
        for h in ("", "0123456789abcdef0123456789abcdef"):
            code, out, err = run("set", path, *([h] if h else []))
            try:
                game_id, text, count = ra_json_to_set.convert(data)
            except ValueError as e:
                self.assertEqual(code, 1, (str(e), out))
                continue
            if h:
                lines = text.split("\n")
                g = lines[1].split("\t")
                g[3] = h
                lines[1] = "\t".join(g)
                text = "\n".join(lines)
            self.assertEqual(code, 0, err)
            self.assertEqual(out.decode("utf-8"), text)
            badges = sorted({l.split("\t")[5] for l in text.splitlines() if l.startswith("A\t")})
            self.assertEqual([l[2:] for l in err.splitlines() if l.startswith("B ")], badges)
            image = [l[2:] for l in err.splitlines() if l.startswith("I ")][0]
            icon = data.get("ImageIcon", "")
            self.assertEqual(image, icon[len("/Images/"):-4] if re.fullmatch(r"/Images/[0-9]{1,10}\.png", icon) else "")

    def test_set_errors(self):
        code, _, err = run("set", self.write({"Success": False, "Error": "Unknown game", "Code": "not_found"}))
        self.assertEqual(code, 1)
        self.assertIn("Unknown game", err)
        code, _, err = run("set", self.write({"Success": True, "PatchData": patch([ach(1)], ConsoleID=7)}))
        self.assertIn("outro console", err)
        code, _, err = run("set", self.write({"Success": True, "PatchData": patch([ach(1, Flags=5)])}))
        self.assertIn("nenhuma conquista", err)
        code, _, _ = run("set", self.write("{nem json"))
        self.assertEqual(code, 1)

    def test_hashes_same_as_pc_sync(self):
        md5 = {"0123456789ABCDEF0123456789ABCDEF": 10, "ffffffffffffffffffffffffffffffff": 3,
               "00000000000000000000000000000000": 0, "xyz": 4, "0123456789abcdef0123456789abcdeg": 5,
               "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa": 7}
        code, out, err = run("hashes", self.write({"Success": True, "MD5List": md5}))
        self.assertEqual(code, 0, err)
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "PSP"))
            from ntfiles import Stick
            st = Stick(d)
            sync.write_hashes(st, {str(h).lower(): int(g) for h, g in md5.items() if int(g) > 0})
            with open(os.path.join(st.common, "hashes.dat"), "rb") as f:
                self.assertEqual(out, f.read())

    def test_login(self):
        code, out, _ = run("login", self.write({"Success": True, "User": "Felipe", "Token": "tok123", "Score": 1,
                                                "SoftcoreScore": 0, "Messages": 0}))
        self.assertEqual((code, out), (0, b"Felipe\ttok123"))
        code, _, err = run("login", self.write({"Success": False, "Error": "Invalid user/password combination.",
                                                "Code": "invalid_credentials"}), "401")
        self.assertEqual(code, 1)
        self.assertIn("Invalid user/password", err)

    def test_forms(self):
        self.assertEqual(run("form", "login", "a b", "s&n=ha")[1], b"r=login2&u=a+b&p=s%26n%3dha")
        self.assertEqual(run("form", "patch", "u", "tok", "3195")[1], b"r=patch&u=u&t=tok&g=3195")
        self.assertEqual(run("form", "hashlib")[1], b"r=hashlibrary&c=41")

    def test_icon_same_as_pc_sync(self):
        rnd = random.Random(7)
        for w, h in ((64, 64), (36, 36), (96, 80), (5, 7), (1, 1)):
            rgba = bytes(rnd.choice([0, 255, rnd.randrange(256)]) for _ in range(w * h * 4))
            with tempfile.NamedTemporaryFile(delete=False) as f:
                f.write(rgba)
            self.addCleanup(os.remove, f.name)
            code, out, err = run("icon", str(w), str(h), f.name)
            self.assertEqual(code, 0, err)
            self.assertEqual(out, pngsmall.resize(w, h, rgba), (w, h))


if __name__ == "__main__":
    CLI = sys.argv[1]
    unittest.main(argv=sys.argv[:1])
