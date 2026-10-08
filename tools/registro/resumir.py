"""Resumo do registro de uso do insertOS (docs/registro.md).

Le um ou mais uso*.jsonl, ou o zip do "Baixar diagnostico" da pagina do
celular, e imprime um relatorio: periodo, sessoes, eventos mais e menos
frequentes, telas, jogos e sistemas mais jogados, erros agrupados e tempos
(boot, abrir jogo, conectar).

Uso: python3 -I tools/registro/resumir.py [--md] <arquivo.jsonl | diagnostico.zip> [...]

So biblioteca padrao. Linhas que nao forem JSON valido sao contadas e puladas.
"""

import argparse
import collections
import io
import json
import os
import re
import sys
import zipfile

# Resultados que nao sao erro
NAO_ERRO = {None, "ok", "cancelado", "vazio", "parado"}
# "abrir jogo": o jogo_aberto do runtime precisa vir ate este tempo depois do jogo_inserido
JANELA_ABRIR_MS = 120_000


# ------------------------------------------------------------------ leitura


def ordem_arquivo(nome):
    """uso.1.jsonl (o mais antigo, girado) antes de uso.jsonl."""
    base = os.path.basename(nome)
    m = re.match(r"^(.*?)(?:\.(\d+))?\.jsonl$", base)
    if not m:
        return (base, 0)
    return (m.group(1), -int(m.group(2) or 0))


def ler_fontes(caminhos):
    """Devolve [(nome, bytes)] na ordem do tempo: na ordem dada, mas com os
    girados (uso.1.jsonl) antes dos atuais da mesma pasta ou do mesmo zip."""
    fontes, grupos = [], {}
    for i, c in enumerate(caminhos):
        if zipfile.is_zipfile(c):
            with zipfile.ZipFile(c) as z:
                for n in z.namelist():
                    if re.search(r"(^|/)uso(\.\d+)?\.jsonl$", n):
                        fontes.append(((i, ordem_arquivo(n)), f"{c}:{n}", z.read(n)))
        else:
            g = grupos.setdefault(os.path.dirname(os.path.abspath(c)), i)
            with open(c, "rb") as f:
                fontes.append(((g, ordem_arquivo(c)), c, f.read()))
    return [(nome, dados) for _, nome, dados in sorted(fontes, key=lambda f: f[0])]


def ler_eventos(caminhos):
    eventos, ruins = [], 0
    for _, dados in ler_fontes(caminhos):
        for linha in io.TextIOWrapper(io.BytesIO(dados), encoding="utf-8", errors="replace"):
            linha = linha.strip()
            if not linha:
                continue
            try:
                e = json.loads(linha)
            except ValueError:
                ruins += 1
                continue
            if not isinstance(e, dict) or "evento" not in e:
                ruins += 1
                continue
            if not isinstance(e.get("dados"), dict):
                e["dados"] = {}
            if not isinstance(e.get("mono"), int):
                e["mono"] = None
            eventos.append(e)
    return eventos, ruins


# ------------------------------------------------------------------ numeros


def num_br(x, casas=1):
    return f"{x:.{casas}f}".replace(".", ",")


def duracao(ms):
    if ms is None:
        return "-"
    if ms < 1000:
        return f"{int(ms)} ms"
    s = ms / 1000
    if s < 60:
        return f"{num_br(s)} s"
    m = s / 60
    if m < 60:
        return f"{int(m)} min {int(s % 60):02d} s"
    return f"{int(m // 60)} h {int(m % 60):02d} min"


