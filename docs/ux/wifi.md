# Wi-Fi

> Decidido em 2026-10-07. Wi-Fi e Conectar celular são features diferentes: o **Wi-Fi** é a internet do console (busca de capas no SteamGridDB, hora); o **Conectar celular** é sempre a rede do próprio console (hotspot). O chip faz uma coisa ou outra: abrir o Conectar desliga o cliente Wi-Fi e fechar religa.

![Wi-Fi: interruptor, estado e redes ao alcance](../ui/telas/wifi-redes.png)

## Fluxo

Ajustes › **Wi-Fi** (a linha mostra a rede conectada, "Ligado" ou "Desligado").

1. **Interruptor** no topo: `< Desligado >` / `< Ligado >`. **Desligado por padrão** (poupa bateria). Desligado, a tela explica para que serve e não mostra lista.
2. Ao ligar, a tela mostra "Ligando o Wi-Fi..." e procura as redes. Com uma rede salva ao alcance, o console entra sozinho nela (espera até 15 s para já mostrar "Conectado").
3. **Lista de redes ao alcance**, da mais forte para a mais fraca: ícone de sinal (4 níveis), nome, marca **Conectada** (verde) ou **Salva**, e cadeado nas redes com senha. Cabem 5; a lista rola com o direcional e o título diz quantas há ("7 redes ao alcance").
4. **A** numa rede:
   - aberta, ou com senha já salva: conecta direto;
   - com senha e não salva (ou depois de "Senha errada"): abre o **teclado na tela**.
5. Enquanto conecta, "Conectando a Casa..." (até 20 s para associar e 15 s para o endereço). Resultado na linha de estado:
   - **Conectado a Casa** (ícone verde);
   - **Senha errada para Casa.** (`COR_PERIGO`): A de novo abre o teclado **já com a senha digitada**, para corrigir um caractere;
   - **Casa não respondeu.** (`COR_PERIGO`): longe do roteador ou rede fora do ar.
6. **Y Esquecer** numa rede salva pede confirmação (sozinha na tela, como apagar jogo). O console para de entrar nela sozinho.
7. **X Atualizar** procura de novo. Com a tela parada, o estado real é relido a cada 5 s (a conexão pode cair ou voltar).

A senha só é gravada depois de conectar: uma senha errada não apaga a que funcionava.

## Teclado na tela

![Teclado na tela, camada de maiúsculas](../ui/telas/wifi-teclado.png)

Reutilizável (`teclado.c`): título, rótulo ("Senha de Casa"), ação do START e tamanho mínimo/máximo vêm de quem abre.

| Botão | Ação |
|---|---|
| Direcional | Escolhe a tecla (dá a volta nas bordas; subir da fileira de baixo volta à coluna de onde desceu) |
| A | Digita a tecla (nas especiais: troca a camada, espaço, apaga, OK) |
| B | Apaga o último caractere. Com o campo vazio, volta. Segurado, apaga tudo mas **não** sai (repetição < 350 ms não volta) |
| Y | Espaço |
| L / R | Camada anterior / próxima: `abc` → `ABC` → `#+=` (a atual em destaque na pílula sobre as teclas) |
| START | Confirma (o mesmo que a tecla OK) |

- 10 colunas, 4 fileiras de caracteres e uma de especiais (camada, Espaço, Apagar, OK). As três camadas cobrem todo o ASCII imprimível; números ficam na primeira fileira em todas.
- O cursor começa no **q** (senha costuma começar por letra).
- A tecla em foco é preenchida com a cor da ação (contraste alto nos dois temas).
- O campo mostra o texto **sem ocultar** (no console ninguém olha por cima do ombro, e errar no direcional é fácil) e a contagem "12/63". Texto longo mostra o fim, com "…" no começo.
- Fora do tamanho (senha WPA: 8 a 63), START não confirma e o rótulo vira o aviso em `COR_PERIGO` ("Use de 8 a 63 caracteres.").

## Como funciona

A tela não mexe na rede: faz fork de `.tmp_update/script/network/orange_wifi.sh` com um comando por vez e lê o que ele escreve a cada 250 ms. Busca e conexão levam segundos; a tela nunca espera o script. Busca e releitura do estado são só leitura: uma ação da pessoa (conectar, desligar, esquecer, atualizar) as interrompe.

| Comando | O que faz |
|---|---|
| `ligar` | Grava `"wifi": 1`, liga o rádio (`axp_test wifion`, `wpa_supplicant`, `udhcpc`, como o `update_networking.sh`), procura redes e espera entrar numa salva |
| `desligar` | Grava `"wifi": 0`, para `wpa_supplicant`/`udhcpc`, `axp_test wifioff` |
| `escanear` | `wpa_cli scan` + `scan_results` (sem redes ocultas nem WEP) |
| `estado` | Relê `wpa_cli status` e o IP |
| `conectar <ssid> [senha]` | Rede nova (ou com senha): `add_network` + `select_network` só no `wpa_supplicant` em execução; grava no conf só se conectar. Senha errada = `TEMP-DISABLED` no `list_networks` (ou handshake que nunca completa) |
| `esquecer <ssid>` | Tira o bloco do conf e a rede do `wpa_supplicant` |

Arquivos (chave=valor; SSID sempre em hex, para qualquer nome):

- `/tmp/orange_wifi`: `ligado`, `etapa` (`desligado`, `ligando`, `desligando`, `desconectado`, `conectando`, `conectado`, `erro`), `ssid`, `ip`, `busca`; no fim de um `conectar` que falhou, `falha` (`senha_errada`, `sem_resposta`) e `alvo`.
- `/tmp/orange_wifi_redes`: `<nível 0-3>\t<aberta|senha>\t<salva 0|1>\t<ssid hex>` por linha.

**Persistência:** o interruptor é a chave `"wifi"` do `system.json` (o mesmo do Onion e do firmware), gravada também na cópia por aparelho (`config/system/<uuid>.json`), que o boot copia por cima. No boot, o `update_networking.sh` liga o Wi-Fi se ela for 1. A instalação limpa vem com `"wifi": 0` (`res/miyoo*_system.json`); um cartão que já tinha `/appconfigs/system.json` do firmware mantém o valor dele.

**Redes salvas:** `/appconfigs/wpa_supplicant.conf`, SSID em hex e `psk="..."`, como o orangeServidor grava (o `orange_conectar.sh` lê hex ou aspas). Várias redes podem ficar salvas.

**Para outros módulos:** `wifi.h` expõe `bool wifi_conectado(void)`: a `wlan0` está associada e com IPv4 (no hotspot do Conectar, falso). No simulador (`ORANGE_WIFI`), vale o status do script falso.

## Limites

- Redes ocultas, WEP e WPA-Enterprise não aparecem na lista.
- Sem "mostrar/ocultar senha": o campo sempre mostra.
- Só testado no simulador (`tools/simulador/wifi.sh`) e com o `awk`/`sh` do busybox. Falta confirmar no aparelho: tempos de busca e conexão, o `TEMP-DISABLED` do `wpa_supplicant` do firmware na senha errada e a volta para a rede anterior depois de uma falha.
