"""Leitura de jogos de PSP no Memory Stick: ISO, CSO e PBP, PARAM.SFO e hash do RA.

O hash segue rc_hash_psp do rcheevos (third_party/rcheevos/src/rhash/hash_disc.c:1021-1070):
  - .pbp: MD5 do arquivo inteiro (até 64 MB);
  - disco: MD5 de PSP_GAME/PARAM.SFO seguido de PSP_GAME/SYSDIR/EBOOT.BIN (cada um até 64 MB).
A busca no ISO 9660 imita rc_cd_find_file_sector (hash_disc.c:82-170), inclusive os limites.
Conferido contra o próprio rcheevos em tests/test_pc_sync.py.
"""
import hashlib
import os
import struct
import zlib

SECTOR = 2048
MAX_BUFFER_SIZE = 64 * 1024 * 1024   # rc_hash_internal.h:26


class GameError(Exception):
    pass


# ------------------------------------------------------------------ imagens

class IsoImage:
    """ISO comum: setores de 2048 bytes."""

    def __init__(self, path):
        self.f = open(path, "rb")
        self.f.seek(0, os.SEEK_END)
        self.size = self.f.tell()

    def read_sector(self, lba, n=SECTOR):
        self.f.seek(lba * SECTOR)
        return self.f.read(n)

    def close(self):
        self.f.close()


