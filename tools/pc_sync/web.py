"""Interface no navegador para o pc_sync (docs/DECISOES.md, D-041).

Um servidor HTTP só em 127.0.0.1, numa porta livre, que serve uma página e
roda os mesmos comandos do terminal (main de cli.py), um por vez.

Segurança:
  - escuta só no loopback; nada da rede local alcança o servidor;
  - toda chamada /api exige o token aleatório da sessão no cabeçalho
    X-NT-Token. Outro site aberto no navegador não sabe o token e não
    consegue mandar comandos (CSRF);
  - o cabeçalho Host precisa ser 127.0.0.1:<porta> ou localhost:<porta>,
    contra DNS rebinding;
  - a senha só passa pela memória até o login; não vai para o log nem para
    a linha de comando.
"""
import http.server
import json
import os
import secrets
import string
import sys
import threading
import webbrowser

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

COMMANDS = ("entrar", "sair", "jogos", "catalogo", "status", "sincronizar")
MAX_BODY = 4096
MAX_LINES = 5000


def find_cards():
    """Pastas que parecem raiz de um Memory Stick (têm a pasta PSP)."""
    found = []
    if os.name == "nt":
        for letter in string.ascii_uppercase:
            root = f"{letter}:\\"
            if os.path.isdir(os.path.join(root, "PSP")):
                found.append(root)
        return found
    bases = ["/Volumes", "/media", "/run/media", "/mnt"]
    user = os.environ.get("USER", "")
    if user:
        bases += [f"/media/{user}", f"/run/media/{user}"]
    for base in bases:
        try:
            names = sorted(os.listdir(base))
        except OSError:
            continue
        for n in names:
            root = os.path.join(base, n)
            if os.path.isdir(os.path.join(root, "PSP")) and root not in found:
                found.append(root)
    return found


class Session:
    """Um comando por vez, com a saída guardada para a página buscar."""

    def __init__(self, client_factory, cred_path=None):
        self.client_factory = client_factory
        self.cred_path = cred_path
        self.lock = threading.Lock()
        self.lines = []
        self.running = False
        self.code = None

    def say(self, msg):
        with self.lock:
            self.lines.append(str(msg))
            if len(self.lines) > MAX_LINES:
                del self.lines[:len(self.lines) - MAX_LINES]

    def start(self, root, command, user="", password=None, send=False):
        import cli
        argv = [root, command]
        if command == "entrar" and user:
            argv += ["--usuario", user]
        if command == "sincronizar" and send:
            argv.append("--enviar")
        if self.cred_path:
            argv += ["--credenciais", self.cred_path]
        with self.lock:
            if self.running:
                return False
            self.running, self.code = True, None
            self.lines.append(f"> {command}" + (" --enviar" if send and command == "sincronizar" else ""))

        def work():
            code = 1
            try:
                code = cli.main(argv, client=self.client_factory(), say=self.say,
                                password=password if command == "entrar" else None)
            except SystemExit as e:   # argparse
                code = e.code if isinstance(e.code, int) else 2
            except Exception as e:   # nunca derruba o servidor
                self.say(f"Erro inesperado: {type(e).__name__}: {e}")
            with self.lock:
                self.running, self.code = False, code
        threading.Thread(target=work, daemon=True).start()
        return True

    def read(self, start):
        with self.lock:
            start = max(0, min(start, len(self.lines)))
            return {"lines": self.lines[start:], "next": len(self.lines),
                    "running": self.running, "code": self.code}


