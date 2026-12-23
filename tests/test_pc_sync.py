#!/usr/bin/env python3
"""Testes do tools/pc_sync (M5).

Uso: test_pc_sync.py <rc_hash_cli> <nt_merge_cli>
  - hash do RA conferido contra o rhash do próprio rcheevos (ISO, CSO e PBP);
  - incorporação do journal conferida byte a byte contra nt_merge_journal (C);
  - sincronização completa contra um servidor falso do RA em localhost.
"""
import hashlib
import http.server
import io
import json
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.parse
import zlib
from contextlib import redirect_stdout

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "tools", "pc_sync"))
sys.path.insert(0, os.path.join(HERE, "..", "tools"))

import ntfiles  # noqa: E402
import pngsmall  # noqa: E402
import pspgame  # noqa: E402
import raapi  # noqa: E402
import credentials  # noqa: E402
import sync  # noqa: E402

RC_HASH_CLI = NT_MERGE_CLI = None


def read(path):
    with open(path, "rb") as f:
        return f.read()

# ---------------------------------------------------------------- ISO falso


def sfo(entries):
    """PARAM.SFO com textos."""
    keys = b"".join(k.encode() + b"\0" for k, _ in entries)
    key_off = 20 + 16 * len(entries)
    data_off = (key_off + len(keys) + 3) & ~3
    index, values, kp, dp = b"", b"", 0, 0
    for k, v in entries:
        raw = v.encode() + b"\0"
        size = (len(raw) + 3) & ~3
        index += struct.pack("<HHIII", kp, 0x0204, len(raw), size, dp)
        values += raw + b"\0" * (size - len(raw))
        kp += len(k) + 1
        dp += size
    head = b"\0PSF" + struct.pack("<IIII", 0x101, key_off, data_off, len(entries))
    out = head + index + keys
    return out + b"\0" * (data_off - len(out)) + values


def dir_record(name, lba, size, is_dir):
    n = name.encode()
    rec_len = 33 + len(n) + (1 - len(n) % 2)
    r = bytearray(rec_len)
    r[0] = rec_len
    struct.pack_into("<I", r, 2, lba)
    struct.pack_into(">I", r, 6, lba)
    struct.pack_into("<I", r, 10, size)
    struct.pack_into(">I", r, 14, size)
    r[25] = 2 if is_dir else 0
    r[32] = len(n)
    r[33:33 + len(n)] = n
    return bytes(r)


def pack_dir(records):
    """Registros em setores de 2048 bytes, sem atravessar o limite (ISO 9660)."""
    sectors, cur = [], b""
    for r in records:
        if len(cur) + len(r) > 2048:
            sectors.append(cur + b"\0" * (2048 - len(cur)))
            cur = b""
        cur += r
    sectors.append(cur + b"\0" * (2048 - len(cur)))
    return b"".join(sectors)


def make_iso(param, eboot, filler_files=0):
    """ISO 9660 mínimo: / -> PSP_GAME -> (PARAM.SFO, SYSDIR -> EBOOT.BIN)."""
    S = 2048
    fill = [dir_record(f"F{i:03d}.DAT;1", 0, 0, False) for i in range(filler_files)]
    root = 20
    root_sectors = len(pack_dir([dir_record("\0", 0, 0, True)] * 2 + fill + [dir_record("PSP_GAME", 0, 0, True)])) // S
    game, sysd = root + root_sectors, root + root_sectors + 1
    f_sfo = sysd + 1
    f_eboot = f_sfo + (len(param) + S - 1) // S
    end = f_eboot + (len(eboot) + S - 1) // S
    img = bytearray(end * S)
    pvd = bytearray(S)
    pvd[0], pvd[1:6], pvd[6] = 1, b"CD001", 1
    struct.pack_into("<H", pvd, 128, S)
    pvd[156:156 + 34] = dir_record("\0", root, root_sectors * S, True)[:34]
    img[16 * S:17 * S] = pvd
    img[17 * S] = 255   # terminador do conjunto de descritores

    def put_dir(lba, records):
        d = pack_dir(records)
        img[lba * S:lba * S + len(d)] = d

    put_dir(root, [dir_record("\0", root, root_sectors * S, True), dir_record("\1", root, root_sectors * S, True)]
            + fill + [dir_record("PSP_GAME", game, S, True)])
    put_dir(game, [dir_record("\0", game, S, True), dir_record("\1", root, S, True),
                   dir_record("PARAM.SFO;1", f_sfo, len(param), False), dir_record("SYSDIR", sysd, S, True)])
    put_dir(sysd, [dir_record("\0", sysd, S, True), dir_record("\1", game, S, True),
                   dir_record("EBOOT.BIN;1", f_eboot, len(eboot), False)])
    img[f_sfo * S:f_sfo * S + len(param)] = param
    img[f_eboot * S:f_eboot * S + len(eboot)] = eboot
    return bytes(img)


