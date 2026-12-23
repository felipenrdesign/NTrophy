"""Arquivos do NTrophy no Memory Stick (formatos em docs/FORMATOS.md).

Espelha core/src/nt_trophy.c, nt_journal.c e nt_store.c. A equivalência com o
código C é conferida em tests/test_pc_sync.py (mesmos bytes de saída).
"""
import os
import struct
import zlib

TROPHY_MAGIC = b"NTRP"
TROPHY_VERSION = 1
RECORD = struct.Struct("<IIQIHBB")   # 24 bytes, + CRC u32

SYNCED, ASSISTED, REJECTED, CLOCK_SUSPECT = 1, 2, 4, 8
KNOWN_FLAGS = 0x0F
PLATINUM = 0
RA_WARNING_ID = 101000001   # aviso de emulador do RA (rcheevos rc_client.c:25); nunca é troféu
CLOCK_TOLERANCE_S = 120
CHEATS = 1
MAX_RECORDS = 16384


class FormatError(Exception):
    pass


class Trophy:
    __slots__ = ("game_id", "ach_id", "unlock_rtc", "session_id", "points", "tier", "flags")

    def __init__(self, game_id, ach_id, unlock_rtc=0, session_id=0, points=0, tier=0, flags=0):
        self.game_id, self.ach_id, self.unlock_rtc = game_id, ach_id, unlock_rtc
        self.session_id, self.points, self.tier, self.flags = session_id, points, tier, flags

    def key(self):
        return (self.game_id, self.ach_id)

    def pack(self):
        body = RECORD.pack(self.game_id, self.ach_id, self.unlock_rtc, self.session_id,
                           self.points, self.tier, self.flags)
        return body + struct.pack("<I", zlib.crc32(body))

    def __repr__(self):
        return f"Trophy({self.game_id}, {self.ach_id}, flags={self.flags})"


# ---------------------------------------------------------------- TROPHY.BIN

def encode_trophies(trophies):
    body = b"".join(t.pack() for t in trophies)
    return TROPHY_MAGIC + struct.pack("<HHII", TROPHY_VERSION, 0, len(trophies), zlib.crc32(body)) + body


def decode_trophies(data):
    """Mesmas regras de nt_trophy_decode: recusa o arquivo inteiro se algo falhar."""
    if len(data) < 16:
        raise FormatError("arquivo curto")
    if data[:4] != TROPHY_MAGIC:
        raise FormatError("magic inválido")
    ver, flags, count, crc = struct.unpack_from("<HHII", data, 4)
    if ver != TROPHY_VERSION:
        raise FormatError("versão desconhecida")
    if flags != 0:
        raise FormatError("campo inválido")
    if count > MAX_RECORDS:
        raise FormatError("sem espaço")
    if len(data) != 16 + 28 * count:
        raise FormatError("tamanho inválido")
    body = data[16:]
    if zlib.crc32(body) != crc:
        raise FormatError("CRC do corpo inválido")
    out, keys = [], set()
    for i in range(count):
        r = body[i * 28:(i + 1) * 28]
        if zlib.crc32(r[:24]) != struct.unpack_from("<I", r, 24)[0]:
            raise FormatError("CRC de registro inválido")
        t = Trophy(*RECORD.unpack(r[:24]))
        if t.tier > 3 or t.flags & ~KNOWN_FLAGS:
            raise FormatError("campo inválido")
        if t.key() in keys:
            raise FormatError("registro duplicado")
        keys.add(t.key())
        out.append(t)
    return out


# ---------------------------------------------------------------- journal