def make_handler(session, token, port_ref, page):
    class Handler(http.server.BaseHTTPRequestHandler):
        server_version = "NTrophy"
        sys_version = ""

        def log_message(self, *a):   # sem log de acesso (a senha passa por aqui)
            pass

        def _host_ok(self):
            host = self.headers.get("Host", "")
            return host in (f"127.0.0.1:{port_ref[0]}", f"localhost:{port_ref[0]}")

        def _send(self, status, body, ctype="application/json; charset=utf-8"):
            data = body if isinstance(body, bytes) else json.dumps(body).encode()
            self.send_response(status)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Content-Security-Policy",
                             "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
                             "connect-src 'self'; frame-ancestors 'none'")
            self.end_headers()
            self.wfile.write(data)

        def _api_ok(self):
            if not self._host_ok():
                self._send(403, {"erro": "host"})
                return False
            if not secrets.compare_digest(self.headers.get("X-NT-Token", ""), token):
                self._send(403, {"erro": "token"})
                return False
            return True

        def do_GET(self):
            if not self._host_ok():
                return self._send(403, {"erro": "host"})
            path, _, query = self.path.partition("?")
            if path == "/":
                return self._send(200, page, "text/html; charset=utf-8")
            if not self._api_ok():
                return
            if path == "/api/cards":
                return self._send(200, {"cards": find_cards()})
            if path == "/api/log":
                start = 0
                for part in query.split("&"):
                    if part.startswith("from="):
                        try:
                            start = int(part[5:])
                        except ValueError:
                            pass
                return self._send(200, session.read(start))
            self._send(404, {"erro": "caminho"})

        def do_POST(self):
            if not self._api_ok():
                return
            n = int(self.headers.get("Content-Length") or 0)
            if n < 0 or n > MAX_BODY:
                return self._send(413, {"erro": "tamanho"})
            try:
                body = json.loads(self.rfile.read(n) or b"{}")
            except ValueError:
                return self._send(400, {"erro": "json"})
            if self.path == "/api/run":
                cmd = body.get("comando")
                root = str(body.get("raiz") or "")
                if cmd not in COMMANDS or not root:
                    return self._send(400, {"erro": "comando ou cartão"})
                ok = session.start(root, cmd, user=str(body.get("usuario") or ""),
                                   password=body.get("senha") if isinstance(body.get("senha"), str) else None,
                                   send=bool(body.get("enviar")))
                body = None   # a senha sai da memória
                return self._send(200 if ok else 409, {"ok": ok})
            if self.path == "/api/quit":
                self._send(200, {"ok": True})
                threading.Thread(target=self.server.shutdown, daemon=True).start()
                return
            self._send(404, {"erro": "caminho"})

    return Handler


def load_page():
    here = os.path.dirname(os.path.abspath(__file__))
    base = getattr(sys, "_MEIPASS", here)   # dentro do executável do PyInstaller
    for folder in (here, base):
        p = os.path.join(folder, "web.html")
        if os.path.exists(p):
            with open(p, "rb") as f:
                return f.read()
    raise FileNotFoundError("web.html")


def start_server(client_factory=None, cred_path=None, port=0):
    """Sobe o servidor numa thread. Retorna (servidor, url, token, sessão)."""
    if client_factory is None:
        from raapi import RAClient
        client_factory = RAClient
    token = secrets.token_urlsafe(24)
    session = Session(client_factory, cred_path)
    port_ref = [0]
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", port),
                                            make_handler(session, token, port_ref, load_page()))
    port_ref[0] = httpd.server_address[1]
    url = f"http://127.0.0.1:{port_ref[0]}/#t={token}"
    thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    thread.start()
    httpd.nt_thread = thread
    return httpd, url, token, session


def serve():
    httpd, url, _, _ = start_server()
    print("NTrophy: sincronização pelo PC", flush=True)
    print(f"Abrindo no navegador: {url}", flush=True)
    print("Se o navegador não abrir, copie o endereço acima. Para sair, feche esta janela "
          "ou clique em 'Fechar o programa' na página.", flush=True)
    try:
        webbrowser.open(url)
    except Exception:
        pass
    try:
        while httpd.nt_thread.is_alive():   # termina com Sair na página
            httpd.nt_thread.join(0.5)
    except KeyboardInterrupt:
        httpd.shutdown()
    httpd.server_close()
    return 0
