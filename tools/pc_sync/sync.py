"""Sincronização pelo PC (ESPECIFICACAO.md, seções 9 e 11; M5).

Três passos, todos idempotentes:
  1. incorporar o journal.bin do plugin ao TROPHY.BIN (mesmas regras do gerenciador);
  2. identificar os jogos do Memory Stick pelo hash do RA e baixar conjuntos e ícones;
  3. enviar os troféus pendentes, só se o envio estiver ligado.
"""
import calendar
import os
import sys
import time

import ntfiles
import pngsmall
import pspgame
from raapi import NetError, RAError

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import ra_json_to_set  # noqa: E402  (mesmo conversor do M3, testado em tests/test_tools.py)

TEN_YEARS = 10 * 365 * 86400


def psp_now(now=None):
    """Segundos no formato do RTC do PSP: hora local tratada como UTC (sceRtcGetTime_t da hora local)."""
    t = time.time() if now is None else now
    return calendar.timegm(time.localtime(t))


def seconds_since(trophy, now_rtc):
    """Segundos desde o desbloqueio, ou 0 se o relógio não for confiável (seção 9)."""
    if trophy.flags & ntfiles.CLOCK_SUSPECT or trophy.unlock_rtc == 0:
        return 0
    s = now_rtc - trophy.unlock_rtc
    return s if 0 < s < TEN_YEARS else 0


def is_pending(t):
    return (t.game_id != 0 and t.ach_id not in (ntfiles.PLATINUM, ntfiles.RA_WARNING_ID)
            and not t.flags & (ntfiles.SYNCED | ntfiles.ASSISTED | ntfiles.REJECTED))


# --------------------------------------------------------------- conjuntos

def write_set(stick, patch, ra_hash):
    """Grava sets/<id>.set a partir do PatchData. Retorna (game_id, conquistas, badges)."""
    game_id, text, count = ra_json_to_set.convert(patch)
    if ra_hash:   # coloca o hash na linha G (o conversor do M3 usa "-")
        lines = text.split("\n")
        g = lines[1].split("\t")
        g[3] = ra_hash
        lines[1] = "\t".join(g)
        text = "\n".join(lines)
    os.makedirs(os.path.join(stick.common, "sets"), exist_ok=True)
    with open(os.path.join(stick.common, "sets", f"{game_id}.set"), "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    badges = sorted({line.split("\t")[5] for line in text.splitlines() if line.startswith("A\t")})
    return game_id, count, badges


def update_index(stick, entries):
    """entries: {serial: game_id}. Mantém as outras linhas do index.dat."""
    path = os.path.join(stick.common, "index.dat")
    text = ""
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            text = f.read()
    for serial, game_id in sorted(entries.items()):
        text = ra_json_to_set.update_index(text, serial, game_id, f"{game_id}.set")
    os.makedirs(stick.common, exist_ok=True)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text or "V\t1\n")


def download_game_icon(client, stick, game_id, patch, log):
    """icons/g<id>.raw, 36x36 como os das conquistas; o gerenciador mostra na lista de jogos."""
    out = os.path.join(stick.common, "icons", f"g{int(game_id)}.raw")
    if os.path.exists(out) and os.path.getsize(out) == pngsmall.ICON * pngsmall.ICON * 4:
        return 0
    try:
        raw = pngsmall.png_to_icon(client.game_icon_png(patch.get("ImageIcon", "")))
    except (NetError, RAError, pngsmall.PngError) as e:
        log(f"  ícone do jogo {game_id}: {e}")
        return 0
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f:
        f.write(raw)
    return 1


def download_icons(client, stick, badges, log):
    folder = os.path.join(stick.common, "icons")
    os.makedirs(folder, exist_ok=True)
    got = 0
    for b in badges:
        out = os.path.join(folder, f"{b}.raw")
        if os.path.exists(out) and os.path.getsize(out) == pngsmall.ICON * pngsmall.ICON * 4:
            continue
        try:
            raw = pngsmall.png_to_icon(client.badge_png(b))
        except (NetError, pngsmall.PngError) as e:
            log(f"  ícone {b}: {e}")
            continue
        with open(out, "wb") as f:
            f.write(raw)
        got += 1
    return got


def sync_games(client, stick, log, icons=True):
    """Identifica os jogos do cartão e baixa conjuntos e ícones. Retorna {game_id: hash}."""
    games, errors = pspgame.scan(stick.root)
    for path, err in errors:
        log(f"  {os.path.relpath(path, stick.root)}: {err}")
    index, hashes = {}, {}
    for g in games:
        name = g.title or g.serial
        try:
            gid = client.game_id(g.hash)
        except RAError as e:
            log(f"  {name}: {e}")
            continue
        if gid == 0:
            log(f"  {name} ({g.serial}, {g.hash}): sem conjunto no RA para este hash")
            continue
        try:
            patch = client.patch(gid, g.hash)
            gid, count, badges = write_set(stick, patch, g.hash)
        except ValueError as e:
            log(f"  {name}: {e}")
            continue
        index[g.serial] = gid
        hashes[gid] = g.hash
        n = download_icons(client, stick, badges, log) if icons else 0
        if icons:
            n += download_game_icon(client, stick, gid, patch, log)
        log(f"  {name} ({g.serial}): jogo {gid}, {count} conquistas, {n} ícones novos")
    if index:
        update_index(stick, index)
    return hashes