def scan_journal(data):
    """Entradas válidas, na ordem: ("session", dict) ou ("trophy", Trophy, mono_us)."""
    out, i, n = [], 0, len(data)
    while i < n:
        if n - i < 10 or data[i] != 0x4E or data[i + 1] != 0x4A:
            i += 1
            continue
        ver, etype, plen = data[i + 2], data[i + 3], struct.unpack_from("<H", data, i + 4)[0]
        total = 6 + plen + 4
        if total > n - i or zlib.crc32(data[i:i + 6 + plen]) != struct.unpack_from("<I", data, i + 6 + plen)[0]:
            i += 1
            continue
        p = data[i + 6:i + 6 + plen]
        if ver == 1 and etype == 1 and plen == 28:
            sid, game, rtc, mono, fl = struct.unpack("<IIQQI", p)
            out.append(("session", {"id": sid, "game": game, "rtc": rtc, "mono": mono, "flags": fl}))
        elif ver == 1 and etype == 3 and plen == 52:
            serial = p[:16].split(b"\0", 1)[0].decode("ascii", "replace")
            out.append(("game", {"serial": serial, "hash": p[16:48].decode("ascii", "replace"),
                                 "game_id": struct.unpack_from("<I", p, 48)[0]}))
        elif ver == 1 and etype == 2 and plen == 32 and p[22] <= 3:
            g, a, rtc, sid, pts, tier, fl, mono = struct.unpack("<IIQIHBBQ", p)
            out.append(("trophy", Trophy(g, a, rtc, sid, pts, tier, fl & KNOWN_FLAGS), mono))
        i += total
    return out


def merge_journal(trophies, journal):
    """Incorpora o journal (regras de nt_merge_journal). Altera a lista; retorna quantos entraram."""
    by_key = {t.key(): t for t in trophies}
    sessions, added = [], 0
    for entry in scan_journal(journal):
        if entry[0] == "game":
            continue
        if entry[0] == "session":
            sessions.append(entry[1])
            sessions = sessions[-32:]
            continue
        _, t, mono = entry
        t.flags &= ASSISTED | CLOCK_SUSPECT
        if t.game_id == 0 or t.ach_id == RA_WARNING_ID:
            continue
        s = next((x for x in reversed(sessions) if x["id"] == t.session_id), None)
        if s is not None:
            if s["flags"] & CHEATS:
                t.flags |= ASSISTED
            by_rtc = t.unlock_rtc - s["rtc"]
            delta = mono - s["mono"]
            by_mono = int(delta / 1000000) if delta >= 0 else -int(-delta / 1000000)
            if abs(by_rtc - by_mono) > CLOCK_TOLERANCE_S:
                t.flags |= CLOCK_SUSPECT
        e = by_key.get(t.key())
        if e is not None:
            if t.unlock_rtc < e.unlock_rtc and not e.flags & SYNCED:
                e.unlock_rtc, e.session_id = t.unlock_rtc, t.session_id
                e.flags = (e.flags & REJECTED) | t.flags
            continue
        if len(trophies) >= MAX_RECORDS:
            continue
        trophies.append(t)
        by_key[t.key()] = t
        added += 1
    return added


# --------------------------------------------------------------- Memory Stick

