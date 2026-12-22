"""Token do RA do pc_sync, guardado no PC e não no Memory Stick (docs/DECISOES.md, D-035).

Fica em <pasta do usuário>/.ntrophy/credenciais.json, com permissão só do dono
(0600 em Linux e macOS; no Windows, a pasta do usuário já é restrita a ele).
A senha nunca é guardada. Quem pegar o Memory Stick não leva o token do PC.
"""
import json
import os
import stat


def default_path():
    base = os.environ.get("NTROPHY_HOME") or os.path.join(os.path.expanduser("~"), ".ntrophy")
    return os.path.join(base, "credenciais.json")


def load(path=None):
    path = path or default_path()
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
        return {"user": str(data.get("user", "")), "token": str(data.get("token", ""))}
    except (OSError, ValueError):
        return {"user": "", "token": ""}


def save(user, token, path=None):
    path = path or default_path()
    os.makedirs(os.path.dirname(path), mode=0o700, exist_ok=True)
    tmp = path + ".tmp"
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, stat.S_IRUSR | stat.S_IWUSR)
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        json.dump({"user": user, "token": token}, f)
    os.replace(tmp, path)
    try:
        os.chmod(path, stat.S_IRUSR | stat.S_IWUSR)
    except OSError:
        pass


def forget(path=None):
    path = path or default_path()
    try:
        os.remove(path)
        return True
    except OSError:
        return False
