#!/usr/bin/env python3
"""Procura versões novas dos payloads de payloads.json e atualiza o catálogo.

Só troca uma entrada quando a versão é mais nova, existe exatamente um arquivo
com o mesmo padrão de nome, ele é um ELF e o SHA-256 confere com o do GitHub.
Payloads hospedados no próprio repositório são ignorados.
"""
import hashlib
import json
import os
import re
import sys
import time
import urllib.parse
import urllib.request

CATALOGO = "payloads.json"
MAX_BYTES = 200 * 1024 * 1024
URL_RE = re.compile(r"https://github\.com/([^/]+/[^/]+)/releases/download/([^/]+)/([^/]+)")
TAG_RE = re.compile(r"([vb]?)(\d+(?:\.\d+)*)([a-z]?)((?:-.+)?)")
PREVIA_RE = re.compile(r"alpha|beta|rc|pre", re.I)


def baixar(url, api=False):
    cab = {"User-Agent": "atualizar-catalogo"}
    if api:
        cab["Accept"] = "application/vnd.github+json"
        if os.environ.get("GITHUB_TOKEN"):
            cab["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
    for tentativa in range(3):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=cab), timeout=120) as r:
                dados = r.read(MAX_BYTES + 1)
            if len(dados) > MAX_BYTES:
                raise ValueError("arquivo grande demais")
            return dados
        except OSError:
            if tentativa == 2:
                raise
            time.sleep(5 * (tentativa + 1))


def ler_tag(tag):
    m = TAG_RE.fullmatch(tag)
    if not m:
        return None
    nums = [int(n) for n in m[2].split(".")]
    while len(nums) > 1 and nums[-1] == 0:
        nums.pop()
    return {"chave": (nums, m[3]), "numero": m[2] + m[3], "sufixo": m[4],
            "build": m[1] == "b"}


def padrao_arquivo(nome, numero_atual, numero_novo):
    """Mesmo nome, trocando a versão e o commit (hexadecimal com algum dígito)."""
    partes = re.split("(" + re.escape(numero_atual) + r"|(?<![0-9a-zA-Z])[0-9a-f]{7,40}(?![0-9a-zA-Z]))", nome)
    saida = ""
    for i, p in enumerate(partes):
        if i % 2 == 0:
            saida += re.escape(p)
        elif p == numero_atual:
            saida += re.escape(numero_novo)
        else:
            saida += "[0-9a-f]{7,40}"
    return re.compile(saida)


def verificar(p, dono, baixar=baixar):
    """Devolve (entrada nova ou None, aviso ou None)."""
    m = URL_RE.fullmatch(p["url"])
    if not m or m[1].split("/")[0].lower() == dono.lower():
        return None, None
    repo, tag, arquivo = m[1], urllib.parse.unquote(m[2]), urllib.parse.unquote(m[3])
    atual = ler_tag(tag)
    if not atual:
        return None, f"não entendi a versão atual ({tag})"
    releases = json.loads(baixar(f"https://api.github.com/repos/{repo}/releases?per_page=50", api=True))
    candidatos = []
    for r in releases:
        v = ler_tag(r["tag_name"])
        if not v or v["sufixo"] != atual["sufixo"] or v["build"] != atual["build"] or r.get("draft"):
            continue
        if r.get("prerelease") and not PREVIA_RE.search(atual["sufixo"]) and r["tag_name"] != tag:
            continue
        if v["chave"] >= atual["chave"]:
            candidatos.append((v["chave"], v, r))
    if not candidatos:
        return None, f"a versão {tag} não aparece mais nas releases"
    _, v, r = max(candidatos, key=lambda c: c[0])
    padrao = padrao_arquivo(arquivo, atual["numero"], v["numero"])
    achados = [a for a in r["assets"] if padrao.fullmatch(a["name"])]
    if len(achados) != 1:
        return None, f"{r['tag_name']}: {len(achados)} arquivos combinam com o nome esperado; confira à mão"
    a = achados[0]
    digest = (a.get("digest") or "").removeprefix("sha256:")
    if r["tag_name"] == tag and digest in ("", p["checksum"]):
        return None, None
    url = a["browser_download_url"]
    if not url.startswith(f"https://github.com/{repo}/releases/download/"):
        return None, f"link inesperado: {url}"
    dados = baixar(url)
    if dados[:4] != b"\x7fELF":
        return None, f"{r['tag_name']}: o arquivo não é um ELF"
    soma = hashlib.sha256(dados).hexdigest()
    if digest and digest != soma:
        return None, f"{r['tag_name']}: o checksum não confere"
    novo = dict(p)
    versao = r["tag_name"]
    if atual["sufixo"] and not p["version"].endswith(atual["sufixo"]):
        versao = versao.removesuffix(atual["sufixo"])
    novo.update(url=url, version=versao, checksum=soma, last_update=r["published_at"][:10])
    if "/HEAD/" not in p.get("details_url", ""):
        novo["details_url"] = p.get("details_url", "").replace(f"/{tag}/", f"/{r['tag_name']}/")
    if not p.get("details_url"):
        novo.pop("details_url", None)
    return novo, None


def main():
    dono = os.environ.get("GITHUB_REPOSITORY_OWNER", "cptlamarca")
    with open(CATALOGO, encoding="utf-8") as f:
        dados = json.load(f)
    mudancas = []
    for i, p in enumerate(dados["payloads"]):
        try:
            novo, aviso = verificar(p, dono)
        except Exception as e:  # um repositório fora do ar não pode parar os outros
            novo, aviso = None, f"erro: {e}"
        if aviso:
            print(f"::warning title={p['name']}::{aviso}")
        if novo:
            dados["payloads"][i] = novo
            mudancas.append(f"{p['name']} {novo['version']}")
            print(f"{p['name']}: {p['version']} -> {novo['version']}")
        elif not aviso:
            print(f"{p['name']}: {p['version']} ok")
    if mudancas:
        with open(CATALOGO, "w", encoding="utf-8") as f:
            f.write(json.dumps(dados, ensure_ascii=False, indent=2) + "\n")
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as f:
            f.write("mudancas=" + re.sub(r"[^\w .,+-]", "", ", ".join(mudancas)) + "\n")


if __name__ == "__main__":
    sys.exit(main())
