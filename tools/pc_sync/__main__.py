"""pc_sync: sem argumentos abre a interface no navegador; com argumentos, é o comando de terminal.

  python pc_sync                       interface no navegador (o mesmo que os executáveis)
  python pc_sync <raiz> <comando> ...  terminal (ver cli.py e LEIAME.md)
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))


def run():
    if sys.argv[1:] == ["--verificar"]:   # usado pelo CI: a página foi embutida no executável?
        import web
        print(f"ok: web.html com {len(web.load_page())} bytes")
        return 0
    if len(sys.argv) == 1:
        import web
        return web.serve()
    import cli
    return cli.main()


if __name__ == "__main__":
    sys.exit(run())
