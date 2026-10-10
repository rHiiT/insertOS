"""SteamGridDB falso para testar a busca de capas do launcher sem internet nem chave.

Serve a API v2 (so o que o launcher usa) e um "CDN" com PNGs gerados na hora:

  /api/v2/search/autocomplete/<nome>  jogos encontrados
  /api/v2/grids/game/<id>?dimensions= capas do jogo (quadradas, verticais 2:3 ou largas no GBA)
  /api/v2/icons/game/<id>             icones do jogo (quadrados)
  /api/v2/heroes/game/<id>?dimensions= herois do jogo (banners largos, para o GBA)
  /cdn/grid/<id>-<n>-<l>x<a>.png      imagem de uma capa

Regras para testar cada caminho do launcher:
  - chave: qualquer uma passa, menos RECUSADA (abaixo), que da 401 (a chave real do
    simulador serve: o servidor falso nao a guarda nem a mostra)
  - "Tetris" devolve varios jogos, nenhum com o mesmo nome: o launcher mostra a lista
  - nome com "Alleyway" acha o jogo, mas sem capas (404)
  - nome com "Kirby" so tem capas verticais 2:3, sem grades quadradas nem icones: GB e GBC caem na reserva
  - nome com "Wario" so tem capas quadradas (sem verticais): o cartucho insert cai na reserva
  - nome com "Shantae" nao acha nada
  - qualquer outro nome acha o proprio jogo (e um "Deluxe"): o launcher vai direto as capas

Uso: python3 -I tools/simulador/sgdb_falso.py [--porta 8765] [--atraso 0.5] [--cair-apos 10]
(--cair-apos N: depois de N pedidos, fecha a conexao sem responder, como a rede caindo no meio)
Depois: INSERT_SGDB_BASE=http://127.0.0.1:8765/api/v2 INSERT_SGDB_CDN=http://127.0.0.1:8765/cdn/
e qualquer chave em <INSERT_DADOS>/steamgriddb.key (ver README.md).
"""

import argparse
import json
import re
import struct
import sys
import time
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlparse

RECUSADA = "chave-recusada"
CAPAS_POR_JOGO = 4
TETRIS = ["Tetris Ultimate", "Tetris 2", "Tetris Attack", "Tetris DX", "Tetris Worlds", "Tetris Blast", "Tetris Party"]


def ident(nome):
    return zlib.crc32(nome.encode()) % 900000 + 1000


NOMES = {}  # id -> nome, para as capas saberem de que jogo sao


def buscar(termo):
    if "shantae" in termo.lower():
        return []
    if termo.lower() == "tetris":
        nomes = TETRIS
    else:
        nomes = [termo, termo + " Deluxe"]
    jogos = []
    for i, nome in enumerate(nomes):
        NOMES[ident(nome)] = nome
        jogos.append({"id": ident(nome), "name": nome, "release_date": 631152000 + i * 86400 * 400, "verified": True})
    return jogos


