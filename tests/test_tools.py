#!/usr/bin/env python3
"""Testes das ferramentas Python (rodam no ctest se houver python3)."""
import io
import json
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stdout

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "tools"))
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "fuzz"))

import ntdump  # noqa: E402
import ra_json_to_set as conv  # noqa: E402

SAMPLE = {
    "ID": 3195, "Title": "Jogo\tde Teste", "ConsoleID": 41,
    "Achievements": {
        "11": {"ID": 11, "Title": "Segunda", "Description": "linha\nquebrada", "Points": 10,
               "BadgeName": "222", "DisplayOrder": 2, "MemAddr": "0xH000200=1", "Flags": 3},
        "10": {"ID": 10, "Title": "Primeira", "Description": "D", "Points": 5,
               "BadgeName": "111", "DisplayOrder": 1, "MemAddr": "0xH000100=5", "Flags": 3},
        "12": {"ID": 12, "Title": "Nao oficial", "Description": "D", "Points": 5,
               "BadgeName": "333", "DisplayOrder": 3, "MemAddr": "0xH000300=1", "Flags": 5},
        "13": {"ID": 13, "Title": "Sem memaddr", "Description": "D", "Points": 5,
               "BadgeName": "444", "DisplayOrder": 4, "Flags": 3},
    },
}


class ConvertTest(unittest.TestCase):
    def test_convert(self):
        game_id, text, count = conv.convert(SAMPLE)
        self.assertEqual(game_id, 3195)
        self.assertEqual(count, 2)
        lines = text.splitlines()
        self.assertEqual(lines[0], "V\t1")
        self.assertEqual(lines[1], "G\t3195\tJogo de Teste\t-\t1")
        self.assertEqual(lines[2], "A\t10\t5\tPrimeira\tD\t111\t0xH000100=5")
        self.assertEqual(lines[3], "A\t11\t10\tSegunda\tlinha quebrada\t222\t0xH000200=1")
        for line in lines:
            self.assertEqual(len(line.split("\t")), {"V": 2, "G": 5, "A": 7}[line[0]])

    def test_badge_path(self):
        data = json.loads(json.dumps(SAMPLE))
        data["Achievements"]["10"]["BadgeName"] = "../../SEPLUGINS/x"
        _, text, _ = conv.convert(data)
        self.assertIn("\t00000\t0xH000100=5", text)
        self.assertNotIn("..", text)

    def test_ra_warning_dropped(self):
        # O servidor do RA injeta esta conquista quando não reconhece o emulador.
        data = json.loads(json.dumps(SAMPLE))
        data["Achievements"]["w"] = {"ID": 101000001, "Title": "Warning: Unknown Emulator",
                                     "Description": "x", "Points": 0, "Flags": 3,
                                     "BadgeName": "00000", "MemAddr": "1=1"}
        _, text, count = conv.convert(data)
        self.assertEqual(count, 2)
        self.assertNotIn("101000001", text)

    def test_wrong_console(self):
        with self.assertRaises(ValueError):
            conv.convert(dict(SAMPLE, ConsoleID=7))

    def test_index(self):
        text = conv.update_index("", "ULUS10160", 3195, "3195.set")
        self.assertEqual(text, "V\t1\nI\tULUS10160\t3195\t3195.set\n")
        text = conv.update_index(text + "I\tULES00557\t3195\t3195.set\n", "ULUS10160", 3195, "3195.set")
        self.assertEqual(text.count("ULUS10160"), 1)
        self.assertIn("ULES00557", text)
        self.assertEqual(conv.normalize_serial("ulus-10160"), "ULUS10160")

    def test_main_writes_files(self):
        with tempfile.TemporaryDirectory() as d:
            src = os.path.join(d, "g.json")
            with open(src, "w", encoding="utf-8") as f:
                json.dump(SAMPLE, f)
            with redirect_stdout(io.StringIO()):
                self.assertEqual(conv.main([src, "--serial", "ULUS-10160", "--out", d]), 0)
            base = os.path.join(d, "PSP", "COMMON", "NTROPHY")
            self.assertTrue(os.path.exists(os.path.join(base, "sets", "3195.set")))
            with open(os.path.join(base, "index.dat"), encoding="utf-8") as f:
                self.assertIn("I\tULUS10160\t3195\t3195.set", f.read())


class DumpTest(unittest.TestCase):
    def test_dump_seeds(self):
        here = os.path.join(os.path.dirname(__file__), "fuzz")
        out = io.StringIO()
        with redirect_stdout(out):
            ntdump.main([os.path.join(here, "corpus_journal", "cheats.bin"),
                         os.path.join(here, "corpus_trophy", "tres.bin")])
        text = out.getvalue()
        self.assertIn("CHEATS", text)
        self.assertIn("3 registros, CRC do corpo ok", text)
        self.assertNotIn("INVALIDO", text)


if __name__ == "__main__":
    unittest.main()
