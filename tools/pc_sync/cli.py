"""pc_sync - sincroniza os troféus do NTrophy com o RetroAchievements pelo PC.

Uso (com o Memory Stick ligado no PC, pelo USB ou leitor de cartão):
  python pc_sync <raiz do cartão> entrar          faz login e guarda o token no PC (nunca a senha)
  python pc_sync <raiz do cartão> sair            apaga o token do PC e do cartão
  python pc_sync <raiz do cartão> jogos           acha os jogos e baixa conjuntos e ícones
  python pc_sync <raiz do cartão> catalogo        baixa o texto de todos os conjuntos de PSP
                                                  (sem ícones); com --atualizar, baixa de novo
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

import credentials  # noqa: E402
import ntfiles  # noqa: E402
import sync  # noqa: E402
from raapi import NetError, RAClient, RAError  # noqa: E402


def _print(msg):
    print(msg, flush=True)


def need_login(client, cred, say):
    if not cred["user"] or not cred["token"]:
        say("Sem login. Rode primeiro: python pc_sync <cartão> entrar")
        return False
    client.user, client.token = cred["user"], cred["token"]
    return True


def wipe_card_token(stick, prof):
    """Versões antigas do pc_sync guardavam o token no cartão: apaga."""
    if prof["token"]:
        prof["token"] = ""
        ntfiles.write_profile(stick, prof)
        return True
    return False


def main(argv=None, client=None, say=None, password=None):
    """say: função de saída (padrão: print). password: senha do 'entrar' sem perguntar (interface web)."""
    say = say or _print
    ap = argparse.ArgumentParser(prog="pc_sync", description="Sincroniza o NTrophy com o RetroAchievements.")
    ap.add_argument("raiz", help="raiz do Memory Stick (por exemplo E:\\ ou /media/PSP)")
    ap.add_argument("comando", choices=["entrar", "sair", "jogos", "catalogo", "status", "sincronizar"])
    ap.add_argument("--usuario", help="usuário do RA (entrar)")
    ap.add_argument("--enviar", action="store_true", help="manda os troféus pendentes ao RA")
    ap.add_argument("--sem-icones", action="store_true", help="não baixa os ícones")
    ap.add_argument("--atualizar", action="store_true", help="catalogo: baixa de novo os que já existem")
    ap.add_argument("--pausa", type=float, default=1.0, help=argparse.SUPPRESS)
    ap.add_argument("--credenciais", help=argparse.SUPPRESS)   # caminho alternativo (testes)
    a = ap.parse_args(argv)

    if not os.path.isdir(os.path.join(a.raiz, "PSP")):
        say(f"{a.raiz} não parece ser um Memory Stick de PSP (falta a pasta PSP).")
        return 2
    stick = ntfiles.Stick(a.raiz)
    prof = ntfiles.read_profile(stick)
    cred = credentials.load(a.credenciais)
    client = client or RAClient()

    try:
        if a.comando == "entrar":
            default = cred["user"] or prof["user"]
            user = a.usuario or (default if password is not None else None) or input(f"Usuário do RetroAchievements [{default}]: ").strip() or default
            if password is None:
                password = getpass.getpass("Senha (não fica guardada): ")
            try:
                client.login(user, password=password)
            finally:
                password = None
            credentials.save(client.user, client.token, a.credenciais)
            if prof["user"].lower() != client.user.lower():
                ntfiles.forget_card_secrets(prof)  # o login do PSP era de outra conta
            prof["user"] = client.user            # o cartão só guarda o nome, para o gerenciador mostrar
            prof["token"] = ""
            ntfiles.write_profile(stick, prof)
            say(f"Login ok como {client.user}. O token ficou só neste PC ({credentials.default_path() if not a.credenciais else a.credenciais}).")
            return 0

        if a.comando == "sair":
            removed = credentials.forget(a.credenciais)
            wiped = ntfiles.forget_card_secrets(prof)
            if wiped:
                ntfiles.write_profile(stick, prof)
            say("Token apagado deste PC." if removed else "Não havia token neste PC.")
            if wiped:
                say("Também apaguei um token antigo que estava no Memory Stick.")
            say("Para invalidar o token em todos os lugares, troque a senha no site do RetroAchievements.")
            return 0

        if a.comando == "status":
            trophies, source = stick.load()
            pend = [t for t in trophies if sync.is_pending(t)]
            say(f"{len(trophies)} troféus ({source}), {len(pend)} pendentes de envio.")
            for t in pend:
                say(f"  jogo {t.game_id} conquista {t.ach_id}")
            return 0

        if wipe_card_token(stick, prof):
            say("Apaguei um token antigo que estava no Memory Stick (agora ele fica só no PC).")
        if not need_login(client, cred, say):
            return 1

        if a.comando == "catalogo":
            say("Baixando o catálogo de conjuntos de PSP (só texto; uma requisição por segundo)...")
            sync.sync_catalog(client, stick, say, refresh=a.atualizar, pause=a.pausa)
            say("Os jogos do catálogo são reconhecidos pelo plugin sem precisar rodar 'jogos'.")
            return 0

        if a.comando == "jogos":
            say("Procurando jogos no cartão...")
            sync.sync_games(client, stick, say, icons=not a.sem_icones)
            return 0

        # sincronizar
        trophies, added = stick.incorporate()
        say(f"Journal incorporado: {added} troféus novos, {len(trophies)} no total.")
        if stick.identified:   # jogos que o plugin reconheceu pelo hash do catálogo
            sync.update_index(stick, stick.identified)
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
