"""PNG para RGBA 36x36 (icons/<badge>.raw do NTrophy), só com a stdlib.

Lê PNG de 8 bits por canal, não entrelaçado: tons de cinza, RGB, paleta (com
tRNS), cinza com alfa e RGBA. Os badges do RA são PNG RGB ou RGBA de 64x64.
Reduz por média de área (cada pixel de saída é a média dos pixels que cobre).
"""
import struct
import zlib

ICON = 36


class PngError(Exception):
    pass


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def decode(data):
    """Retorna (largura, altura, bytes RGBA)."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise PngError("não é PNG")
    pos, idat, palette, trns = 8, b"", None, None
    w = h = depth = ctype = interlace = None
    while pos + 8 <= len(data):
        n, kind = struct.unpack_from(">I4s", data, pos)
        body = data[pos + 8:pos + 8 + n]
        pos += 12 + n
        if kind == b"IHDR":
            w, h, depth, ctype, _c, _f, interlace = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"tRNS":
            trns = body
        elif kind == b"IDAT":
            idat += body
        elif kind == b"IEND":
            break
    if w is None or depth != 8 or interlace != 0 or ctype not in (0, 2, 3, 4, 6):
        raise PngError("PNG não suportado")
    if w == 0 or h == 0 or w > 512 or h > 512:   # badges do RA têm 64x64
        raise PngError("PNG com tamanho fora do esperado")
    bpp = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    stride = w * bpp
    # Descompressão limitada ao tamanho que a imagem pode ter (evita "bomba" de zlib).
    d = zlib.decompressobj()
    raw = d.decompress(idat, h * (stride + 1))
    if len(raw) < h * (stride + 1):
        raise PngError("PNG truncado")
    out = bytearray(w * h * 4)
    prev = bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a) & 0xFF
            elif f == 2:
                line[i] = (line[i] + b) & 0xFF
            elif f == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 0xFF
            elif f == 4:
                line[i] = (line[i] + _paeth(a, b, c)) & 0xFF
        prev = line
        for x in range(w):
            o = (y * w + x) * 4
            if ctype == 6:
                out[o:o + 4] = line[x * 4:x * 4 + 4]
            elif ctype == 2:
                out[o:o + 3] = line[x * 3:x * 3 + 3]
                out[o + 3] = 255
            elif ctype == 0:
                out[o:o + 3] = bytes([line[x]] * 3)
                out[o + 3] = 255
            elif ctype == 4:
                out[o:o + 3] = bytes([line[x * 2]] * 3)
                out[o + 3] = line[x * 2 + 1]
            else:
                i = line[x]
                if palette is None or 3 * i + 3 > len(palette):
                    raise PngError("paleta inválida")
                out[o:o + 3] = palette[3 * i:3 * i + 3]
                out[o + 3] = trns[i] if trns is not None and i < len(trns) else 255
    return w, h, bytes(out)


def resize(w, h, rgba, size=ICON):
    """Média de área, com alfa pré-multiplicado durante a média (sem bordas escuras)."""
    out = bytearray(size * size * 4)
    for oy in range(size):
        y0, y1 = oy * h / size, (oy + 1) * h / size
        for ox in range(size):
            x0, x1 = ox * w / size, (ox + 1) * w / size
            acc = [0.0, 0.0, 0.0, 0.0]
            area = 0.0
            for sy in range(int(y0), min(h, int(y1 + 0.999999))):
                wy = min(y1, sy + 1) - max(y0, sy)
                if wy <= 0:
                    continue
                for sx in range(int(x0), min(w, int(x1 + 0.999999))):
                    wx = min(x1, sx + 1) - max(x0, sx)
                    if wx <= 0:
                        continue
                    k = wx * wy
                    i = (sy * w + sx) * 4
                    al = rgba[i + 3] / 255.0
                    acc[0] += rgba[i] * al * k
                    acc[1] += rgba[i + 1] * al * k
                    acc[2] += rgba[i + 2] * al * k
                    acc[3] += al * k
                    area += k
            o = (oy * size + ox) * 4
            if acc[3] > 0:
                for c in range(3):
                    out[o + c] = min(255, int(acc[c] / acc[3] + 0.5))
            out[o + 3] = min(255, int(acc[3] / area * 255 + 0.5)) if area else 0
    return bytes(out)


def png_to_icon(data):
    w, h, rgba = decode(data)
    return resize(w, h, rgba)
