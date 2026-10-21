# Atualização pelo console (OTA)

> Desenho do fluxo, 2026-10-19; decisões fechadas em 2026-10-21. Item 4 do critério da 1.0 (ver o vault). Em implementação, uma parte por branch (ver "Entrega em partes"). Até o repositório ficar público (no lançamento da 1.0), as atualizações seguem pelo cartão microSD (`docs/versao.md`). Substitui o adiamento de 2026-10-09 ("Ideias futuras adiadas") e a remoção da atualização da página (PR #70).

## O que já existe e vale reaproveitar

- **`script/ota_update.sh`** (herdado do Onion) está desligado (`exit 0` na linha 9). Ele já tem canal `stable`/`beta` (`config/ota_channel`), mas aponta para `OnionUI/Onion`, usa `curl -k` e `wget --no-check-certificate` (sem verificar o certificado) e compara versões com `get_version`, que **não ordena pré-releases**: ele corta o sufixo (`0.1.0-beta.2` vira `0.1.0`), então beta.2 e beta.3 parecem iguais, `0.1.0` parece igual à beta e uma versão mais velha pode ser oferecida como atualização. Não serve para o insertOS; a comparação precisa ser nova.
- **A instalação segura em duas etapas** que a página do celular tinha (removida no PR #70, código em `git show aca6b281^:src/insertServidor/rotas_sistema.c`): o zip chega a `.insertOS-atualizacao/pacote.zip.parcial` e só ganha o nome final inteiro; confere nomes (sem `..`, sem caminho absoluto, sem pastas de dados), tamanhos, espaço livre e o CRC32 de cada arquivo; extrai para `.insertOS-atualizacao/novo/`; recusa versão anterior; move para o lugar com `rename()` (sem copiar) em ordem que, **se a energia cair no meio, o sistema atual continua funcionando**: o que não dispara nada primeiro, a pasta `miyoo/app/.tmp_update`, e por último `miyoo/app/MainUI`, que é a marca de "atualização pronta" lida pelo `runtime.sh` (`check_installer`). No boot seguinte o `install.sh` roda em modo atualização (mantém ajustes e saves).
- **No aparelho já há**: `curl` com `--cacert` e `etc/ssl/cacert.pem` (o `sgdb.c` já baixa por HTTPS verificando o certificado), `openssl`, `jq`, `7z`, `freemma` e a tela de Wi-Fi.
- **A API de releases já entrega o hash**: cada asset traz `digest` (`sha256:…`), conferido na `v0.1.0-beta.2`.

## Decisões (fechadas em 2026-10-21)

1. **Onde o aparelho baixa: do próprio `rHiiT/insertOS`, que fica público no lançamento da 1.0** (decidido em 2026-10-19). Até lá o aparelho não alcança a API; o teste de ponta a ponta usa um repositório público de teste ou espera a publicação. Credencial (token) dentro do aparelho **não**: qualquer pessoa com o cartão a leria.
2. **Beta recebe só pré-lançamentos** (`-alpha.N`, `-beta.N`); Estável recebe só versões finais. Consequência: quem está no Beta `0.1.0-beta.3` não recebe a `0.1.0` final pelo Beta; ela chega trocando para o Estável (permitido, porque `0.1.0` > `0.1.0-beta.3`), ou na próxima beta (`0.2.0-beta.1`).
3. **Autenticidade: hash agora, assinatura antes da 1.0.** A primeira entrega confere o `sha256` do `digest` (prova que o arquivo chegou inteiro). Antes da 1.0, o zip passa a ser assinado com uma chave do projeto (chave pública dentro do sistema, conferida com o `openssl`; confirmar se o `openssl` do aparelho lê Ed25519, senão ECDSA/RSA), porque o hash sozinho não prova quem publicou.
4. **Só busca quando a pessoa pede**, em Ajustes › Atualização. Não busca nem baixa sozinho (poupa bateria e evita surpresa).
5. **Voltar à versão anterior fica para depois da primeira entrega.** A primeira entrega garante que o aparelho nunca fica meio atualizado (ver "Falhas"); voltar versão segue pelo cartão.

## Fluxo na tela

Entrada: **Ajustes › Atualização** (linha com a versão instalada e o canal).

| Passo | O que a pessoa vê | O que acontece por baixo |
|---|---|---|
| 1. Tela | "Versão instalada: v0.1.0-beta.2", "Canal: Estável ▸ (A troca)", **Buscar atualização** | nada de rede ainda |
| 2. Sem Wi-Fi | "Sem internet. Ligue o Wi-Fi em Ajustes." (como na busca de capas) | confere o IP de `wlan0`, não liga o rádio sozinho |
| 3. Buscar | "Buscando…" (B cancela) | `curl` em processo à parte, como o `sgdb.c`: lista de releases do canal, escolhe a mais nova, compara a versão (SemVer de verdade) |
| 4a. Em dia | "Você está na versão mais nova." | |
| 4b. Disponível | "Nova versão: v0.1.0-beta.3 · 82 MB", primeiras linhas das notas, **Baixar e instalar** | tamanho, `sha256` e notas vêm da API |
| 5. Antes de baixar | recusa com motivo: "Bateria abaixo de 20%. Conecte o carregador." / "Falta espaço no cartão: precisa de X MB." | bateria ≥ 20% ou carregando; espaço livre ≥ 4× o zip (zip + extraído + margem) |
| 6. Baixando | barra e MB (B cancela e apaga o parcial) | `curl -C -` para `pacote.zip.parcial` (retoma se a rede cair); a barra lê o tamanho do arquivo |
| 7. Conferindo | "Conferindo o arquivo…" | `sha256` do arquivo contra o `digest`; (se houver assinatura, confere também) |
| 8. Preparando | "Preparando…" | etapas 2 e 3 da instalação segura acima, com a ordem do `rename()` |
| 9. Pronta | "Pronta: v0.1.0-beta.3. **Reiniciar agora** · Depois" | até aqui nada do sistema mudou |
| 10. Reinício | tela de instalação já existente, depois a biblioteca | `install.sh` em modo atualização; ajustes e saves ficam |

Textos no tom do produto (curtos, sem jargão): "Sem internet", "Não deu para baixar. Tente de novo.", "O arquivo veio com defeito. Nada foi alterado.", "Esta versão é mais antiga que a instalada." O canal **Beta** pede uma confirmação ao ser escolhido: "Versões Beta podem ter falhas."

## Versões e canais

- **Comparação**: SemVer com pré-release, na ordem `0.1.0-alpha.8` < `0.1.0-beta.1` < `0.1.0-beta.2` < `0.1.0` < `0.2.0-beta.1`. Numa função em C do launcher, testada em `make test`.
- **Estável**: releases com `prerelease: false`. **Beta**: releases com `prerelease: true`. As duas leem `/releases?per_page=30` e escolhem pela versão (não pela posição na lista); rascunhos, tags fora do SemVer, flag que discorda da tag (`-beta` marcada como estável) e releases sem o zip ou sem `digest` são ignorados. Implementado em `src/insertLauncher/atualizacao_versoes.c` (parte 1). O nome do asset segue `insertOS-v<versão>.zip` (`docs/versao.md`).
- **Sem rebaixar**: nada igual ou mais velho que a instalada é oferecido. Quem está no Beta `0.2.0-beta.1` e volta ao Estável só recebe atualização quando sair a `0.2.0`.
- **Canal salvo** em `config/insert_canal_atualizacao` (`estavel` ou `beta`); sem o arquivo, Estável.
- A API pública do GitHub permite cerca de 60 consultas por hora por IP: basta para consulta manual.

## Falhas e o que o aparelho garante

| Falha | Resultado |
|---|---|
| Rede cai no download | o parcial fica e o `curl -C -` retoma; B apaga |
| Hash não confere ou zip inválido | apaga o pacote, "O arquivo veio com defeito. Nada foi alterado." |
| Falta de espaço, bateria baixa | recusa antes de baixar |
| Energia cai na preparação | o sistema atual segue (o `MainUI` só é movido por último); a pasta de preparo é limpa no próximo uso |
| Energia cai no `install.sh` | é o risco que já existe ao atualizar pelo computador; mitigação: exigir bateria/tomada antes de reiniciar |

## Registro de uso

Eventos novos em `docs/registro.md`: `atualizacao_verificada` (canal, instalada, disponível, resultado), `atualizacao_baixada` (bytes, ms, retomadas), `atualizacao_conferida` (hash e assinatura), `atualizacao_pronta` e a falha com o motivo. Mostram onde as atualizações emperram.

## Entrega em partes (uma branch cada)

1. **Comparação de versões, canal e escolha da release** (C, com teste): branch `feat/ota-versoes`.
2. **Baixar e conferir** (processo `curl`, parcial, retomada, `sha256`): branch `feat/ota-download`, sobre a parte 1. Retoma sozinho e desiste depois de 3 tentativas seguidas sem byte novo; SHA-256 conferido aos poucos (até 12 ms por quadro). Teste: `tools/simulador/ota_teste.sh` (GitHub falso por HTTPS, 18 cenários).
3. **Preparar e instalar** (a instalação segura, agora no console, sem a página).
4. **Tela em Ajustes** e os textos (revisão `/ux` e `/escrita`).
5. **Assinatura** do zip (decisão 3), antes da 1.0.
6. Remover o `ota_update.sh` herdado.
