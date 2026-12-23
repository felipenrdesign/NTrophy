#!/usr/bin/env python3
"""TLS do gerenciador (core/src/nt_tls.c) contra um servidor TLS 1.2 local.

Uso: test_tls.py <tls_cli>

Certificados de teste em tests/net (make_certs.c): CA RSA e servidor ECDSA
P-256 "localhost", válidos de 2025 a 2099. A hora passada ao cliente simula o
relógio do PSP.
"""
import os
import socket
import ssl
import subprocess
import sys
import threading
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
NET = os.path.join(HERE, "net")
CLI = None
NOW = 1766400000            # 22/12/2025
BODY = b'{"Success":true,"GameID":0}'


class Server:
    def __init__(self, chunked=False):
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.minimum_version = ctx.maximum_version = ssl.TLSVersion.TLSv1_2
        ctx.load_cert_chain(os.path.join(NET, "leaf.pem"), os.path.join(NET, "leaf.key"))
        self.ctx, self.chunked, self.requests = ctx, chunked, []
        self.sock = socket.socket()
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen(4)
        self.port = self.sock.getsockname()[1]
        threading.Thread(target=self.loop, daemon=True).start()

    def loop(self):
        while True:
            try:
                raw, _ = self.sock.accept()
            except OSError:
                return
            try:
                with self.ctx.wrap_socket(raw, server_side=True) as s:
                    data = b""
                    while b"\r\n\r\n" not in data:
                        part = s.recv(4096)
                        if not part:
                            break
                        data += part
                    head, _, rest = data.partition(b"\r\n\r\n")
                    n = int([l.split(b":")[1] for l in head.split(b"\r\n") if l.lower().startswith(b"content-length")][0])
                    while len(rest) < n:
                        rest += s.recv(4096)
                    self.requests.append((head, rest))
                    if self.chunked:
                        body = b"".join(b"%x\r\n%s\r\n" % (len(BODY[i:i + 5]), BODY[i:i + 5]) for i in range(0, len(BODY), 5))
                        s.sendall(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n" + body + b"0\r\n\r\n")
                    else:
                        s.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % len(BODY) + BODY)
            except (ssl.SSLError, OSError):
                pass   # o cliente recusou o certificado: esperado em alguns testes

    def close(self):
        self.sock.close()


def run(port, ca, host="localhost", now=NOW, limit=None):
    args = [CLI, str(port), ca, host, str(now)] + ([str(limit)] if limit else [])
    out = subprocess.run(args, capture_output=True, text=True, timeout=30).stdout
    return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)


class TlsTest(unittest.TestCase):
    def setUp(self):
        self.srv = Server()
        self.ca = os.path.join(NET, "ca.pem")

    def tearDown(self):
        self.srv.close()

    def test_ok(self):
        r = run(self.srv.port, self.ca)
        self.assertEqual(r["open"], "0", r)
        self.assertEqual(r["http"], "0")
        self.assertEqual(r["status"], "200")
        self.assertEqual(r["corpo"], BODY.decode())
        self.assertIn("ECDHE-ECDSA", r["suite"])
        self.assertIn("NTrophy Teste CA", r["raiz"])
        self.assertEqual(r["vazamento"], "0")
        head, body = self.srv.requests[0]
        self.assertTrue(head.startswith(b"POST /dorequest.php HTTP/1.1\r\nHost: localhost\r\n"))
        self.assertEqual(body, b"r=gameid&m=00000000000000000000000000000000")
        print(f"\n  pico de memória do TLS: {int(r['pico']) // 1024} KB "
              f"(handshake {int(r['pico_handshake']) // 1024} KB)", file=sys.stderr)
        self.assertLess(int(r["pico"]), 160 * 1024)

    def test_chunked(self):
        self.srv.close()
        self.srv = Server(chunked=True)
        r = run(self.srv.port, self.ca)
        self.assertEqual((r["open"], r["http"], r["corpo"]), ("0", "0", BODY.decode()))

    def refused(self, r):
        self.assertNotEqual(r["open"], "0", r)
        self.assertNotIn("http", r)          # nada foi enviado
        self.assertEqual(r["vazamento"], "0")
        self.assertEqual(self.srv.requests, [])

    def test_wrong_host(self):
        r = run(self.srv.port, self.ca, host="retroachievements.org")
        self.refused(r)
        self.assertEqual(r["erro"], "certificado do servidor recusado")

    def test_untrusted_ca(self):
        self.refused(run(self.srv.port, os.path.join(NET, "outra.pem")))

    def test_embedded_roots_reject_test_ca(self):
        r = run(self.srv.port, "-")
        self.refused(r)
        self.assertEqual(r["raizes"], "9")

    def test_expired_by_clock(self):
        r = run(self.srv.port, self.ca, now=3786912000)   # 01/01/2090: ainda vale
        self.assertEqual(r["open"], "0", r)
        self.srv.requests.clear()
        self.refused(run(self.srv.port, self.ca, now=3818448000))    # 2091: o certificado venceu
        self.srv.requests.clear()
        self.refused(run(self.srv.port, self.ca, now=1740000000))    # 02/2025: ainda não vale
        r = run(self.srv.port, self.ca, now=946684800)               # 2000: relógio implausível
        self.assertEqual(r["erro"], "relogio do PSP fora de 2025 a 2099")

    def test_bad_ca_file(self):
        bad = os.path.join(NET, "leaf.key")
        r = run(self.srv.port, bad)
        self.assertEqual(r["erro"], "certificados raiz ilegiveis (cacert.pem?)")

    def test_memory_limit(self):
        r = run(self.srv.port, self.ca, limit=20 * 1024)
        self.assertNotEqual(r["open"], "0")
        self.assertEqual(r["vazamento"], "0")


if __name__ == "__main__":
    CLI = sys.argv[1]
    unittest.main(argv=sys.argv[:1])