def make_cso(iso, block=2048, compress_every=1):
    n = (len(iso) + block - 1) // block
    index, data = [], b""
    base = 24 + 4 * (n + 1)
    for i in range(n):
        chunk = iso[i * block:(i + 1) * block]
        index.append(base + len(data))
        c = zlib.compressobj(9, zlib.DEFLATED, -15)
        comp = c.compress(chunk) + c.flush()
        if i % compress_every == 0 and len(comp) < len(chunk):
            data += comp
        else:
            index[-1] |= 0x80000000
            data += chunk
    index.append(base + len(data))
    head = b"CISO" + struct.pack("<IQIBBH", 24, len(iso), block, 1, 0, 0)
    return head + struct.pack(f"<{n + 1}I", *index) + data


def make_pbp(param, payload):
    offs = [40, 40 + len(param)] + [40 + len(param)] * 6
    return b"\0PBP" + struct.pack("<I8I", 0x10000, *offs) + param + payload


def rc_hash(path):
    out = subprocess.run([RC_HASH_CLI, path], capture_output=True, text=True)
    return out.stdout.strip() if out.returncode == 0 else None


class HashTest(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        rnd = random.Random(7)
        self.param = sfo([("DISC_ID", "ULUS-10160"), ("TITLE", "Jogo de Teste")])
        self.eboot = bytes(rnd.getrandbits(8) for _ in range(10000))

    def tearDown(self):
        shutil.rmtree(self.d)

    def test_iso_matches_rcheevos(self):
        for filler in (0, 70):   # 70 entradas fazem a raiz passar de um setor
            p = os.path.join(self.d, f"g{filler}.iso")
            iso = make_iso(self.param, self.eboot, filler)
            with open(p, "wb") as f:
                f.write(iso)
            g = pspgame.identify(p)
            expected = hashlib.md5(self.param + self.eboot).hexdigest()
            self.assertEqual(g.hash, expected)
            self.assertEqual(g.hash, rc_hash(p))
            self.assertEqual(g.serial, "ULUS10160")
            self.assertEqual(g.title, "Jogo de Teste")

    def test_cso_same_hash_as_iso(self):
        iso = make_iso(self.param, self.eboot)
        for compress_every in (1, 2):
            p = os.path.join(self.d, f"g{compress_every}.cso")
            with open(p, "wb") as f:
                f.write(make_cso(iso, compress_every=compress_every))
            self.assertEqual(pspgame.identify(p).hash, hashlib.md5(self.param + self.eboot).hexdigest())

    def test_pbp_whole_file(self):
        p = os.path.join(self.d, "EBOOT.PBP")
        with open(p, "wb") as f:
            f.write(make_pbp(self.param, self.eboot))
        g = pspgame.identify(p)
        self.assertEqual(g.hash, rc_hash(p))
        self.assertEqual(g.serial, "ULUS10160")

    def test_not_psp(self):
        p = os.path.join(self.d, "x.iso")
        with open(p, "wb") as f:
            f.write(b"\0" * 40000)
        with self.assertRaises(pspgame.GameError):
            pspgame.identify(p)

    def test_scan(self):
        root = os.path.join(self.d, "ms")
        os.makedirs(os.path.join(root, "ISO", "sub"))
        os.makedirs(os.path.join(root, "PSP", "GAME", "NPUH10001"))
        with open(os.path.join(root, "ISO", "sub", "a.iso"), "wb") as f:
            f.write(make_iso(self.param, self.eboot))
        with open(os.path.join(root, "ISO", "ruim.cso"), "wb") as f:
            f.write(b"lixo")
        with open(os.path.join(root, "PSP", "GAME", "NPUH10001", "EBOOT.PBP"), "wb") as f:
            f.write(make_pbp(sfo([("DISC_ID", "NPUH10001"), ("TITLE", "PSN")]), b"x" * 100))
        games, errors = pspgame.scan(root)
        self.assertEqual(sorted(g.serial for g in games), ["NPUH10001", "ULUS10160"])
        self.assertEqual(len(errors), 1)


# ---------------------------------------------------------- incorporação


def entry(etype, payload):
    head = struct.pack("<HBBH", 0x4A4E, 1, etype, len(payload))
    return head + payload + struct.pack("<I", zlib.crc32(head + payload))


def session(sid, game, rtc, mono, flags=0):
    return entry(1, struct.pack("<IIQQI", sid, game, rtc, mono, flags))


def trophy(game, ach, rtc, sid, pts, tier, flags, mono):
    return entry(2, struct.pack("<IIQIHBBQ", game, ach, rtc, sid, pts, tier, flags, mono))


class MergeTest(unittest.TestCase):
    def c_merge(self, trophy_bin, journal):
        with tempfile.TemporaryDirectory() as d:
            j, out = os.path.join(d, "j"), os.path.join(d, "o")
            t = "-"
            if trophy_bin is not None:
                t = os.path.join(d, "t")
                with open(t, "wb") as f:
                    f.write(trophy_bin)
            with open(j, "wb") as f:
                f.write(journal)
            self.assertEqual(subprocess.run([NT_MERGE_CLI, t, j, out]).returncode, 0)
            with open(out, "rb") as f:
                return f.read()

    def py_merge(self, trophy_bin, journal):
        recs = ntfiles.decode_trophies(trophy_bin) if trophy_bin is not None else []
        ntfiles.merge_journal(recs, journal)
        return ntfiles.encode_trophies(recs)

    def test_same_bytes_as_c(self):
        T, M = 1797800000, 5_000_000
        base = ntfiles.encode_trophies([ntfiles.Trophy(9, 1, T + 50, 3, 5, 0, ntfiles.SYNCED),
                                        ntfiles.Trophy(9, 2, T + 900, 3, 10, 1, 0)])
        j = (session(3, 9, T, M) + trophy(9, 2, T + 100, 3, 10, 1, 0, M + 100_000_000)
             + trophy(9, 1, T - 10, 3, 5, 0, 0, M) + trophy(9, 3, T + 86400, 3, 25, 2, 0, M + 60_000_000)
             + trophy(0, 99, T, 3, 1, 0, 0, M) + session(4, 9, T, M, 1)
             + trophy(9, 4, T + 5, 4, 5, 0, ntfiles.SYNCED, M + 5_000_000)
             + trophy(9, 5, T, 77, 5, 0, 0, M))
        self.assertEqual(self.py_merge(base, j), self.c_merge(base, j))
        self.assertEqual(self.py_merge(None, j), self.c_merge(None, j))
        # Mutações aleatórias do journal: Python e C sempre iguais.
        rnd = random.Random(1)
        for _ in range(150):
            b = bytearray(j)
            for _ in range(rnd.randint(1, 6)):
                b[rnd.randrange(len(b))] = rnd.getrandbits(8)
            if rnd.random() < 0.3:
                b = b[:rnd.randrange(len(b))]
            self.assertEqual(self.py_merge(base, bytes(b)), self.c_merge(base, bytes(b)))

    def test_decode_rejects_like_c(self):
        good = ntfiles.encode_trophies([ntfiles.Trophy(1, 2, 3, 4, 5, 1, 0)])
        self.assertEqual(len(ntfiles.decode_trophies(good)), 1)
        for i in range(len(good)):
            b = bytearray(good)
            b[i] ^= 1
            with self.assertRaises(ntfiles.FormatError):
                ntfiles.decode_trophies(bytes(b))

    def test_profile_layout(self):
        self.assertEqual(ntfiles.PROFILE.size + 4, 4 + 2 + 2 + 4 + 32 + 64 + 64 + 4)   # manager/mgr_config.c
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "PSP"))
            st = ntfiles.Stick(d)
            # Versão 1 (texto), ainda não migrada pelo PSP: continua versão 1.
            ntfiles.write_profile(st, {"user": "felipe", "token": "abc", "send": False, "api_key": "k", "_version": 1})
            p1 = ntfiles.read_profile(st)
            self.assertEqual((p1["_version"], p1["user"], p1["token"], p1["api_key"]), (1, "felipe", "abc", "k"))
            # Versão 2: os blocos cifrados pelo PSP passam intactos pelo PC.
            tb, kb = bytes([1]) + bytes(range(63)), bytes([1]) + bytes(range(100, 163))
            ntfiles.write_profile(st, {"user": "felipe", "send": True, "_token_blob": tb, "_key_blob": kb})
            with open(os.path.join(st.save, "PROFILE.BIN"), "rb") as f:
                raw = f.read()
            self.assertEqual(struct.unpack_from("<H", raw, 4)[0], 2)
            self.assertEqual((raw[44:108], raw[108:172]), (tb, kb))
            p2 = ntfiles.read_profile(st)
            self.assertEqual((p2["_version"], p2["send"], p2["token"], p2["_token_blob"], p2["_key_blob"]),
                             (2, True, "", tb, kb))
            self.assertTrue(ntfiles.forget_card_secrets(p2))
            ntfiles.write_profile(st, p2)
            self.assertEqual(ntfiles.read_profile(st)["_token_blob"], bytes(64))
            # Versão desconhecida e CRC errado: perfil vazio.
            bad = bytearray(raw)
            bad[4] = 3
            bad[-4:] = struct.pack("<I", zlib.crc32(bytes(bad[:-4])))
            with open(os.path.join(st.save, "PROFILE.BIN"), "wb") as f:
                f.write(bad)
            self.assertEqual(ntfiles.read_profile(st)["user"], "")


