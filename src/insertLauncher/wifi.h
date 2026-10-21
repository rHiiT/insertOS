// Wi-Fi do console (Ajustes > Wi-Fi, docs/ux/wifi.md): interruptor, lista de
// redes, senha pelo teclado na tela. Quem faz o trabalho e o script
// insert_wifi.sh (INSERT_WIFI no simulador); a tela so le o que ele escreve.
#ifndef INSERT_WIFI_H
#define INSERT_WIFI_H

#include <stdbool.h>
#include <stddef.h>

#include <SDL/SDL.h>

// Para outros modulos (ex.: busca de capas): o console esta numa rede com
// endereco, entao ha como tentar a internet. Barato: pode ser chamado a cada
// pedido. No aparelho olha a wlan0 de verdade (no hotspot do Conectar
// celular, a wlan0 fica desligada e isto e falso); com INSERT_WIFI, o status
// do script do simulador.
bool wifi_conectado(void);

// Interruptor ligado (o "wifi" do system.json, ou o ultimo status do script).
bool wifi_ligado(void);

// Sem uso, o Wi-Fi de casa desliga sozinho (insert_wifi_vigia.sh). Quem usa a
// internet marca o uso (cria /tmp/insert_wifi_uso): barato, pode ser a cada
// pedido. wifi_ocioso_ms: o tempo sem uso ate desligar (300 s ou
// INSERT_WIFI_OCIOSO_S), que tambem fecha o Conectar celular sem pedidos.
void wifi_marcar_uso(void);
Uint32 wifi_ocioso_ms(void);

// Valor curto para a linha dos Ajustes: o nome da rede, "Ligado" ou "Desligado".
void wifi_resumo(char *saida, size_t n);

// Interruptor sem abrir a tela (menu rapido): estado para desenhar (`mudando`
// enquanto o script liga ou desliga) e liga/desliga, sem esperar o script.
void wifi_rapido(bool *ligado, bool *mudando);
void wifi_alternar(void);

// Tela do Wi-Fi: abrir, repassar as teclas (false = a tela fechou), desenhar a
// cada quadro. wifi_fechar() so para o temporizador da tela: o comando em
// andamento (ex.: conectar) termina sozinho em segundo plano.
void wifi_abrir(void);
bool wifi_tecla(SDLKey k);
void wifi_desenhar(void);
void wifi_fechar(void);

#endif