def estatisticas(valores):
    v = sorted(valores)
    if not v:
        return None
    n = len(v)
    meio = v[n // 2] if n % 2 else (v[n // 2 - 1] + v[n // 2]) / 2
    p90 = v[min(n - 1, max(0, -(-9 * n // 10) - 1))]  # posicao mais proxima (nearest-rank)
    return {"n": n, "media": sum(v) / n, "mediana": meio, "p90": p90, "min": v[0], "max": v[-1]}


def nome_evento(e):
    return f"{e.get('origem', '?')}/{e['evento']}"


# ------------------------------------------------------------------ analise


def sessoes(eventos):
    """Uma sessao por vez que o aparelho ligou: o mono volta para tras ou chega um sistema_ligado."""
    lista, atual, ultimo = [], None, None
    for e in eventos:
        mono = e["mono"]
        nova = atual is None or (e["evento"] == "sistema_ligado" and atual["eventos"] > 0)
        if mono is not None and ultimo is not None and mono + 1000 < ultimo:
            nova = True
        if nova:
            atual = {"inicio": e.get("t"), "fim": e.get("t"), "mono0": mono, "mono1": mono, "eventos": 0, "jogos": 0}
            lista.append(atual)
        atual["eventos"] += 1
        atual["fim"] = e.get("t") or atual["fim"]
        if mono is not None:
            if atual["mono0"] is None:
                atual["mono0"] = mono
            atual["mono1"] = mono
            ultimo = mono
        if e["evento"] == "jogo_aberto":
            atual["jogos"] += 1
    for s in lista:
        s["ms"] = (s["mono1"] - s["mono0"]) if s["mono0"] is not None and s["mono1"] is not None else None
    return lista


def relogio_valido(t):
    return isinstance(t, str) and t[:4].isdigit() and int(t[:4]) >= 2020


def analisar(eventos):
    r = {}
    validos = [e["t"] for e in eventos if relogio_valido(e.get("t"))]
    r["periodo"] = (min(validos), max(validos)) if validos else (None, None)
    r["sem_relogio"] = sum(1 for e in eventos if not relogio_valido(e.get("t")))
    r["sessoes"] = sessoes(eventos)
    r["contagem"] = collections.Counter(nome_evento(e) for e in eventos)

    # Telas: quantas vezes abriram e quanto tempo ficaram (o ms do evento seguinte)
    telas = collections.Counter()
    tempo_tela = collections.Counter()
    for e in eventos:
        d = e["dados"]
        if e.get("origem") == "launcher" and e["evento"] == "tela_aberta":
            telas[d.get("tela", "?")] += 1
            if isinstance(e.get("ms"), int):
                tempo_tela[d.get("anterior", "?")] += e["ms"]
        elif e.get("origem") == "launcher" and e["evento"] == "menu_rapido":
            chave = "menu_rapido (no jogo)" if d.get("no_jogo") else "menu_rapido"
            telas[chave] += 1
            tempo_tela[chave] += e.get("ms") or 0
        elif e.get("origem") == "keymon" and e["evento"] == "atalho" and d.get("atalho") == "tela_de_atalhos":
            telas["atalhos (no jogo)"] += 1
            tempo_tela["atalhos (no jogo)"] += e.get("ms") or 0
    r["telas"], r["tempo_tela"] = telas, tempo_tela

    # Jogos: nome limpo vem do launcher (arquivo -> nome); tempo da partida do runtime
    nomes = {}
    for e in eventos:
        if e["evento"] == "jogo_inserido":
            nomes[e["dados"].get("arquivo")] = e["dados"].get("nome")
    jogos = collections.defaultdict(lambda: {"vezes": 0, "ms": 0, "sistema": "?"})
    sistemas = collections.defaultdict(lambda: {"vezes": 0, "ms": 0})
    partidas = []
    for e in eventos:
        d = e["dados"]
        if e.get("origem") == "runtime" and e["evento"] == "jogo_fechado":
            arq = d.get("arquivo", "?")
            j = jogos[nomes.get(arq) or arq]
            j["vezes"] += 1
            j["sistema"] = d.get("sistema", "?")
            sis = sistemas[d.get("sistema", "?")]
            sis["vezes"] += 1
            if isinstance(e.get("ms"), int):
                j["ms"] += e["ms"]
                sis["ms"] += e["ms"]
                partidas.append(e["ms"])
    # Sem runtime (simulador): ao menos quantas vezes cada jogo entrou
    if not jogos:
        for e in eventos:
            if e["evento"] == "jogo_inserido":
                d = e["dados"]
                jogos[d.get("nome", "?")]["vezes"] += 1
                jogos[d.get("nome", "?")]["sistema"] = d.get("sistema", "?")
                sistemas[d.get("sistema", "?")]["vezes"] += 1
    r["jogos"], r["sistemas"] = jogos, sistemas

    # Erros por (origem/evento, resultado), com exemplos
    erros = collections.OrderedDict()
    for e in eventos:
        res = e.get("resultado")
        if res in NAO_ERRO and not e["evento"].startswith("erro"):
            continue
        chave = (nome_evento(e), res or "erro")
        g = erros.setdefault(chave, {"n": 0, "exemplos": []})
        g["n"] += 1
        ex = exemplo(e)
        if ex and ex not in g["exemplos"] and len(g["exemplos"]) < 3:
            g["exemplos"].append(ex)
    r["erros"] = sorted(erros.items(), key=lambda kv: -kv[1]["n"])

    # Tempos
    t = collections.OrderedDict()
    t["Boot (kernel ate o runtime)"] = [e["ms"] for e in eventos if e["evento"] == "sistema_ligado" and isinstance(e.get("ms"), int)]
    t["Launcher (inicio ate o 1o quadro)"] = [
        e["ms"] for e in eventos if e["evento"] == "launcher_aberto" and isinstance(e.get("ms"), int)
    ]
    t["Inserir (A ate o launcher sair)"] = [
        e["ms"] for e in eventos if e["evento"] == "jogo_inserido" and isinstance(e.get("ms"), int)
    ]
    abrir, pendente = [], None
    for e in eventos:
        if e["evento"] == "jogo_inserido":
            pendente = e["mono"]
        elif e["evento"] == "jogo_aberto" and pendente is not None and e["mono"] is not None:
            if 0 <= e["mono"] - pendente <= JANELA_ABRIR_MS:
                abrir.append(e["mono"] - pendente)
            pendente = None
    t["Abrir jogo (launcher ate o RetroArch)"] = abrir
    t["Partida"] = partidas
    t["Conectar Wi-Fi (deu certo)"] = [
        e["ms"] for e in eventos if e.get("origem") == "wifi" and e["evento"] == "conectar" and e.get("resultado") == "ok"
    ]
    t["Ligar Wi-Fi"] = [e["ms"] for e in eventos if e.get("origem") == "wifi" and e["evento"] == "ligar" and isinstance(e.get("ms"), int)]
    t["Hotspot no ar (Conectar celular)"] = [
        e["ms"] for e in eventos if e["evento"] == "hotspot_no_ar" and e.get("resultado") == "ok" and isinstance(e.get("ms"), int)
    ]
    t["Suspenso"] = [e["ms"] for e in eventos if e["evento"] == "suspenso" and isinstance(e.get("ms"), int)]
    t["Envio de jogos pela pagina"] = [
        e["ms"] for e in eventos if e["evento"] == "jogos_enviados" and isinstance(e.get("ms"), int)
    ]
    r["tempos"] = [(k, estatisticas(v)) for k, v in t.items() if v]
    return r


def exemplo(e):
    d = e["dados"]
    partes = []
    for k in ("motivo", "arquivo", "nome", "jogo", "rota", "pedido", "rede", "codigo", "curl", "http"):
        if k in d and d[k] not in (None, ""):
            v = str(d[k])
            partes.append(f"{k}={v[:60]}")
    return ", ".join(partes[:3])


# ------------------------------------------------------------------ saida


class Saida:
    """Texto simples ou Markdown, com as mesmas secoes."""

    def __init__(self, md):
        self.md = md
        self.linhas = []

    def titulo(self, s):
        self.linhas += [f"# {s}", ""] if self.md else [s, "=" * len(s), ""]

    def secao(self, s):
        self.linhas += ["", f"## {s}", ""] if self.md else ["", s, "-" * len(s)]

    def texto(self, s):
        self.linhas.append(s)

    def tabela(self, cab, linhas):
        if not linhas:
            self.texto("(nada registrado)")
            return
        if self.md:
            self.linhas.append("| " + " | ".join(cab) + " |")
            self.linhas.append("|" + "|".join("---" for _ in cab) + "|")
            for l in linhas:
                self.linhas.append("| " + " | ".join(str(c).replace("|", "\\|") for c in l) + " |")
            return
        larg = [max(len(str(c)) for c in col) for col in zip(cab, *linhas)]
        self.linhas.append("  ".join(str(c).ljust(w) for c, w in zip(cab, larg)).rstrip())
        for l in linhas:
            self.linhas.append("  ".join(str(c).ljust(w) for c, w in zip(l, larg)).rstrip())

    def __str__(self):
        return "\n".join(self.linhas) + "\n"


def relatorio(r, total, ruins, md):
    s = Saida(md)
    s.titulo("Registro de uso do insertOS")
    ini, fim = r["periodo"]
    s.texto(f"Período: {ini or '?'} a {fim or '?'} (UTC)")
    ilegiveis = f", {ruins} linha ilegível pulada" if ruins == 1 else f", {ruins} linhas ilegíveis puladas"
    s.texto(f"Eventos: {total}" + (ilegiveis if ruins else ""))
    if r["sem_relogio"]:
        s.texto(f"Eventos com o relógio do console desacertado: {r['sem_relogio']}")

    s.secao("Sessões de uso (cada vez que o console ligou)")
    linhas = [(i + 1, x["inicio"] or "?", duracao(x["ms"]), x["eventos"], x["jogos"]) for i, x in enumerate(r["sessoes"])]
    s.tabela(("#", "início", "duração", "eventos", "jogos abertos"), linhas[-15:])
    if len(linhas) > 15:
        s.texto(f"(mostrando as 15 últimas de {len(linhas)})")

    s.secao("Eventos mais frequentes")
    s.tabela(("evento", "vezes"), r["contagem"].most_common(12))
    s.secao("Eventos menos frequentes")
    s.tabela(("evento", "vezes"), sorted(r["contagem"].items(), key=lambda kv: (kv[1], kv[0]))[:8])

    s.secao("Telas (mais abertas primeiro)")
    s.tabela(
        ("tela", "vezes", "tempo total"),
        [(t, n, duracao(r["tempo_tela"].get(t))) for t, n in r["telas"].most_common()],
    )

    s.secao("Jogos mais jogados")
    jogos = sorted(r["jogos"].items(), key=lambda kv: (-kv[1]["ms"], -kv[1]["vezes"], kv[0]))
    s.tabela(
        ("jogo", "sistema", "vezes", "tempo"),
        [(n, j["sistema"], j["vezes"], duracao(j["ms"]) if j["ms"] else "-") for n, j in jogos[:15]],
    )
    s.secao("Sistemas")
    sis = sorted(r["sistemas"].items(), key=lambda kv: (-kv[1]["ms"], -kv[1]["vezes"]))
    s.tabela(("sistema", "vezes", "tempo"), [(n, x["vezes"], duracao(x["ms"]) if x["ms"] else "-") for n, x in sis])

    s.secao("Erros (agrupados)")
    s.tabela(
        ("evento", "resultado", "vezes", "exemplos"),
        [(ev, res, g["n"], " / ".join(g["exemplos"]) or "-") for (ev, res), g in r["erros"]],
    )

    s.secao("Tempos")
    s.tabela(
        ("medida", "n", "média", "mediana", "p90", "máximo"),
        [
            (k, x["n"], duracao(x["media"]), duracao(x["mediana"]), duracao(x["p90"]), duracao(x["max"]))
            for k, x in r["tempos"]
        ],
    )
    return str(s)


def main():
    ap = argparse.ArgumentParser(description="Resumo do registro de uso do insertOS (uso*.jsonl ou o zip do diagnóstico).")
    ap.add_argument("arquivos", nargs="+", help="uso.jsonl, uso.1.jsonl ou insertOS-diagnostico-*.zip")
    ap.add_argument("--md", action="store_true", help="saída em Markdown")
    a = ap.parse_args()
    eventos, ruins = ler_eventos(a.arquivos)
    if not eventos:
        print("Nenhum evento encontrado.", file=sys.stderr)
        return 1
    sys.stdout.write(relatorio(analisar(eventos), len(eventos), ruins, a.md))
    return 0


if __name__ == "__main__":
    sys.exit(main())