def png(largura, altura, pixel):
    """PNG RGB de verdade (zlib), sem dependencias."""
    linhas = bytearray()
    for y in range(altura):
        linhas.append(0)
        for x in range(largura):
            linhas.extend(pixel(x, y))

    def bloco(tipo, dados):
        corpo = tipo + dados
        return struct.pack(">I", len(dados)) + corpo + struct.pack(">I", zlib.crc32(corpo) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", largura, altura, 8, 2, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + bloco(b"IHDR", ihdr) + bloco(b"IDAT", zlib.compress(bytes(linhas), 6)) + bloco(b"IEND", b"")


# Cada capa de um jogo tem um desenho diferente na cor do jogo: da para ver
# na tela que esquerda/direita troca a capa.
def capa(id_jogo, n, largura, altura):
    h = zlib.crc32(str(id_jogo).encode())
    base = ((h >> 16) & 0xFF, (h >> 8) & 0xFF, h & 0xFF)
    claro = tuple(min(255, c + 110) for c in base)
    escuro = tuple(c // 3 for c in base)
    passo = max(8, largura // 16)

    def pixel(x, y):
        if x < passo // 2 or y < passo // 2 or x >= largura - passo // 2 or y >= altura - passo // 2:
            return escuro  # moldura
        if n == 0:  # listras diagonais
            return claro if (x + y) // passo % 2 else base
        if n == 1:  # xadrez
            return claro if (x // passo + y // passo) % 2 else base
        if n == 2:  # degrade vertical
            t = y / altura
            return tuple(int(b + (c - b) * t) for b, c in zip(base, claro))
        cx, cy = largura / 2, altura / 2  # alvo
        d = ((x - cx) ** 2 + (y - cy) ** 2) ** 0.5
        return claro if int(d // passo) % 2 else base

    return png(largura, altura, pixel)


CACHE = {}


class Api(BaseHTTPRequestHandler):
    atraso = 0.0
    cair_apos = 0
    pedidos = 0

    def responder(self, codigo, corpo, tipo="application/json"):
        if isinstance(corpo, (dict, list)):
            corpo = json.dumps(corpo).encode()
        self.send_response(codigo)
        self.send_header("Content-Type", tipo)
        self.send_header("Content-Length", str(len(corpo)))
        self.end_headers()
        self.wfile.write(corpo)

    def do_GET(self):
        time.sleep(self.atraso)
        Api.pedidos += 1
        if self.cair_apos and Api.pedidos > self.cair_apos:
            self.close_connection = True  # sem resposta: o curl sai com erro 52
            return
        url = urlparse(self.path)
        if url.path.startswith("/api/v2/"):
            auth = self.headers.get("Authorization", "")
            if not auth.startswith("Bearer ") or len(auth) <= 7 or auth == "Bearer " + RECUSADA:
                return self.responder(401, {"success": False, "errors": ["Invalid API key"]})
            m = re.fullmatch(r"/api/v2/search/autocomplete/(.+)", url.path)
            if m:
                return self.responder(200, {"success": True, "data": buscar(unquote(m.group(1)))})
            m = re.fullmatch(r"/api/v2/(grids|icons|heroes)/game/(\d+)", url.path)
            if m:
                tipo_imagem, id_jogo = m.group(1), int(m.group(2))
                if "alleyway" in NOMES.get(id_jogo, "").lower():
                    return self.responder(404, {"success": False, "errors": ["Game not found"]})
                dims = parse_qs(url.query).get("dimensions", ["512x512"])[0].split(",")
                if tipo_imagem == "icons":  # icones: sempre quadrados, sem filtro de dimensao
                    dims = ["256x256"]
                dim = dims[0]
                nome_jogo = NOMES.get(id_jogo, "").lower()
                quadrada, vertical = dim.split("x")[0] == dim.split("x")[1], dim == "600x900"
                if ("kirby" in nome_jogo and quadrada) or ("wario" in nome_jogo and vertical):
                    return self.responder(404, {"success": False, "errors": ["Game not found"]})
                base = f"http://{self.headers.get('Host')}/cdn/grid/"
                grades = [
                    {
                        "id": id_jogo * 10 + n,
                        "style": "alternate",
                        "mime": "image/png",
                        "width": int(dim.split("x")[0]),
                        "url": f"{base}{id_jogo}-{n}-{dim}.png",
                        "thumb": f"{base}{id_jogo}-{n}-{dim}.jpg",  # como no CDN real: miniatura em JPEG
                        "author": {"name": f"Autor {n + 1}"},
                    }
                    for n in range(CAPAS_POR_JOGO)
                ]
                return self.responder(200, {"success": True, "data": grades})
            return self.responder(404, {"success": False})
        m = re.fullmatch(r"/cdn/grid/(\d+)-(\d+)-(\d+)x(\d+)\.png", url.path)
        if m:
            chave = m.groups()
            if chave not in CACHE:
                largura, altura = int(chave[2]), int(chave[3])
                reduz = max(1, max(largura, altura) // 640)  # PNG em Python puro: capas grandes ficam menores
                CACHE[chave] = capa(int(chave[0]), int(chave[1]), largura // reduz, altura // reduz)
            return self.responder(200, CACHE[chave], "image/png")
        self.responder(404, b"nao encontrado", "text/plain")

    def log_message(self, formato, *args):
        sys.stderr.write("[sgdb falso] " + formato % args + "\n")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--porta", type=int, default=8765)
    p.add_argument("--atraso", type=float, default=0.0, help="segundos antes de cada resposta (rede lenta)")
    p.add_argument("--cair-apos", type=int, default=0, help="depois de N pedidos, para de responder")
    a = p.parse_args()
    Api.atraso = a.atraso
    Api.cair_apos = a.cair_apos
    servidor = ThreadingHTTPServer(("127.0.0.1", a.porta), Api)
    print(f"SteamGridDB falso em http://127.0.0.1:{a.porta} (chave recusada: {RECUSADA})", flush=True)
    servidor.serve_forever()


if __name__ == "__main__":
    main()
