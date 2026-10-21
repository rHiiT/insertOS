# Revisão da página do celular: UX, UI, escrita e performance (2026-10-21)

**Como foi feita:** servidor rodando no PC (`make run`) com uma biblioteca de teste: 28 jogos (GB 8, GBC 5, GBA 12, PICO-8 3). As respostas da API e os tempos foram medidos com `curl`. Os prints são de um celular de 390×844 (Playwright).

Três leituras em paralelo:
- conectar e entrar;
- organização;
- visual e performance.

Os dois pontos centrais do QR único foram conferidos no código:
- o DNS responde NXDOMAIN para tudo que não é `insertos.lan`;
- a sonda `hotspot-detect.html` recebe 404.

O comportamento da folha de portal cativo no iOS e no Android é **suspeita**: só se confirma no aparelho.

**Para quem é:** o dono do console, no sofá, com o celular na mão. Tarefas típicas: mandar jogos, trocar capa, baixar e enviar saves, ver fotos.

**Decisões do usuário que valem aqui:**
- o Wi-Fi fica desligado por padrão e a conexão com o celular é sempre pelo hotspot;
- a conexão deve ser feita com **um único QR code**;
- o Wi-Fi desliga sozinho depois de 5 min ligado sem uso.

## Os mais graves

### [Alto] Dois QR codes para conectar
- **Onde:** `src/insertLauncher/insertLauncher.c:2199-2232`.
- **O que a pessoa vive:** dois QR de cerca de 200 px lado a lado numa tela de 3,5". A câmera lê o errado ou os dois. O texto diz "o código", no singular.
- **Proposta, em duas fases:**
  - **Fase 1 (sem risco):** um QR por vez na tela. Primeiro o de Wi-Fi. Quando o celular aparece no `dhcp.leases`, a tela troca sozinha para o QR da página.
  - **Fase 2 (QR único de verdade, portal cativo):** o QR é só o de Wi-Fi, e o celular abre a página sozinho ao entrar na rede. Mudanças:
    1. `static/build/.tmp_update/script/network/insert_conectar.sh:141`: trocar `--local=/#/` por `--address=/#/$hotspot_ip`, mantendo `insertos.lan`.
    2. `src/insertServidor/insertServidor.c`, em `rotear()`: se o `Host` não for o IP nem `insertos.lan`, responder a celular não aprovado com `302 → http://insertos.lan/`. A celular aprovado, responder às sondas como "online":
       - Apple `hotspot-detect.html` → "Success";
       - `generate_204` → 204;
       - `connecttest.txt`.
       Também subir `num_threads` de 4 para 8, porque com o DNS apontando tudo para o console os apps de fundo abrem conexões.
    3. **Aprovação no console no lugar do PIN.** O servidor pega o MAC pelo IP (`/proc/net/arp`) e o console mostra "Celular novo quer entrar: A Permitir · B Recusar". O MAC fica guardado em `config/insert_celulares`. Isso vale na folha e no navegador, porque não depende de cookie.
    4. **Na folha de portal cativo:**
       - **Suspeitas a testar:** o envio de arquivo (`<input type=file>`) e o download podem não funcionar. A página detectaria a folha pelo user agent.
       - **Se não funcionarem:** mostrar "Para enviar ou baixar arquivos, abra no navegador: insertos.lan", com botão Copiar.
- **Por que não só tirar o PIN:**
  - A senha do hotspot é fixa e fica guardada nos celulares.
  - Quem entrou uma vez reconecta sozinho sempre que a tela está aberta e ganha acesso total: apagar jogos e saves, atualizar o sistema.

### [Alto] Painel do jogo com cerca de 2.000 px, sem "voltar"
- **Onde:** `src/insertServidor/res/conectar/index.html:308-376` e `518-524`.
- **O que a pessoa vive:**
  - O painel abre dentro da lista com oito blocos e ocupa de 4 a 5 telas.
  - As abas somem da tela.
  - O voltar do Android ou o gesto do iPhone sai da página, em vez de fechar o jogo.
