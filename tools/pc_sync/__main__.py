"""pc_sync - sincroniza os troféus do NTrophy com o RetroAchievements pelo PC.

Uso (com o Memory Stick ligado no PC, pelo USB ou leitor de cartão):
  python pc_sync <raiz do cartão> entrar          faz login e guarda o token (nunca a senha)
  python pc_sync <raiz do cartão> jogos           acha os jogos e baixa conjuntos e ícones
  python pc_sync <raiz do cartão> status          mostra os troféus e os pendentes
  python pc_sync <raiz do cartão> sincronizar     incorpora o journal, baixa conjuntos e,
                                                  com --enviar, manda os pendentes ao RA

Sem --enviar nada é mandado ao RA (modo somente local, ESPECIFICACAO.md, seção 12).
"""
import argparse
import getpass
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import ntfiles  # noqa: E402
import sync  # noqa: E402
from raapi import NetError, RAClient, RAError  # noqa: E402


def say(msg):
    print(msg, flush=True)


def need_login(client, prof):
    if not prof["user"] or not prof["token"]:
        say("Sem login. Rode primeiro: python pc_sync <cartão> entrar")
        return False
    client.user, client.token = prof["user"], prof["token"]
    return True


def main(argv=None, client=None):
    ap = argparse.ArgumentParser(prog="pc_sync", description="Sincroniza o NTrophy com o RetroAchievements.")
    ap.add_argument("raiz", help="raiz do Memory Stick (por exemplo E:\\ ou /media/PSP)")
    ap.add_argument("comando", choices=["entrar", "jogos", "status", "sincronizar"])
    ap.add_argument("--usuario", help="usuário do RA (entrar)")
    ap.add_argument("--enviar", action="store_true", help="manda os troféus pendentes ao RA")
    ap.add_argument("--sem-icones", action="store_true", help="não baixa os ícones")
    a = ap.parse_args(argv)

    if not os.path.isdir(os.path.join(a.raiz, "PSP")):
        say(f"{a.raiz} não parece ser um Memory Stick de PSP (falta a pasta PSP).")
        return 2
    stick = ntfiles.Stick(a.raiz)
    prof = ntfiles.read_profile(stick)
    client = client or RAClient()

    try:
        if a.comando == "entrar":
            user = a.usuario or input(f"Usuário do RetroAchievements [{prof['user']}]: ").strip() or prof["user"]
            password = getpass.getpass("Senha (não fica guardada): ")
            client.login(user, password=password)
            prof["user"], prof["token"] = client.user, client.token
            ntfiles.write_profile(stick, prof)
            say(f"Login ok como {client.user}. O token ficou no save do NTrophy.")
            return 0

        if a.comando == "status":
            trophies, source = stick.load()
            pend = [t for t in trophies if sync.is_pending(t)]
            say(f"{len(trophies)} troféus ({source}), {len(pend)} pendentes de envio.")
            for t in pend:
                say(f"  jogo {t.game_id} conquista {t.ach_id}")
            return 0

        if not need_login(client, prof):
            return 1

        if a.comando == "jogos":
            say("Procurando jogos no cartão...")
            sync.sync_games(client, stick, say, icons=not a.sem_icones)
            return 0

        # sincronizar
        trophies, added = stick.incorporate()
        say(f"Journal incorporado: {added} troféus novos, {len(trophies)} no total.")
        say("Procurando jogos e atualizando conjuntos...")
        hashes = sync.sync_games(client, stick, say, icons=not a.sem_icones)
        pend = sum(1 for t in trophies if sync.is_pending(t))
        if not a.enviar:
            say(f"{pend} troféus pendentes. Nada foi enviado (use --enviar depois da aprovação do RA).")
            return 0
        res = sync.send_pending(client, stick, trophies, hashes, say)
        say(f"Enviados: {res.sent}, já no site: {res.already}, recusados: {res.rejected}, "
            f"pendentes: {res.kept}.")
        if res.stopped:
            say(res.stopped)
            return 1
        return 0
    except RAError as e:
        say(f"O RetroAchievements recusou: {e}" + (f" ({e.code})" if e.code else ""))
        return 1
    except NetError as e:
        say(f"Sem conexão com o RetroAchievements: {e}")
        return 1


if __name__ == "__main__":
    sys.exit(main())
