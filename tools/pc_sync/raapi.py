"""Cliente do RetroAchievements, com os mesmos pedidos que o rcheevos monta.

Referências (third_party/rcheevos, v12.5.0):
  - endpoint: https://retroachievements.org/dorequest.php (src/rapi/rc_api_common.c:12, 1441)
  - login2 (u, p ou t): src/rapi/rc_api_user.c:13-40; resposta User, Token, Score
  - gameid (m = hash): src/rapi/rc_api_runtime.c:15-60
  - patch (u, t, g, m): src/rapi/rc_api_runtime.c:73-300; PatchData.Achievements[]
    com ID, Title, Description, Flags, Points, MemAddr, BadgeName
  - awardachievement (u, t, a, h, m, o, v): src/rapi/rc_api_runtime.c:626-675; v = MD5 de
    "<a><u><h>" e, com o, mais "<a><o>"; "User already has" conta como sucesso (:706-715)
  - unlocks (u, t, g, h): src/rapi/rc_api_user.c:224-250; UserUnlocks[]
  - códigos de erro: invalid_credentials, expired_token, access_denied, not_found
    (src/rapi/rc_api_common.c:305-335)
  - ícones: https://media.retroachievements.org/Badge/<badge>.png (rc_api_common.c:13, 1587-1590)
Só stdlib (urllib), para rodar sem instalar nada.
"""
import hashlib
import json
import time
import urllib.error
import urllib.parse
import urllib.request

HOST = "https://retroachievements.org"
IMAGE_HOST = "https://media.retroachievements.org"
VERSION = "0.0.1"
USER_AGENT = f"NTrophy/{VERSION} (PSP; pc_sync; rcheevos/12.5.0)"


class RAError(Exception):
    """Erro do servidor. code: invalid_credentials, expired_token, access_denied, not_found ou ''."""

    def __init__(self, message, code=""):
        super().__init__(message)
        self.code = code


class NetError(Exception):
    """Falha de rede ou de HTTP: tentar de novo depois."""


class RAClient:
    def __init__(self, host=HOST, image_host=IMAGE_HOST, timeout=30, retries=3, sleep=time.sleep):
        self.host, self.image_host = host.rstrip("/"), image_host.rstrip("/")
        self.timeout, self.retries, self.sleep = timeout, retries, sleep
        self.user, self.token = "", ""

    # ------------------------------------------------------------ transporte

    def _post(self, params):
        data = urllib.parse.urlencode(params).encode()
        req = urllib.request.Request(self.host + "/dorequest.php", data=data,
                                     headers={"User-Agent": USER_AGENT,
                                              "Content-Type": "application/x-www-form-urlencoded"})
        last = None
        for attempt in range(self.retries):
            try:
                with urllib.request.urlopen(req, timeout=self.timeout) as r:
                    body = r.read()
                break
            except urllib.error.HTTPError as e:
                body = e.read()
                if e.code < 500 and body:   # 4xx com JSON: erro do servidor, não de rede
                    break
                last = e
            except (urllib.error.URLError, TimeoutError, OSError) as e:
                last = e
            if attempt + 1 < self.retries:
                self.sleep(2 ** attempt)    # 1 s, 2 s, 4 s (seção 9: espera crescente)
        else:
            raise NetError(str(last))
        try:
            obj = json.loads(body.decode("utf-8"))
        except (ValueError, UnicodeDecodeError):
            raise NetError("resposta não é JSON")
        if not obj.get("Success", False):
            raise RAError(obj.get("Error") or "erro do servidor", obj.get("Code") or "")
        return obj

    def get_bytes(self, url):
        req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
        try:
            with urllib.request.urlopen(req, timeout=self.timeout) as r:
                return r.read()
        except (urllib.error.URLError, TimeoutError, OSError) as e:
            raise NetError(str(e))

    # --------------------------------------------------------------- pedidos

    def login(self, user, password=None, token=None):
        p = {"r": "login2", "u": user}
        if password:
            p["p"] = password
        else:
            p["t"] = token
        obj = self._post(p)
        self.user, self.token = obj.get("User") or user, obj["Token"]
        return obj

    def game_id(self, ra_hash):
        return int(self._post({"r": "gameid", "m": ra_hash}).get("GameID") or 0)

    def patch(self, game_id, ra_hash=""):
        p = {"r": "patch", "u": self.user, "t": self.token, "g": game_id}
        if ra_hash:
            p["m"] = ra_hash
        return self._post(p)["PatchData"]

    def unlocks(self, game_id):
        obj = self._post({"r": "unlocks", "u": self.user, "t": self.token, "g": game_id, "h": 0})
        return set(int(x) for x in obj.get("UserUnlocks") or [])

    @staticmethod
    def award_signature(ach_id, user, hardcore, seconds):
        s = f"{ach_id}{user}{1 if hardcore else 0}"
        if seconds:
            s += f"{ach_id}{seconds}"
        return hashlib.md5(s.encode()).hexdigest()

    def award(self, ach_id, ra_hash="", seconds=0):
        """Envia um desbloqueio (sempre softcore). Retorna a resposta; "já tinha" conta como sucesso."""
        p = {"r": "awardachievement", "u": self.user, "t": self.token, "a": ach_id, "h": 0}
        if ra_hash:
            p["m"] = ra_hash
        if seconds:
            p["o"] = seconds
        p["v"] = self.award_signature(ach_id, self.user, False, seconds)
        try:
            return self._post(p)
        except RAError as e:
            if str(e).startswith("User already has"):
                return {"Success": True, "AlreadyHad": True}
            raise

    def badge_png(self, badge):
        return self.get_bytes(f"{self.image_host}/Badge/{badge}.png")