- **Proposta:**
  - O jogo abre em tela própria, com `#hash` e `popstate`.
  - No topo, o cartucho com a capa e, logo abaixo, os saves.
  - "Manual e nota" fica recolhido.
  - Nome, Ocultar e Apagar vão para "Gerenciar", recolhido no fim.

### [Alto] A lista de jogos é só texto
- **Onde:** `index.html:556-582`.
- **O que a pessoa vive:**
  - No console o cartucho é o protagonista; no celular ele some.
  - Para trocar uma capa, é preciso abrir jogo por jogo.
- **Proposta:**
  - Miniatura do label (cerca de 40 px) em cada linha.
  - As miniaturas são geradas uma vez, ficam guardadas no cartão e são servidas com cache. Nunca usar a `/api/imagem` cheia.
  - Filtro "Sem capa".

### [Alto] A página não parece o mesmo produto que o console
- **Onde:** `index.html:23-79`.
- **O que a pessoa vive:**
  - Os tokens se afastaram do `tokens.h`: superfície, borda e `texto-2` são diferentes.
  - No escuro, tudo é a mesma caixa cinza: item e fundo têm contraste de 1,12:1.
  - No claro, os cartões ficam invisíveis (1,04:1).
  - O texto do botão "Apagar" no claro tem 4,12:1, abaixo do AA.
- **Proposta:**
  - Gerar o `:root` a partir do `tokens.h`.
  - Itens com contorno de 2 px, como as pílulas do launcher.
  - Botão secundário com contorno.
  - Perigo em contorno vermelho, cheio só na confirmação.
  - Um primário por contexto.

### [Alto] A página é baixada inteira a cada abertura
- **Onde:** `insertServidor.c:1670`, `204` e `458`.
- **O que a pessoa vive:**
  - O `index.html` tem 66,6 KB, vai sem gzip e com `no-store`.
  - A fonte `.otf` tem 84,5 KB.
  - As capas e as fotos (PNG de 640×480 numa célula de 180 px) também vão sem cache.
- **Proposta:**
  - `.gz` pré-comprimido no build. O civetweb já reconhece `Accept-Encoding: gzip`.
  - `no-cache` com ETag no lugar de `no-store`.
  - Fonte em woff2 com subset.
  - Miniatura da foto gravada na captura, e capas versionadas pela data.

## UX
- **[Médio]** "Enviar" é uma aba à parte da lista.
  - **Proposta:** botão "Enviar jogos" no topo de Jogos, com a fila e o espaço livre ao lado.
- **[Médio]** Ajustes mistura estado, preferências, dados e suporte, e "Baixar todos os saves" é o 5º bloco.
  - **Proposta:** backup de saves no topo; BIOS, SteamGridDB e Diagnóstico em "Avançado", recolhido.
- **[Médio]** Não há chip "Todos": a página abre em GB sem dizer que é um filtro.
- **[Médio]** As abas não ficam fixas (`sticky`) e somem ao rolar.
- **[Médio]** `insert_conectar.sh:144`: o dnsmasq nunca é conferido e o hostapd é conferido só depois de 1 s.
  - **O que a pessoa vive:** o console diz "pronto", mas o celular fica sem IP.
- **[Médio]** Na 2ª vez, o atalho da tela inicial pede o PIN de novo. A aprovação por aparelho resolve isso.
- **[Baixo]** Entrando pelo `?pin=`, a tela fica em branco até a resposta, sem "Entrando…".
- **[Baixo]** Na aba Fotos vazia, a instrução do MENU+R1 aparece duas vezes.
- **[Baixo]** O botão B do console muda de nome a cada estado: Cancelar, Fechar, Voltar.
- **[Baixo]** Os sleeps fixos na subida do hotspot somam até 4 s.
  - **Proposta:** esperar o `wlan1` existir em vez de dormir. Antes, ler `hotspot_no_ar` no registro.

