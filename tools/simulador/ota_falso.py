"""GitHub falso para testar a atualizacao pelo console (OTA) sem internet.

Serve, por HTTPS com o certificado passado em --cert/--chave:

  /repos/rHiiT/insertOS/releases       lista de releases (como a API v3)
  /download/<tag>/insertOS-<tag>.zip   redireciona (302) para /objetos/..., como o GitHub
  /objetos/<tag>/insertOS-<tag>.zip    o zip (bytes pseudoaleatorios), com Range

Releases: v0.3.0 (estavel), v0.4.0-beta.1 (beta) e um rascunho v9.9.9. O
sha256 de cada zip vai no campo "digest" do asset, como no GitHub.

Modos, para cada caminho do console:
  --cair-a-cada N  cada resposta do zip manda no maximo N bytes e fecha (rede caindo)
  --sem-range      ignora o Range e manda o zip inteiro com 200
  --hash-errado    anuncia um sha256 que nao bate com o zip
  --limite         a lista responde 403 (limite de consultas da API)
  --tamanho B      bytes de cada zip (padrao 3 MB)

Uso: python3 -I tools/simulador/ota_falso.py --cert c.pem --chave k.pem [--porta 8766]
Depois: INSERT_OTA_API=https://127.0.0.1:8766/repos/rHiiT/insertOS e o c.pem
como pacote de CAs (tools/simulador/ota_teste.sh faz tudo isso).
"""

import argparse
import hashlib
import json
import random
import re
import ssl
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

RELEASES = [
    {"tag": "v9.9.9", "pre": False, "rascunho": True},
    {"tag": "v0.4.0-beta.1", "pre": True, "rascunho": False},
    {"tag": "v0.3.0", "pre": False, "rascunho": False},
]


def gerar_zip(tag, tamanho):
    gerador = random.Random(tag)
    return gerador.randbytes(tamanho)


def principal():
    ap = argparse.ArgumentParser()
    ap.add_argument("--porta", type=int, default=8766)
    ap.add_argument("--cert", required=True)
    ap.add_argument("--chave", required=True)
    ap.add_argument("--tamanho", type=int, default=3 << 20)
    ap.add_argument("--cair-a-cada", type=int, default=0)
    ap.add_argument("--sem-range", action="store_true")
    ap.add_argument("--hash-errado", action="store_true")
    ap.add_argument("--limite", action="store_true")
    args = ap.parse_args()

    zips = {r["tag"]: gerar_zip(r["tag"], args.tamanho) for r in RELEASES}
    base = f"https://127.0.0.1:{args.porta}"

    def lista():
        saida = []
        for r in RELEASES:
            nome = f"insertOS-{r['tag']}.zip"
            sha = hashlib.sha256(zips[r["tag"]]).hexdigest()
            if args.hash_errado:
                sha = "0" * 64
            saida.append({
                "tag_name": r["tag"],
                "draft": r["rascunho"],
                "prerelease": r["pre"],
                "body": f"Notas da {r['tag']}",
                "assets": [{
                    "name": nome,
                    "size": len(zips[r["tag"]]),
                    "digest": f"sha256:{sha}",
                    "browser_download_url": f"{base}/download/{r['tag']}/{nome}",
                }],
            })
        return json.dumps(saida).encode()

    class Tratador(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, fmt, *a):
            sys.stderr.write("ota_falso: " + fmt % a + "\n")

        def responder(self, codigo, corpo=b"", tipo="application/json", extra=None):
            self.send_response(codigo)
            self.send_header("Content-Type", tipo)
            self.send_header("Content-Length", str(len(corpo)))
            for k, v in (extra or {}).items():
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(corpo)

        def do_GET(self):
            caminho = self.path.split("?")[0]
            if caminho == "/repos/rHiiT/insertOS/releases":
                if args.limite:
                    return self.responder(403, b'{"message":"API rate limit exceeded"}')
                return self.responder(200, lista())
            m = re.fullmatch(r"/(download|objetos)/([^/]+)/insertOS-([^/]+)\.zip", caminho)
            if not m or m.group(2) != m.group(3) or m.group(2) not in zips:
                return self.responder(404, b'{"message":"Not Found"}')
            if m.group(1) == "download":
                return self.responder(302, extra={"Location": f"{base}/objetos/{m.group(2)}/insertOS-{m.group(2)}.zip"})
            self.enviar_zip(zips[m.group(2)])

        def enviar_zip(self, dados):
            inicio = 0
            intervalo = self.headers.get("Range")
            m = re.fullmatch(r"bytes=(\d+)-", intervalo or "")
            if m and not args.sem_range:
                inicio = int(m.group(1))
                if inicio >= len(dados):
                    return self.responder(416, b"", extra={"Content-Range": f"bytes */{len(dados)}"})
                self.send_response(206)
                self.send_header("Content-Range", f"bytes {inicio}-{len(dados) - 1}/{len(dados)}")
            else:
                self.send_response(200)
            self.send_header("Content-Type", "application/zip")
            self.send_header("Accept-Ranges", "none" if args.sem_range else "bytes")
            self.send_header("Content-Length", str(len(dados) - inicio))
            self.end_headers()
            resto = dados[inicio:]
            if args.cair_a_cada:
                resto = resto[: args.cair_a_cada]
            try:
                self.wfile.write(resto)
                self.wfile.flush()
            except (BrokenPipeError, ConnectionResetError):
                pass
            if args.cair_a_cada and inicio + len(resto) < len(dados):
                self.close_connection = True  # corta no meio, como a rede caindo

    servidor = ThreadingHTTPServer(("127.0.0.1", args.porta), Tratador)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(args.cert, args.chave)
    servidor.socket = ctx.wrap_socket(servidor.socket, server_side=True)
    sys.stderr.write(f"ota_falso: ouvindo em {base}\n")
    servidor.serve_forever()


if __name__ == "__main__":
    principal()
