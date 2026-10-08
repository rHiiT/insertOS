# Versões do OrangeOS

> Decidido em 2026-10-07.

## Esquema

[SemVer](https://semver.org/lang/pt-BR/): `MAIOR.MENOR.CORREÇÃO`.

- **0.x** enquanto o OrangeOS estiver em desenvolvimento: qualquer versão pode mudar comportamento. **1.0.0** marca a primeira versão estável.
- **MENOR** sobe com funcionalidades novas; **CORREÇÃO**, só com correções.
- **Pré-releases** para teste no aparelho: `-alpha.N` (primeiros testes, pode faltar coisa) e `-beta.N` (completa, em teste). Ex.: `0.1.0-alpha.1` → `0.1.0-alpha.2` → `0.1.0-beta.1` → `0.1.0`.

A numeração é do OrangeOS, independente da do Onion. A versão do Onion de que ele partiu fica registrada à parte (`ONION_BASE`) e aparece em Ajustes › Sobre ("Baseado em").

## Onde a versão vive

| Onde | O quê |
|---|---|
| `Makefile` | `VERSION` (OrangeOS) e `ONION_BASE`; `make version` imprime a versão |
| Cartão | `.tmp_update/onionVersion/version.txt` (`v0.1.0-alpha.1`) e `base.txt` (`Onion v…`), gravados pelo build. A pasta mantém o nome `onionVersion` porque a tela de boot e scripts herdados a leem |
| Release | tag `v<versão>` → workflow `tagged-release.yml` gera `OrangeOS-v<versão>.zip`; tags com `-` saem como pré-release |
| Mudanças | `CHANGELOG.md` |

## Como lançar uma versão

1. Atualizar `VERSION` no `Makefile` e mover as entradas de "Não lançado" para a versão no `CHANGELOG.md`.
2. PR para a `main`, CI verde, merge.
3. Tag na `main`: `git tag v0.1.0-alpha.1 && git push origin v0.1.0-alpha.1`. O workflow monta o zip e cria o release em rascunho para revisar e publicar.

## Atualização no aparelho

A atualização pela rede (OTA) herdada do Onion está **desligada** (`script/ota_update.sh`): ela consultava os releases do `OnionUI/Onion` e instalaria o Onion por cima do OrangeOS, e o repositório do OrangeOS é privado (o aparelho não conseguiria baixar dele). Atualizar é copiar um release novo para o cartão.