# ------------------------------------------------------------------- envio

class SyncResult:
    def __init__(self):
        self.sent = self.already = self.rejected = self.kept = 0
        self.stopped = ""


def send_pending(client, stick, trophies, hashes, log, now_rtc=None):
    """Envia os pendentes, do mais antigo ao mais novo, e grava as marcas (seção 9)."""
    res = SyncResult()
    now_rtc = psp_now() if now_rtc is None else now_rtc
    pending = sorted((t for t in trophies if is_pending(t)), key=lambda t: t.unlock_rtc)
    on_site = {}
    net_fail = 0
    for t in pending:
        if t.game_id not in on_site:
            try:
                on_site[t.game_id] = client.unlocks(t.game_id)
            except (RAError, NetError):
                on_site[t.game_id] = set()
        if t.ach_id in on_site[t.game_id]:
            t.flags |= ntfiles.SYNCED   # já conquistado no site: nada a enviar
            res.already += 1
            continue
        try:
            client.award(t.ach_id, hashes.get(t.game_id, ""), seconds_since(t, now_rtc))
            t.flags |= ntfiles.SYNCED
            res.sent += 1
            net_fail = 0
        except RAError as e:
            if e.code in ("invalid_credentials", "expired_token", "access_denied"):
                res.stopped = f"login inválido ou expirado ({e.code}): rode 'entrar' de novo"
                break
            if e.code == "not_found" or "not found" in str(e).lower():
                t.flags |= ntfiles.REJECTED   # conquista removida: o troféu continua valendo no PSP
                res.rejected += 1
            else:
                res.kept += 1
                log(f"  conquista {t.ach_id}: {e} (fica pendente)")
        except NetError as e:
            res.kept += 1
            net_fail += 1
            if net_fail >= 3:
                res.stopped = f"sem conexão com o RA ({e}); os pendentes ficam para a próxima"
                break
    if res.sent or res.already or res.rejected:
        stick.save_trophies(trophies)
    res.kept = sum(1 for t in pending if is_pending(t))
    return res


# ----------------------------------------------------------------- catálogo

HEX32 = set("0123456789abcdef")


def write_hashes(stick, md5_list):
    """hashes.dat: "H\t<md5>\t<id>", ordenado (formato em docs/FORMATOS.md)."""
    lines = ["V\t1"] + [f"H\t{h}\t{g}" for h, g in sorted(md5_list.items())
                         if len(h) == 32 and set(h) <= HEX32]
    os.makedirs(stick.common, exist_ok=True)
    tmp = os.path.join(stick.common, "hashes.tmp")
    with open(tmp, "w", encoding="ascii", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    os.replace(tmp, os.path.join(stick.common, "hashes.dat"))
    return len(lines) - 1


def sync_catalog(client, stick, log, refresh=False, pause=1.0, sleep=time.sleep):
    """Todos os conjuntos de PSP (só texto) para o cartão do usuário.

    Uma requisição por jogo, com pausa entre elas para não sobrecarregar o RA.
    Pode ser interrompido: na próxima vez, pula os .set que já existem (salvo refresh).
    """
    md5 = client.hash_library(41)
    n = write_hashes(stick, md5)
    log(f"  {n} hashes de jogos de PSP no catálogo")
    wanted = sorted(set(md5.values()))
    titles = {}
    try:
        for g in client.system_games(41):
            if int(g.get("NumAchievements") or 0) > 0:
                titles[int(g["ID"])] = g.get("Title", "")
        wanted = [g for g in wanted if g in titles]
    except (RAError, NetError, ValueError, KeyError):
        pass   # sem a lista, tenta todos os jogos com hash
    folder = os.path.join(stick.common, "sets")
    os.makedirs(folder, exist_ok=True)
    got = skipped = failed = 0
    for i, gid in enumerate(wanted):
        path = os.path.join(folder, f"{gid}.set")
        if not refresh and os.path.exists(path):
            skipped += 1
            continue
        try:
            write_set(stick, client.patch(gid), "")
            got += 1
        except (RAError, ValueError) as e:
            failed += 1
            log(f"  jogo {gid} {titles.get(gid, '')}: {e}")
        except NetError as e:
            log(f"  sem conexão ({e}); rode de novo para continuar de onde parou")
            break
        if (i + 1) % 25 == 0:
            log(f"  {i + 1}/{len(wanted)}...")
        sleep(pause)
    log(f"  conjuntos: {got} baixados, {skipped} já existiam, {failed} com erro")
    return got, skipped, failed
