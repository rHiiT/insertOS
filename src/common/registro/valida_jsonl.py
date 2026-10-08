"""Confere que cada linha dos .jsonl e um evento do registro de uso.

Uso: python3 -I valida_jsonl.py <pasta ou arquivo> [...]
"""

import json
import os
import sys

CAMPOS = ("t", "mono", "origem", "evento", "dados")


def arquivos(caminhos):
    for c in caminhos:
        if os.path.isdir(c):
            for raiz, _, nomes in os.walk(c):
                for n in sorted(nomes):
                    if n.endswith(".jsonl"):
                        yield os.path.join(raiz, n)
        else:
            yield c


def conferir(bruta):
    obj = json.loads(bruta.decode("utf-8"))
    if not isinstance(obj, dict) or any(k not in obj for k in CAMPOS):
        raise ValueError("faltam campos")
    if not isinstance(obj["dados"], dict) or not isinstance(obj["mono"], int):
        raise ValueError("tipos errados")
    if "ms" in obj and not isinstance(obj["ms"], int):
        raise ValueError("ms nao e inteiro")
    if "resultado" in obj and not isinstance(obj["resultado"], str):
        raise ValueError("resultado nao e texto")


def main():
    total = erros = 0
    for arq in arquivos(sys.argv[1:]):
        with open(arq, "rb") as f:
            for i, bruta in enumerate(f, 1):
                total += 1
                try:
                    conferir(bruta)
                except (ValueError, UnicodeDecodeError) as e:
                    erros += 1
                    print(f"{arq}:{i}: {e}: {bruta[:200]!r}")
    print(f"{total} linhas, {erros} com erro")
    return 1 if erros or total == 0 else 0


if __name__ == "__main__":
    sys.exit(main())
