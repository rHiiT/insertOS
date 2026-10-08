// Wi-Fi do console (Ajustes > Wi-Fi, docs/ux/wifi.md): interruptor, lista de
// redes, senha pelo teclado na tela. Quem faz o trabalho e o script
// orange_wifi.sh (ORANGE_WIFI no simulador); a tela so le o que ele escreve.
#ifndef ORANGE_WIFI_H
#define ORANGE_WIFI_H

#include <stdbool.h>
#include <stddef.h>

#include <SDL/SDL.h>

// Para outros modulos (ex.: busca de capas): o console esta numa rede com
// endereco, entao ha como tentar a internet. Barato: pode ser chamado a cada
// pedido. No aparelho olha a wlan0 de verdade (no hotspot do Conectar
// celular, a wlan0 fica desligada e isto e falso); com ORANGE_WIFI, o status
// do script do simulador.
bool wifi_conectado(void);

// Interruptor ligado (o "wifi" do system.json, ou o ultimo status do script).
bool wifi_ligado(void);

// Valor curto para a linha dos Ajustes: o nome da rede, "Ligado" ou "Desligado".
void wifi_resumo(char *saida, size_t n);

// Tela do Wi-Fi: abrir, repassar as teclas (false = a tela fechou), desenhar a
// cada quadro. wifi_fechar() so para o temporizador da tela: o comando em
// andamento (ex.: conectar) termina sozinho em segundo plano.
void wifi_abrir(void);
bool wifi_tecla(SDLKey k);
void wifi_desenhar(void);
void wifi_fechar(void);

#endif
