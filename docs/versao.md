# Versões do insertOS

> Decidido em 2026-10-07.

## Esquema

[SemVer](https://semver.org/lang/pt-BR/): `MAIOR.MENOR.CORREÇÃO`.

- **0.x** enquanto o insertOS estiver em desenvolvimento: qualquer versão pode mudar comportamento. **1.0.0** marca a primeira versão estável.
- **MENOR** sobe com funcionalidades novas; **CORREÇÃO**, só com correções.
- **Pré-releases** para teste no aparelho: `-alpha.N` (primeiros testes, pode faltar coisa) e `-beta.N` (completa, em teste). Ex.: `0.1.0-alpha.1` → `0.1.0-alpha.2` → `0.1.0-beta.1` → `0.1.0`.

A numeração é do insertOS, independente da do Onion. A versão do Onion de que ele partiu fica registrada à parte (`ONION_BASE`, em `base.txt`) só para o diagnóstico: as telas não citam o Onion nem o RetroArch (o crédito fica no README).

## Onde a versão vive

| Onde | O quê |
|---|---|
| `Makefile` | `VERSION` (insertOS) e `ONION_BASE`; `make version` imprime a versão |
| Cartão | `.tmp_update/onionVersion/version.txt` (`v0.1.0-alpha.1`) e `base.txt` (`Onion v…`), gravados pelo build. A pasta mantém o nome `onionVersion` porque a tela de boot e scripts herdados a leem |
| Release | tag `v<versão>` → workflow `tagged-release.yml` gera `insertOS-v<versão>.zip` com `SEM_RA=1` (sem o RetroArch, o mesmo build testado no aparelho) e cria a release em rascunho; tags com `-` saem como pré-release |
| Mudanças | `CHANGELOG.md` |

## Como lançar uma versão

1. Atualizar `VERSION` no `Makefile` e mover as entradas de "Não lançado" para a versão no `CHANGELOG.md`.
2. PR para a `main`, CI verde, merge.
3. Tag na `main`: `git tag v0.1.0-alpha.1 && git push origin v0.1.0-alpha.1`. O workflow monta o zip e cria o release em rascunho.
4. Testar **o zip do rascunho** no aparelho (`gh release download v0.1.0-alpha.1 -p 'insertOS-*.zip'` baixa o do rascunho; instalar com `tools/instalar-no-cartao.sh -z <zip>`).
5. Publicar **o próprio rascunho** (revisar as notas antes): `gh release edit v0.1.0-alpha.1 --draft=false`. Não criar outra release para a mesma tag: ficariam duas, com zips e sha256 diferentes, e a atualização pelo console confere o sha256 da publicada. Se aparecer um rascunho a mais, apagar pelo ID (`gh api -X DELETE repos/rHiiT/insertOS/releases/<id>`), nunca pela tag.

## Atualização no aparelho

A atualização pela rede (OTA) herdada do Onion está **desligada** (`script/ota_update.sh`): ela consultava os releases do `OnionUI/Onion` e instalaria o Onion por cima do insertOS, e o repositório do insertOS é privado (o aparelho não conseguiria baixar dele). Atualizar é copiar um release novo para o cartão.

**Pelo PC, sem refazer a instalação**: `tools/instalar-no-cartao.sh` (cartão montado em `/run/media/$USER/ORANGEOS`) abre o zip do release (o mais novo de `release/`, ou `-z`), compara com o cartão, mostra o que muda (`-n` só mostra), guarda os arquivos antigos em `~/backup-cartao-insertos/<data>/`, copia só o que mudou e confere tudo com `cmp`. Sem argumentos, só mexe em `.tmp_update/` e **não** toca `config/` (ajustes) nem `logs/`; jogos, saves, capas e temas nunca entram. Para incluir um arquivo de `config/`, ou para acelerar (a comparação lê o cartão inteiro e leva minutos), passe os caminhos: `tools/instalar-no-cartao.sh .tmp_update/bin .tmp_update/runtime.sh`.