# ----------------------------------------------------------------- PNG


def png(w, h, ctype, rows, palette=None, trns=None):
    def chunk(t, b):
        return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    raw = b"".join(b"\0" + r for r in rows)
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, ctype, 0, 0, 0))
    if palette:
        out += chunk(b"PLTE", palette)
    if trns:
        out += chunk(b"tRNS", trns)
    return out + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")


class PngTest(unittest.TestCase):
    def test_rgb_resize(self):
        rows = [bytes([200, 100, 50] * 64) for _ in range(64)]
        icon = pngsmall.png_to_icon(png(64, 64, 2, rows))
        self.assertEqual(len(icon), 36 * 36 * 4)
        self.assertEqual(icon[:4], bytes([200, 100, 50, 255]))

    def test_rgba_and_palette(self):
        rows = [bytes([255, 0, 0, 0] * 33 + [0, 0, 255, 255] * 31) for _ in range(64)]
        icon = pngsmall.png_to_icon(png(64, 64, 6, rows))
        self.assertEqual(icon[3], 0)                          # esquerda transparente
        self.assertEqual(icon[35 * 4:35 * 4 + 4], bytes([0, 0, 255, 255]))
        mid = icon[18 * 4:19 * 4]                             # borda: azul puro, alfa parcial
        self.assertEqual(mid[:3], bytes([0, 0, 255]))         # sem vazar o vermelho transparente
        self.assertTrue(90 < mid[3] < 130)
        pal = png(2, 2, 3, [b"\0\1", b"\1\0"], palette=bytes([10, 20, 30, 40, 50, 60]), trns=b"\x80")
        w, h, rgba = pngsmall.decode(pal)
        self.assertEqual(rgba[:4], bytes([10, 20, 30, 128]))

    def test_filters(self):
        # Mesma imagem com os filtros Sub, Up, Average e Paeth.
        def enc(f, rows, bpp=3):
            prev = bytes(len(rows[0]))
            out = []
            for r in rows:
                line = bytearray()
                for i, x in enumerate(r):
                    a = r[i - bpp] if i >= bpp else 0
                    b, c = prev[i], (prev[i - bpp] if i >= bpp else 0)
                    pred = [0, a, b, (a + b) >> 1, pngsmall._paeth(a, b, c)][f]
                    line.append((x - pred) & 0xFF)
                out.append(bytes([f]) + bytes(line))
                prev = r
            return out
        rnd = random.Random(3)
        rows = [bytes(rnd.getrandbits(8) for _ in range(30)) for _ in range(10)]
        for f in range(5):
            def chunk(t, b):
                return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
            data = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 10, 10, 8, 2, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(b"".join(enc(f, rows)))) + chunk(b"IEND", b""))
            _, _, rgba = pngsmall.decode(data)
            self.assertEqual(bytes(rgba[i] for i in range(len(rgba)) if i % 4 != 3), b"".join(rows))


