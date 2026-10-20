// Primitivas de desenho e estado do launcher compartilhados entre os modulos
// (insertLauncher.c define; wifi.c, sgdb.c e teclado.c usam). Tokens visuais
// ficam em tokens.h.
#ifndef INSERT_INTERFACE_H
#define INSERT_INTERFACE_H

#include <stdbool.h>
#include <stddef.h>

#include <SDL/SDL.h>
#include <SDL/SDL_ttf.h>

#include "biblioteca.h"
#include "tokens.h"

typedef enum {
    IC_SOL,
    IC_LUA,
    IC_BATERIA_CHEIA,
    IC_BATERIA_MEDIA,
    IC_BATERIA_BAIXA,
    IC_BATERIA_ALERTA,
    IC_PASTA,
    IC_CELULAR,
    IC_WIFI,
    IC_CONECTADO,
    IC_BORDAS,
    IC_CONTROLE,
    IC_SOBRE,
    IC_WIFI_DESLIGADO,
    IC_WIFI_ZERO, // sinal: zero, baixo, alto e IC_WIFI (cheio)
    IC_WIFI_BAIXO,
    IC_WIFI_ALTO,
    IC_CADEADO,
    IC_CAPAS,
    IC_DESEMPENHO,
    IC_VOLUME,
    IC_BATERIA_CARREGANDO,
    NUM_ICONES
} icone_t;

typedef enum { IT_TEXTO,
               IT_BOTAO,
               IT_GATILHO,
               IT_ICONE } item_tipo_t;
typedef struct {
    item_tipo_t tipo;
    const char *texto;
    icone_t icone;
    Uint32 cor; // 0: cor padrao do tipo
} item_t;

// Molde de cartucho de cada sistema e a area do label (foco e vizinho).
typedef struct {
    SDL_Surface *foco, *foco_sombra, *vizinho;
    SDL_Rect label_foco, label_vizinho;
    bool tres_d; // cartucho 3D (cartucho3d.c): foco e vizinho sao o modelo de frente
} molde_t;

// Linha da tabela de atalhos (Ajustes > Controles e mapa do jogo): as teclas
// numa string ("(A)" botao redondo, "+" combinacao, o resto tecla com nome).
typedef struct {
    const char *teclas, *acao; // teclas NULL: titulo de secao
} atalho_t;

typedef enum { ANCORA_ESQ,
               ANCORA_CENTRO,
               ANCORA_DIR } ancora_t;

extern TTF_Font *fonte_body, *fonte_display;
extern SDL_Surface *screen; // tela de desenho (640x480); apresentar() manda para o video
extern jogo_t jogos[MAX_JOGOS];
extern int num_jogos;
extern molde_t moldes[NUM_SISTEMAS];
// Imagem do jogo: tela cheia (true, maior tamanho sem distorcer) ou pixel
// perfect (escala inteira, o padrao). Ajustes e menu rapido trocam; o estado
// guarda ("imagem\t<pixel|cheia>").
extern bool imagem_cheia;

SDL_Color cor_sdl(Uint32 rgb);
Uint32 mapear(SDL_Surface *s, Uint32 rgb);
double ease_out(double t);
void ler_arquivo(const char *arquivo, char *saida, size_t n);
void texto(TTF_Font *f, const char *s, Uint32 rgb, int x, int y, bool centralizado);
int largura_texto(TTF_Font *f, const char *s);
int quebrar(TTF_Font *f, const char *s, int w, char linhas[][MAX_NOME], int max);
SDL_Surface *carregar_png(const char *res, const char *nome);
SDL_Surface *copiar(SDL_Surface *s);
SDL_Surface *superficie_32(int w, int h);
SDL_PixelFormat *formato_32(void);
SDL_Surface *escalar_preencher(SDL_Surface *orig, int w, int h);
// Igual, mas a janela do recorte vai de 0 a 100% da sobra em x e y (50: centro)
SDL_Surface *escalar_preencher_pos(SDL_Surface *orig, int w, int h, int fx, int fy);
void desenhar_icone(icone_t i, int cx, int cy, Uint32 cor);
void retangulo_cortado(int x, int y, int w, int h, Uint32 cor);
void pilula(int x, int y, int w, int h, Uint32 cheia);
void faixa_foco(int x, int y, int w, int h);
void botao_redondo(int x, int cy, const char *letra, Uint32 fundo, Uint32 frente);
void gatilho(int x, int cy, const char *letra, Uint32 fundo, Uint32 frente);
void chip(int x, int cy, ancora_t ancora, Uint32 cheia, const item_t *itens, int n);
void blit_centro(SDL_Surface *s, int cx, int cy);
void desenhar_fundo(void);
void desenhar_topo(const char *centro, const char *posicao);
void desenhar_acoes(const char *botao_esq, const char *rotulo_esq, Uint32 cheia_esq, const char *botao_dir, const char *rotulo_dir);
void apresentar(void);
int teclas_atalho(const char *teclas, int x, int cy, bool desenhar);
void coluna_atalhos(const atalho_t *at, int n, int x);
void esvaziar_cache(void);
void valor_kv(const char *texto, const char *chave, char *saida, size_t n);
void desenhar_qr(const char *conteudo, int cx, int y, int lado_max);
void texto_cortado(TTF_Font *f, const char *s, Uint32 cor, int x, int y, int w, bool centralizado);
void texto_andando(const char *s, Uint32 cor, int cy);
bool salvar_png(const char *arquivo, const Uint8 *rgba, int w, int h);
SDL_Surface *compor_foco(sistema_t s, const char *nome, SDL_Surface *capa, int fx, int fy);
SDL_Surface *montar_previa(int s, const jogo_t *j);
int cartucho_cy(sistema_t s); // centro do cartucho em foco e da pilula do nome: o cartucho alto (insert) desce
int nome_cy(sistema_t s);
void desenhar_tabela_atalhos(bool no_jogo); // Controles e tela do MENU segurado (atalhos.c)
int ler_bateria(void);                      // 0 a 100, -1 sem informacao

#endif
