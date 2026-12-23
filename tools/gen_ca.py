#!/usr/bin/env python3
"""Gera core/src/nt_ca_data.c com as autoridades raiz embutidas no gerenciador (D-043).

Uso: gen_ca.py <bundle no formato da Mozilla> <saída .c>

O bundle é o ca-certificates do sistema (cada certificado precedido de
"# <nome>"). Só entram as raízes que emitem para a Cloudflare, que serve
retroachievements.org, e duas de reserva. O CI confere a cadeia atual do RA
contra este conjunto (job "ca").
"""
import hashlib
import re
import sys

ROOTS = [
    "ISRG Root X1",                             # Let's Encrypt (RSA)
    "ISRG Root X2",                             # Let's Encrypt (ECDSA)
    "GTS Root R1",                              # Google Trust Services (RSA)
    "GTS Root R4",                              # Google Trust Services (ECDSA)
    "SSL.com Root Certification Authority RSA",
    "SSL.com Root Certification Authority ECC",
    "USERTrust RSA Certification Authority",    # Sectigo (reserva)
    "USERTrust ECC Certification Authority",
    "DigiCert Global Root G2",                  # reserva
]


def main(src, out):
    text = open(src, encoding="utf-8").read()
    found = {}
    for m in re.finditer(r"^# ([^\n]+)\n(-----BEGIN CERTIFICATE-----\n.+?\n-----END CERTIFICATE-----)", text, re.M | re.S):
        found.setdefault(m.group(1).strip(), m.group(2))
    missing = [n for n in ROOTS if n not in found]
    if missing:
        sys.exit("raízes ausentes no bundle: " + ", ".join(missing))
    pem = "".join(f"# {n}\n{found[n]}\n" for n in ROOTS)
    lines = ['/* Gerado por tools/gen_ca.py. Não editar. */',
             '#include "nt/nt_tls.h"',
             '',
             f'/* SHA-256 do texto: {hashlib.sha256(pem.encode()).hexdigest()} */',
             'const char nt_ca_roots_pem[] =']
    for line in pem.splitlines():
        lines.append(f'    "{line}\\n"')
    lines[-1] += ";"
    lines.append("const unsigned long nt_ca_roots_len = sizeof nt_ca_roots_pem;   /* com o terminador */")
    lines.append(f"const unsigned nt_ca_roots_count = {len(ROOTS)};")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    with open(out.rsplit(".", 1)[0] + ".pem", "w", encoding="ascii", newline="\n") as f:
        f.write(pem)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