# ------------------------------------------------------------ RA falso


class FakeRA(http.server.BaseHTTPRequestHandler):
    state = {}

    def log_message(self, *a):
        pass

    def reply(self, obj, status=200):
        body = json.dumps(obj).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        st = FakeRA.state
        if self.path.startswith("/Badge/") or self.path == "/Images/012345.png":
            st["badges"] = st.get("badges", 0) + 1   # antes de responder: sem corrida com o teste
            body = png(4, 4, 2, [bytes([1, 2, 3] * 4)] * 4)
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
        else:
            self.send_response(404)
            self.end_headers()

    def do_POST(self):
        st = FakeRA.state
        if st.get("redirect"):
            self.send_response(302)
            self.send_header("Location", "http://evil.example/steal")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        n = int(self.headers.get("Content-Length", 0))
        q = {k: v[0] for k, v in urllib.parse.parse_qs(self.rfile.read(n).decode()).items()}
        st.setdefault("requests", []).append(q)
        st["ua"] = self.headers.get("User-Agent")
        r = q.get("r")
        if r == "login2":
            if q.get("p") == "senha":
                return self.reply({"Success": True, "User": "Felipe", "Token": "tok123", "Score": 1})
            return self.reply({"Success": False, "Error": "Invalid user/password combination.",
                               "Code": "invalid_credentials"}, 401)
        if q.get("t") not in (None, "tok123") or (r not in ("gameid", "hashlibrary", "systemgames") and q.get("t") is None):
            return self.reply({"Success": False, "Error": "Token expirado", "Code": "expired_token"}, 401)
        if r == "gameid":
            return self.reply({"Success": True, "GameID": 3195 if q["m"] == st["hash"] else 0})
        if r == "patch":
            return self.reply({"Success": True, "PatchData": {
                "ID": 3195, "Title": "Jogo de Teste", "ConsoleID": 41, "ImageIcon": "/Images/012345.png", "Achievements": [
                    {"ID": 1, "Title": "A", "Description": "d", "Points": 5, "MemAddr": "0xH0001=1",
                     "BadgeName": "111", "Flags": 3},
                    {"ID": 2, "Title": "B", "Description": "d", "Points": 10, "MemAddr": "0xH0002=1",
                     "BadgeName": "222", "Flags": 3},
                    {"ID": 9, "Title": "Nao oficial", "Description": "d", "Points": 5, "MemAddr": "0xH9=1",
                     "BadgeName": "999", "Flags": 5}]}})
        if r == "hashlibrary":
            return self.reply({"Success": True, "MD5List": {st["hash"].upper(): 3195, "zz": 5, "a" * 32: 4000,
                                                            "b" * 32: 0}})
        if r == "systemgames":
            return self.reply({"Success": True, "Response": [
                {"ID": 3195, "Title": "Jogo de Teste", "NumAchievements": 2},
                {"ID": 4000, "Title": "Sem conquistas", "NumAchievements": 0}]})
        if r == "unlocks":
            return self.reply({"Success": True, "UserUnlocks": st.get("on_site", [])})
        if r == "awardachievement":
            a, o = q["a"], q.get("o", "")
            exp = hashlib.md5(f"{a}{q['u']}0{a + o if o else ''}".encode()).hexdigest()
            if q["v"] != exp:
                return self.reply({"Success": False, "Error": "assinatura"}, 400)
            st.setdefault("awarded", []).append((int(a), int(o or 0)))
            if a == "3":
                return self.reply({"Success": False, "Error": "Achievement not found", "Code": "not_found"}, 404)
            if a == "4":
                return self.reply({"Success": False, "Error": "User already has this achievement awarded."})
            return self.reply({"Success": True, "Score": 10, "AchievementID": int(a)})
        return self.reply({"Success": False, "Error": "?"}, 400)