## UI
- **[Médio]** Faltam os estados `:focus-visible` e `:active`, e o desabilitado é só opacidade.
- **[Médio]** O aviso flutuante cobre o conteúdo. O "Relógio do console acertado." cai em cima de Saves ao entrar.
  - **Proposta:** sucesso aparece junto do botão; o aviso fixo fica só para erro.
- **[Médio]** Departure Mono em textos longos (BIOS, SteamGridDB) cansa a leitura.
  - **Proposta:** usar a fonte mono só em títulos e ações, e `system-ui` nos textos explicativos.
- **[Médio]** Os chips têm 36 px de altura. O checkbox de apagar tem um alvo de cerca de 16 px, colado ao botão vermelho.
- **[Baixo]** Faltam a grade de pontos, os ícones Lucide e o seletor no formato "L GBA R".

## Escrita
- **[Médio]** A ajuda pesa mais que as ações: SteamGridDB com 4 linhas, BIOS com 5, a regra do save antes de existir qualquer save.
  - **Proposta:** uma linha por bloco; o detalhe aparece no erro.
- **[Médio]** "Aponte a câmera para o código" fica no singular com dois códigos na tela.
- **[Baixo]** "Não deu para criar a rede do console" não diz o que fazer.
- **[Baixo]** O campo do PIN não tem rótulo e não entra sozinho no 6º dígito.

## Performance
- **[Baixo]** Cada ação recarrega a biblioteca inteira e refaz a lista.
  - **Proposta:** atualizar só o jogo afetado.
  - **Proposta:** `debounce` na busca.
- **[Baixo]** O `hostapd.conf` aceita TKIP. Deixar só CCMP (segurança).

## Wi-Fi: desligar sozinho (pedido de 2026-10-21)
Hoje não existe nenhum desligamento por inatividade. Proposta:
- **Wi-Fi de casa:** conta como uso a busca de capas e o download de atualização. Depois de 5 min sem uso, desliga.
- **Hotspot:** conta como uso qualquer pedido do celular. Depois de 5 min sem nenhum, a tela fecha sozinha. Se houver um envio em andamento, ela não fecha.

## O que já funciona e deve ficar
- A busca ignora acentos e cobre todos os sistemas.
- O aviso fixo "As mudanças aparecem no console ao fechar".
- O erro fica na tela até ser tocado.
- Apagar tem padrão seguro e o "Fechar" fica longe dele.
- A prévia do cartucho segue as regras do launcher.
- O save é protegido pelo tamanho, com "Save anterior" e versões.
- Alvos de 44 px e safe areas tratadas.
- A imagem é reduzida no próprio celular antes do envio.
- O PIN é de uso único e o cookie é HttpOnly e SameSite.
- O Wi-Fi volta como estava ao fechar a tela.
- O console mostra o que o celular fez.

## Para decidir antes de implementar
1. **QR único:**
   - Fase 1 (um QR por vez) agora e Fase 2 (portal cativo) depois de testar a folha no iPhone e no Android?
   - **Recomendado:** sim, nessa ordem.
2. **Acesso sem PIN:**
   - Aprovar o celular no console (A/B, uma vez por aparelho)?
   - **Recomendado:** sim.
3. **Organização:**
   - **Direção A (recomendada):** 3 abas — Biblioteca (com Enviar), Fotos, Console — e o jogo em tela própria.
   - **Direção B:** 4 abas — Jogos, Saves, Fotos, Console.
4. **Visual:**
   - **"Estante de cartuchos" (recomendada):** miniaturas, cartucho 3D no detalhe e tokens do `tokens.h`.
   - **"Console espelhado":** carrossel igual ao do console.
   - **"Ferramenta sóbria":** só texto, com hierarquia.
5. **Desligar o Wi-Fi sem uso:**
   - Os critérios de "uso" acima valem?
   - Vale para o hotspot também?