class CsoImage:
    """CSO (CISO v1): blocos com deflate cru, índice com bit 31 = bloco sem compressão."""

    def __init__(self, path):
        self.f = open(path, "rb")
        try:
            self._open()
        except Exception:
            self.f.close()
            raise

    def _open(self):
        head = self.f.read(24)
        if len(head) < 24 or head[:4] != b"CISO":
            raise GameError("CSO inválido")
        _hsize, self.size, self.block, _ver, self.align = struct.unpack("<IQIBB", head[4:22])
        if self.block not in (2048, 4096, 8192, 16384) or self.size == 0:
            raise GameError("CSO com bloco não suportado")
        nblocks = (self.size + self.block - 1) // self.block
        raw = self.f.read(4 * (nblocks + 1))
        if len(raw) < 4 * (nblocks + 1):
            raise GameError("CSO truncado")
        self.index = struct.unpack(f"<{nblocks + 1}I", raw)
        self.cache = (None, b"")

    def _block(self, n):
        if self.cache[0] == n:
            return self.cache[1]
        a, b = self.index[n], self.index[n + 1]
        start = (a & 0x7FFFFFFF) << self.align
        end = (b & 0x7FFFFFFF) << self.align
        self.f.seek(start)
        data = self.f.read(end - start)
        if not (a & 0x80000000):
            data = zlib.decompressobj(-15).decompress(data, self.block)   # no máximo um bloco
        data = data[:self.block]
        self.cache = (n, data)
        return data

    def read_sector(self, lba, n=SECTOR):
        off = lba * SECTOR
        out = b""
        while len(out) < n and off < self.size:
            blk = self._block(off // self.block)
            piece = blk[off % self.block:][:n - len(out)]
            if not piece:
                break
            out += piece
            off += len(piece)
        return out

    def close(self):
        self.f.close()


def open_disc(path):
    ext = os.path.splitext(path)[1].lower()
    if ext == ".cso":
        return CsoImage(path)
    if ext == ".iso":
        return IsoImage(path)
    raise GameError(f"formato não suportado: {ext}")


# ---------------------------------------------------------------- ISO 9660

def find_file(disc, path):
    """Setor e tamanho de path ("PSP_GAME\\\\PARAM.SFO"), como rc_cd_find_file_sector."""
    if path.startswith("\\"):
        path = path[1:]
    num_sectors = 0
    if "\\" in path:
        parent, name = path.rsplit("\\", 1)
        sector, _ = find_file(disc, parent)
        if not sector:
            return 0, 0
    else:
        name = path
        pvd = disc.read_sector(16, 256)
        if len(pvd) < 170:
            return 0, 0
        sector = pvd[158] | (pvd[159] << 8) | (pvd[160] << 16)
        block = pvd[128] | (pvd[129] << 8)
        num_sectors = 1 if block == 0 else struct.unpack_from("<I", pvd, 166)[0] // block

    buf = disc.read_sector(sector)
    if len(buf) < SECTOR:
        return 0, 0
    pos = 0
    target = name.encode("ascii").lower()
    n = len(target)
    while True:
        if pos >= SECTOR or buf[pos] == 0:
            if num_sectors > 1:
                num_sectors -= 1
                sector += 1
                buf = disc.read_sector(sector)
                if len(buf) < SECTOR:
                    break
                pos = 0
                continue
            break
        rec = buf[pos:]
        if (rec[32] == n or (len(rec) > 33 + n and rec[33 + n] == ord(";"))) \
                and rec[33:33 + n].lower() == target:
            found = rec[2] | (rec[3] << 8) | (rec[4] << 16)
            size = struct.unpack_from("<I", rec, 10)[0]
            return found, size
        pos += rec[0]
    return 0, 0


def read_file(disc, sector, size, limit=MAX_BUFFER_SIZE):
    size = min(size, limit)
    out = bytearray()
    while len(out) < size:
        chunk = disc.read_sector(sector, min(SECTOR, size - len(out)))
        if not chunk:
            break
        out += chunk
        sector += 1
    return bytes(out)


# ------------------------------------------------------------------- SFO e PBP

def parse_sfo(data):
    """PARAM.SFO como dicionário (texto como str, inteiros como int)."""
    if len(data) < 20 or data[:4] != b"\0PSF":
        raise GameError("PARAM.SFO inválido")
    key_off, data_off, n = struct.unpack_from("<III", data, 8)
    out = {}
    for i in range(min(n, 256)):
        e = 20 + i * 16
        if e + 16 > len(data):
            break
        name_at, fmt, used, _max, val_at = struct.unpack_from("<HHIII", data, e)
        k0 = key_off + name_at
        k1 = data.find(b"\0", k0)
        if k1 < 0:
            continue
        key = data[k0:k1].decode("utf-8", "replace")
        v = data[data_off + val_at:data_off + val_at + used]
        if fmt == 0x0404 and len(v) >= 4:
            out[key] = struct.unpack_from("<I", v)[0]
        elif fmt == 0x0204:
            out[key] = v.split(b"\0", 1)[0].decode("utf-8", "replace")
    return out


def pbp_sfo(path):
    """PARAM.SFO de dentro de um EBOOT.PBP."""
    with open(path, "rb") as f:
        head = f.read(40)
        if len(head) < 40 or head[:4] != b"\0PBP":
            raise GameError("PBP inválido")
        offsets = struct.unpack_from("<8I", head, 8)
        f.seek(offsets[0])
        return f.read(offsets[1] - offsets[0])


# ------------------------------------------------------------------- jogo

class Game:
    def __init__(self, path, serial, title, ra_hash):
        self.path, self.serial, self.title, self.hash = path, serial, title, ra_hash

    def __repr__(self):
        return f"Game({self.serial!r}, {self.title!r}, {self.hash})"


def normalize_serial(s):
    return "".join(c for c in s.upper() if c.isalnum())


def identify(path):
    """Serial, título e hash do RA de um .iso, .cso ou .pbp."""
    ext = os.path.splitext(path)[1].lower()
    if ext == ".pbp":
        sfo = parse_sfo(pbp_sfo(path))
        md5 = hashlib.md5()
        with open(path, "rb") as f:
            remaining = MAX_BUFFER_SIZE
            while remaining > 0:
                chunk = f.read(min(1 << 20, remaining))
                if not chunk:
                    break
                md5.update(chunk)
                remaining -= len(chunk)
        return Game(path, normalize_serial(sfo.get("DISC_ID", "")), sfo.get("TITLE", ""), md5.hexdigest())

    disc = open_disc(path)
    try:
        sector, size = find_file(disc, "PSP_GAME\\PARAM.SFO")
        if not sector:
            raise GameError("não é um disco de PSP")
        sfo_bytes = read_file(disc, sector, size)
        md5 = hashlib.md5(sfo_bytes)
        sector, size = find_file(disc, "PSP_GAME\\SYSDIR\\EBOOT.BIN")
        if not sector:
            raise GameError("EBOOT.BIN não encontrado")
        size = min(size, MAX_BUFFER_SIZE)
        while size > 0:
            chunk = disc.read_sector(sector, min(SECTOR, size))
            if not chunk:
                break
            md5.update(chunk)
            size -= len(chunk)
            sector += 1
        sfo = parse_sfo(sfo_bytes)
        return Game(path, normalize_serial(sfo.get("DISC_ID", "")), sfo.get("TITLE", ""), md5.hexdigest())
    finally:
        disc.close()


def scan(root):
    """Jogos no Memory Stick montado: ISO/ e PSP/GAME/*/EBOOT.PBP."""
    found, errors = [], []
    iso_dir = os.path.join(root, "ISO")
    if os.path.isdir(iso_dir):
        for base, _dirs, files in os.walk(iso_dir):
            for name in sorted(files):
                if os.path.splitext(name)[1].lower() in (".iso", ".cso"):
                    p = os.path.join(base, name)
                    try:
                        found.append(identify(p))
                    except (GameError, OSError, zlib.error) as e:
                        errors.append((p, str(e)))
    game_dir = os.path.join(root, "PSP", "GAME")
    if os.path.isdir(game_dir):
        for name in sorted(os.listdir(game_dir)):
            p = os.path.join(game_dir, name, "EBOOT.PBP")
            if os.path.isfile(p) and name.upper() != "NTROPHY":
                try:
                    g = identify(p)
                    if g.serial:
                        found.append(g)
                except (GameError, OSError) as e:
                    errors.append((p, str(e)))
    return found, errors