class _Fixture(unittest.TestCase):
    """Servidor falso do RA, cartão temporário com uma ISO e credenciais isoladas."""

    @classmethod
    def setUpClass(cls):
        cls.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), FakeRA)
        cls.url = f"http://127.0.0.1:{cls.server.server_address[1]}"
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()

    def setUp(self):
        self.root = tempfile.mkdtemp()
        os.makedirs(os.path.join(self.root, "ISO"))
        param = sfo([("DISC_ID", "ULUS-10160"), ("TITLE", "Jogo de Teste")])
        iso = make_iso(param, b"EBOOT" * 1000)
        with open(os.path.join(self.root, "ISO", "jogo.iso"), "wb") as f:
            f.write(iso)
        FakeRA.state = {"hash": hashlib.md5(param + b"EBOOT" * 1000).hexdigest()}
        self.client = raapi.RAClient(host=self.url, image_host=self.url, timeout=5, sleep=lambda s: None)
        self.home = tempfile.mkdtemp()
        self.cred = os.path.join(self.home, "credenciais.json")

    def tearDown(self):
        shutil.rmtree(self.root)
        shutil.rmtree(self.home)

    def run_cli(self, *args):
        import importlib.util
        cli = importlib.util.spec_from_file_location(
            "pc_sync_main", os.path.join(HERE, "..", "tools", "pc_sync", "cli.py"))
        mod = importlib.util.module_from_spec(cli)
        cli.loader.exec_module(mod)
        out = io.StringIO()
        with redirect_stdout(out):
            code = mod.main([self.root] + list(args) + ["--credenciais", self.cred], client=self.client)
        return code, out.getvalue()