class Stick:
    """Caminhos e gravação segura no Memory Stick montado (root = raiz do cartão)."""

    def __init__(self, root):
        self.root = root
        self.save = os.path.join(root, "PSP", "SAVEDATA", "NTRO00001DATA")
        self.common = os.path.join(root, "PSP", "COMMON", "NTROPHY")

    def _read(self, path):
        try:
            with open(path, "rb") as f:
                return f.read()
        except OSError:
            return None

    def load(self):
        """Troféus, com a mesma recuperação do gerenciador. Retorna (lista, fonte)."""
        for name in ("TROPHY.BIN", "TROPHY.TMP"):
            data = self._read(os.path.join(self.save, name))
            if data is not None:
                try:
                    return decode_trophies(data), name
                except FormatError:
                    pass
        trophies, source = [], "vazio"
        bak = self._read(os.path.join(self.save, "TROPHY.BAK"))
        if bak is not None:
            try:
                trophies, source = decode_trophies(bak), "TROPHY.BAK"
            except FormatError:
                pass
        old = self._read(os.path.join(self.common, "journal.old"))
        if old is not None:
            merge_journal(trophies, old)
            if source == "vazio":
                source = "journal.old"
        return trophies, source

    def save_trophies(self, trophies):
        """TMP, releitura, BIN -> BAK, TMP -> BIN (como nt_store_save)."""
        os.makedirs(self.save, exist_ok=True)
        data = encode_trophies(trophies)
        tmp, bin_, bak = (os.path.join(self.save, n) for n in ("TROPHY.TMP", "TROPHY.BIN", "TROPHY.BAK"))
        with open(tmp, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        with open(tmp, "rb") as f:
            if decode_trophies(f.read()) is None:
                raise FormatError("releitura falhou")
        if os.path.exists(bin_):
            if os.path.exists(bak):
                os.remove(bak)
            os.rename(bin_, bak)
        os.rename(tmp, bin_)

    def incorporate(self):
        """Carrega, incorpora journal.bin, grava e roda o journal. Retorna (troféus, novos)."""
        trophies, source = self.load()
        jpath = os.path.join(self.common, "journal.bin")
        journal = self._read(jpath)
        added = merge_journal(trophies, journal) if journal is not None else 0
        self.identified = {e[1]["serial"]: e[1]["game_id"] for e in scan_journal(journal or b"")
                           if e[0] == "game" and e[1]["serial"] and e[1]["game_id"]}
        if added or source not in ("TROPHY.BIN", "vazio"):
            self.save_trophies(trophies)
        if journal is not None:
            old = os.path.join(self.common, "journal.old")
            if os.path.exists(old):
                os.remove(old)
            os.rename(jpath, old)
        return trophies, added


# ------------------------------------------------------------- PROFILE.BIN

PROFILE = struct.Struct("<4sHHI32s64s64s")   # + CRC u32; mesmo layout de manager/mgr_config.c


def _cstr(b):
    return b.split(b"\0", 1)[0].decode("utf-8", "replace")


def read_profile(stick):
    """PROFILE.BIN versão 1 (token em texto) ou 2 (token e chave cifrados pelo PSP, D-044).

    Na versão 2 o PC não consegue abrir os segredos: guarda os blocos para
    regravar sem perder o login feito no PSP.
    """
    data = stick._read(os.path.join(stick.save, "PROFILE.BIN"))
    empty = {"send": False, "user": "", "token": "", "api_key": "", "_version": 2,
             "_token_blob": bytes(64), "_key_blob": bytes(64)}
    if data is None or len(data) != PROFILE.size + 4:
        return empty
    if zlib.crc32(data[:-4]) != struct.unpack_from("<I", data, PROFILE.size)[0]:
        return empty
    magic, ver, _r, send, user, token, key = PROFILE.unpack(data[:-4])
    if magic != b"NTPF" or ver not in (1, 2):
        return empty
    prof = dict(empty, send=bool(send), user=_cstr(user), _version=ver)
    if ver == 1:
        prof.update(token=_cstr(token), api_key=_cstr(key))
    else:
        prof.update(_token_blob=token, _key_blob=key)
    return prof


def forget_card_secrets(prof):
    """Apaga o login guardado no cartão (texto da versão 1 ou blocos cifrados da 2)."""
    had = bool(prof.get("token")) or any(prof.get("_token_blob", b"")) or any(prof.get("_key_blob", b""))
    prof.update(token="", api_key="", _token_blob=bytes(64), _key_blob=bytes(64))
    return had


def write_profile(stick, prof):
    def fit(s, n):
        b = s.encode("utf-8")[:n - 1]
        return b + b"\0" * (n - len(b))
    if prof.get("_version", 2) == 1:
        # Perfil antigo ainda não migrado pelo PSP: mantém a Web API Key em texto.
        ver, token, key = 1, fit(prof.get("token", ""), 64), fit(prof.get("api_key", ""), 64)
    else:
        ver, token, key = 2, bytes(prof.get("_token_blob", bytes(64)))[:64], bytes(prof.get("_key_blob", bytes(64)))[:64]
        token, key = token.ljust(64, b"\0"), key.ljust(64, b"\0")
    body = PROFILE.pack(b"NTPF", ver, 0, 1 if prof.get("send") else 0, fit(prof.get("user", ""), 32), token, key)
    os.makedirs(stick.save, exist_ok=True)
    tmp, path = os.path.join(stick.save, "PROFILE.TMP"), os.path.join(stick.save, "PROFILE.BIN")
    with open(tmp, "wb") as f:
        f.write(body + struct.pack("<I", zlib.crc32(body)))
    if os.path.exists(path):
        os.remove(path)
    os.rename(tmp, path)