class SyncTest(_Fixture):
    def test_full_flow(self):
        stick = ntfiles.Stick(self.root)
        # Login: errado e certo. O token vai para o PROFILE.BIN, a senha não.
        with self.assertRaises(raapi.RAError) as e:
            self.client.login("felipe", password="errada")
        self.assertEqual(e.exception.code, "invalid_credentials")
        # Token antigo no cartão (versão anterior do pc_sync): apagado na primeira execução.
        ntfiles.write_profile(stick, {"user": "Felipe", "token": "tok123", "_version": 1})
        self.client.login("felipe", password="senha")
        credentials.save(self.client.user, self.client.token, self.cred)
        if os.name == "posix":
            self.assertEqual(os.stat(self.cred).st_mode & 0o777, 0o600)

        # Journal do plugin com 5 troféus: 1 normal, 2 com relógio suspeito, 3 removido,
        # 4 já no site, 5 com cheat; e a Platina (nunca enviada).
        T, M = sync.psp_now() - 3600, 1_000_000
        j = (session(7, 3195, T, M) + trophy(3195, 1, T + 10, 7, 5, 0, 0, M + 10_000_000)
             + trophy(3195, 2, T + 86400, 7, 10, 1, 0, M + 20_000_000)
             + trophy(3195, 3, T + 30, 7, 5, 0, 0, M + 30_000_000)
             + trophy(3195, 4, T + 40, 7, 5, 0, 0, M + 40_000_000)
             + trophy(3195, 0, T + 50, 7, 0, 3, 0, M + 50_000_000)
             + session(8, 3195, T, M, 1) + trophy(3195, 5, T + 60, 8, 5, 0, 0, M + 60_000_000)
             + entry(3, b"ULES99999".ljust(16, b"\0") + b"c" * 32 + struct.pack("<I", 4000)))
        os.makedirs(stick.common)
        with open(os.path.join(stick.common, "journal.bin"), "wb") as f:
            f.write(j)

        # Sem --enviar: incorpora e baixa o conjunto, mas não manda nada.
        code, out = self.run_cli("sincronizar")
        self.assertEqual(code, 0, out)
        self.assertIn("token antigo", out)
        card = read(os.path.join(stick.save, "PROFILE.BIN"))
        self.assertNotIn(b"tok123", card)
        self.assertNotIn(b"senha", card)
        self.assertNotIn("awarded", FakeRA.state)
        self.assertIn("Nada foi enviado", out)
        idx = read(os.path.join(stick.common, "index.dat")).decode()
        self.assertIn("I\tULES99999\t4000\t4000.set", idx)   # identificado pelo plugin
        with open(os.path.join(stick.common, "sets", "3195.set"), encoding="utf-8") as f:
            text = f.read()
        self.assertIn("G\t3195\tJogo de Teste\t" + FakeRA.state["hash"], text)
        self.assertNotIn("Nao oficial", text)
        with open(os.path.join(stick.common, "index.dat"), encoding="utf-8") as f:
            self.assertIn("I\tULUS10160\t3195\t3195.set", f.read())
        self.assertTrue(os.path.exists(os.path.join(stick.common, "icons", "111.raw")))
        self.assertEqual(os.path.getsize(os.path.join(stick.common, "icons", "222.raw")), 36 * 36 * 4)
        self.assertEqual(os.path.getsize(os.path.join(stick.common, "icons", "g3195.raw")), 36 * 36 * 4)
        with self.assertRaises(raapi.RAError):              # caminho fora de /Images/<n>.png
            self.client.game_icon_png("/../SEPLUGINS/x.png")
        self.assertFalse(os.path.exists(os.path.join(stick.common, "journal.bin")))
        self.assertTrue(FakeRA.state["ua"].startswith("NTrophy/"))

        # Com --enviar: 4 já está no site (via unlocks), 3 é recusado, 5 e a Platina não vão.
        FakeRA.state["on_site"] = [4]
        FakeRA.state.pop("badges", None)
        code, out = self.run_cli("sincronizar", "--enviar")
        self.assertEqual(code, 0, out)
        awarded = dict(FakeRA.state["awarded"])
        self.assertEqual(sorted(awarded), [1, 2, 3])
        self.assertTrue(3500 < awarded[1] < 3700)   # cerca de 1 h atrás
        self.assertEqual(awarded[2], 0)             # relógio suspeito: 0 segundos
        self.assertNotIn("badges", FakeRA.state)    # ícones já baixados
        recs = {t.ach_id: t for t in ntfiles.decode_trophies(read(os.path.join(stick.save, "TROPHY.BIN")))}
        self.assertTrue(recs[1].flags & ntfiles.SYNCED and recs[2].flags & ntfiles.SYNCED)
        self.assertTrue(recs[3].flags & ntfiles.REJECTED and not recs[3].flags & ntfiles.SYNCED)
        self.assertTrue(recs[4].flags & ntfiles.SYNCED)
        self.assertTrue(recs[5].flags & ntfiles.ASSISTED and not recs[5].flags & ntfiles.SYNCED)
        self.assertFalse(recs[0].flags & ntfiles.SYNCED)

        # Nenhum arquivo do cartão tem o token.
        for base, _d, files in os.walk(self.root):
            for name in files:
                self.assertNotIn(b"tok123", read(os.path.join(base, name)), name)

        # De novo: nada para enviar (idempotente).
        FakeRA.state["awarded"] = []
        code, out = self.run_cli("sincronizar", "--enviar")
        self.assertEqual(FakeRA.state["awarded"], [])
        self.assertIn("Enviados: 0", out)

        # sair: apaga o token do PC.
        code, out = self.run_cli("sair")
        self.assertFalse(os.path.exists(self.cred))
        code, out = self.run_cli("sincronizar")
        self.assertEqual(code, 1)
        self.assertIn("Sem login", out)

    def test_catalog(self):
        os.makedirs(os.path.join(self.root, "PSP"), exist_ok=True)
        credentials.save("felipe", "tok123", self.cred)
        code, out = self.run_cli("catalogo", "--pausa", "0")
        self.assertEqual(code, 0, out)
        stick = ntfiles.Stick(self.root)
        text = read(os.path.join(stick.common, "hashes.dat")).decode()
        expected = sorted([f"H\t{'a' * 32}\t4000", f"H\t{FakeRA.state['hash']}\t3195"])
        self.assertEqual(text, "V\t1\n" + "\n".join(expected) + "\n")
        self.assertTrue(os.path.exists(os.path.join(stick.common, "sets", "3195.set")))
        self.assertFalse(os.path.exists(os.path.join(stick.common, "sets", "4000.set")))   # sem conquistas
        self.assertFalse(os.path.isdir(os.path.join(stick.common, "icons")))               # só texto
        patches = sum(1 for q in FakeRA.state["requests"] if q.get("r") == "patch")
        code, out = self.run_cli("catalogo", "--pausa", "0")                              # retoma: pula o que existe
        self.assertEqual(sum(1 for q in FakeRA.state["requests"] if q.get("r") == "patch"), patches)
        self.assertIn("1 já existiam", out)

    def test_expired_token_keeps_pending(self):
        stick = ntfiles.Stick(self.root)
        credentials.save("felipe", "velho", self.cred)
        os.makedirs(stick.common)
        with open(os.path.join(stick.common, "journal.bin"), "wb") as f:
            f.write(session(1, 3195, 100, 0) + trophy(3195, 1, 110, 1, 5, 0, 0, 10_000_000))
        code, out = self.run_cli("sincronizar", "--enviar")
        self.assertEqual(code, 1)
        self.assertIn("expired_token", out)
        recs = ntfiles.decode_trophies(read(os.path.join(stick.save, "TROPHY.BIN")))
        self.assertEqual([t.flags & ntfiles.SYNCED for t in recs], [0])

    def test_network_down(self):
        self.client = raapi.RAClient(host="http://127.0.0.1:9", timeout=1, retries=2, sleep=lambda s: None)
        self.client.user, self.client.token = "felipe", "tok123"
        trophies = [ntfiles.Trophy(3195, i, 100, 1, 5, 0, 0) for i in range(1, 6)]
        stick = ntfiles.Stick(self.root)
        res = sync.send_pending(self.client, stick, trophies, {}, lambda m: None, now_rtc=1000)
        self.assertEqual(res.sent, 0)
        self.assertEqual(res.kept, 5)
        self.assertIn("sem conexão", res.stopped)

    def test_https_only_and_no_redirect(self):
        with self.assertRaises(ValueError):
            raapi.RAClient(host="http://retroachievements.org")
        with self.assertRaises(ValueError):
            raapi.RAClient(image_host="http://media.retroachievements.org")
        raapi.RAClient()   # padrão: HTTPS
        FakeRA.state["redirect"] = True
        self.client.user, self.client.token = "felipe", "tok123"
        with self.assertRaises(raapi.NetError) as e:
            self.client.unlocks(1)
        self.assertIn("redirecionar", str(e.exception))

    def test_big_and_bad_images(self):
        with self.assertRaises(pngsmall.PngError):
            pngsmall.decode(png(2000, 1, 2, [b"\0" * 6000]))
        bomb = png(64, 64, 2, [bytes(192)] * 64)
        # IDAT que descomprime muito mais do que a imagem precisa: só o necessário é lido.
        def chunk(t, b):
            return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
        big = zlib.compress(b"\0" * (50 * 1024 * 1024))
        bomb = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 64, 64, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", big) + chunk(b"IEND", b""))
        w, h, rgba = pngsmall.decode(bomb)
        self.assertEqual(len(rgba), 64 * 64 * 4)

    def test_seconds_since(self):
        t = ntfiles.Trophy(1, 1, 1000)
        self.assertEqual(sync.seconds_since(t, 4600), 3600)
        self.assertEqual(sync.seconds_since(t, 900), 0)          # relógio do PSP adiantado
        t.flags = ntfiles.CLOCK_SUSPECT
        self.assertEqual(sync.seconds_since(t, 4600), 0)
        self.assertEqual(raapi.RAClient.award_signature(5, "u", False, 0), hashlib.md5(b"5u0").hexdigest())
        self.assertEqual(raapi.RAClient.award_signature(5, "u", False, 60), hashlib.md5(b"5u0560").hexdigest())


class WebTest(_Fixture):
    """Interface no navegador (tools/pc_sync/web.py): token, Host e os comandos."""

    def setUp(self):
        super().setUp()
        import web
        self.web = web
        self.httpd, url, self.token, self.session = web.start_server(
            client_factory=lambda: raapi.RAClient(host=self.url, image_host=self.url, timeout=5,
                                                  sleep=lambda s: None),
            cred_path=self.cred)
        self.base = url.split("#")[0].rstrip("/")
        self.assertIn("#t=" + self.token, url)

    def tearDown(self):
        self.httpd.shutdown()
        self.httpd.server_close()
        super().tearDown()

    def call(self, path, body=None, token=True, host=None):
        import urllib.request
        import urllib.error
        req = urllib.request.Request(self.base + path, data=None if body is None else json.dumps(body).encode())
        if token:
            req.add_header("X-NT-Token", self.token if token is True else token)
        if host:
            req.add_header("Host", host)
        try:
            with urllib.request.urlopen(req, timeout=5) as r:
                return r.status, r.read()
        except urllib.error.HTTPError as e:
            return e.code, e.read()

    def wait(self):
        import time
        for _ in range(200):
            st, body = self.call("/api/log?from=0")
            d = json.loads(body)
            if not d["running"] and d["code"] is not None:
                return d
            time.sleep(0.05)
        self.fail("comando não terminou")

    def test_page_and_guards(self):
        st, page = self.call("/", token=False)
        self.assertEqual(st, 200)
        self.assertIn(b"X-NT-Token", page)
        self.assertNotIn(self.token.encode(), page)          # o token não vai na página
        self.assertEqual(self.call("/api/cards", token=False)[0], 403)
        self.assertEqual(self.call("/api/cards", token="errado")[0], 403)
        self.assertEqual(self.call("/api/cards", host="evil.example")[0], 403)   # DNS rebinding
        self.assertEqual(self.call("/", token=False, host="evil.example")[0], 403)
        self.assertEqual(self.call("/api/run", {"comando": "rm", "raiz": self.root})[0], 400)
        self.assertEqual(self.call("/api/run", {"comando": "status"})[0], 400)
        st, _ = self.call("/api/run", {"comando": "status", "raiz": self.root, "x": "a" * 5000})
        self.assertEqual(st, 413)

    def test_login_and_sync(self):
        os.makedirs(os.path.join(self.root, "PSP", "COMMON"), exist_ok=True)
        st, _ = self.call("/api/run", {"comando": "entrar", "raiz": self.root, "usuario": "felipe", "senha": "errada"})
        self.assertEqual(st, 200)
        d = self.wait()
        self.assertNotEqual(d["code"], 0)
        st, _ = self.call("/api/run", {"comando": "entrar", "raiz": self.root, "usuario": "felipe", "senha": "senha"})
        d = self.wait()
        self.assertEqual(d["code"], 0)
        text = "\n".join(d["lines"])
        self.assertIn("Login ok como Felipe", text)
        self.assertNotIn("senha", text.replace("Senha", ""))   # a senha nunca aparece na saída
        self.assertEqual(credentials.load(self.cred)["token"], "tok123")
        self.call("/api/run", {"comando": "sincronizar", "raiz": self.root})
        d = self.wait()
        self.assertEqual(d["code"], 0)
        self.assertIn("Nada foi enviado", "\n".join(d["lines"]))
        self.assertEqual(self.call("/api/quit", {})[0], 200)

    def test_cards(self):
        old = self.web.os.name
        self.assertIsInstance(self.web.find_cards(), list)
        self.assertEqual(old, self.web.os.name)


if __name__ == "__main__":
    RC_HASH_CLI, NT_MERGE_CLI = sys.argv[1], sys.argv[2]
    unittest.main(argv=sys.argv[:1])
