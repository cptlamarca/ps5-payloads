/* Lmkg TV: tocador de IPTV (Xtream e M3U) para PS5. GPL-3.0-or-later */
#pragma once
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <SDL2/SDL.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define VERSAO "1.2.0"
#define LINKS 8          /* servidores por lista: o principal e os reservas */
#define FONTES 16

/* ---- util.c */
typedef struct Bloco Bloco;
typedef struct { Bloco *b; size_t uso; } Arena;          /* textos e vetores que somem juntos */
void *arena(Arena *a, size_t n);
char *arena_txt(Arena *a, const char *s, size_t n);
void arena_solta(Arena *a);
void registro(const char *f, ...) __attribute__((format(printf, 1, 2)));
void segredo(const char *s);                             /* nunca aparece no registro */
extern char pasta_dados[512], pasta_app[512];
void pastas(const char *argv0);
char *ler_arquivo(const char *c, size_t *n);
int gravar_arquivo(const char *c, const void *d, size_t n);   /* inteiro ou nada */
uint64_t resumo(const char *s, uint64_t h);
double agora(void);
int fio(void *(*f)(void *), void *x);                    /* solto, com 1 MB de pilha */
int fio_junto(pthread_t *t, void *(*f)(void *), void *x);
char *sem_caso(const char *s, char *d, size_t n);        /* minusculas e sem acento, para a busca */
#define COPIA(d, s) snprintf((d), sizeof(d), "%s", (s))

/* ---- idiomas.c */
enum { PT, EN, RU }; extern int idioma; void idioma_definir(void);   /* pelo ajuste ou pelo PS5 */
const char *T(const char *s) __attribute__((format_arg(1))); const char *T_montado(const char *s); int eh_texto(const char *s);

/* ---- json.c: le um valor por vez; as listas enormes passam um objeto de cada vez */
typedef struct Json { struct Json *filho, *irmao; const char *chave, *txt; char tipo; } Json;   /* tipo: { [ s n t f 0 */
Json *json_ler(Arena *a, const char **p, const char *fim);
int json_lista(const char **p, const char *fim);         /* entra na lista; 0 se nao e uma */
Json *json_item(Arena *a, const char **p, const char *fim);   /* NULL no fim */
const Json *json_de(const Json *o, const char *chave);
const char *json_txt(const Json *o, const char *chave);  /* "" se nao ha */
long long json_num(const Json *o, const char *chave, long long se_nao);

/* ---- fontes.c */
enum { VIVO, FILME, SERIE, TIPOS };
enum { XTREAM, M3U };
typedef struct { int ok, ms; char erro[80]; } Situacao;
typedef struct {
    char id[20], nome[80]; int tipo, n, atual; char link[LINKS][512], usuario[128], senha[128], agente[160];
    Situacao sit[LINKS]; char validade[24]; int conexoes;
} Fonte;
extern Fonte fontes[FONTES]; extern int n_fontes, fonte_ativa;
void fontes_ler(void);
void fontes_gravar(void);
void fonte_arrumar(Fonte *f);                            /* limpa os links; get.php vira Xtream */
int fonte_por(const Fonte *f);                           /* nova (ou de mesmo id); -1 cheio */
void fonte_tirar(int i);

typedef struct { const char *nome, *id; int n, fora; } Grupo;   /* fora: 1 escondida pelo usuario, 2 conteudo adulto trancado */
typedef struct { const char *nome, *logo, *url, *ext, *busca, *fundo, *meta, *sinopse; int64_t id, novo; int grupo; uint64_t chave; int temporada, numero, arquivo; const char *quando; int minutos; } Item;   /* arquivo: dias guardados no servidor; quando e minutos: um programa que ja passou */
typedef struct { Arena a; Grupo *g; int ng; Item *i; int n; double lido; int do_disco; } Lista;
void lista_solta(Lista *l);
typedef struct { char *d; size_t n, cap; int http; char erro[120]; } Resposta;
int baixar(const char *url, const char *agente, int segundos, size_t max, Resposta *r, atomic_int *parar);   /* 0 deu certo */
extern atomic_llong baixados;                             /* da lista que esta vindo agora */
void etapa(const char *f, ...) __attribute__((format(printf, 1, 2))); void etapa_ler(char *d, size_t n);   /* o que a rede esta fazendo */
int fonte_conectar(Fonte *f, char *erro, size_t n, atomic_int *parar);   /* acha um servidor que responda: 0 achou */
Lista *fonte_lista(Fonte *f, int tipo, int so_disco, char *erro, size_t n, atomic_int *parar);
Lista *fonte_episodios(Fonte *f, int64_t serie, char *erro, size_t n);
int fonte_enderecos(const Fonte *f, int tipo, const Item *i, char d[][1200], int servidor[], int max);
typedef struct { char titulo[160]; long long ini, fim; char quando[20]; } Programa;
int fonte_guia(Fonte *f, int64_t id, Programa *p, int max);
int fonte_passados(Fonte *f, int64_t id, int dias, Programa *p, int max);
typedef struct { char meta[200], sinopse[900], fundo[500]; } Detalhes;
int fonte_detalhes(Fonte *f, int64_t id, Detalhes *d);

/* ---- pessoal.c: ajustes, perfis e o que cada perfil guarda */
typedef struct { uint64_t *v; int n, cap, max; char arq[32]; } Marcas;    /* favoritos e recentes */
extern Marcas favoritos, recentes;
int marcado(const Marcas *m, uint64_t k);                /* posicao ou -1 */
void marcar(Marcas *m, uint64_t k, int por);
double posicao_de(uint64_t k, double *dur); void posicao_por(uint64_t k, double s, double dur);
typedef struct { uint64_t serie, ep; int t, n; } Ultimo;  /* o episodio em que cada serie ficou */
const Ultimo *ultimo_de(uint64_t serie); void ultimo_por(uint64_t serie, uint64_t ep, int t, int n);
void categorias_aplicar(const char *fonte, int tipo, Lista *l, int *ordem);      /* preenche fora e a ordem dos grupos */
void categoria_gravar(const char *fonte, int tipo, const Lista *l, const int *ordem);
#define PERFIS 6
typedef struct { char id[12], nome[60]; int infantil; } Perfil;
extern Perfil perfis[PERFIS]; extern int n_perfis, perfil_ativo, adulto_aberto;
void perfis_ler(void); void perfis_gravar(void); void perfil_usar(int i); int perfil_novo(const char *nome); void perfil_tirar(int i);
int senha_certa(const char *s); void senha_por(const char *s);                  /* "" tira a senha */
typedef struct { int buffer, formato, conferir, desentrelacar, intro, final, proximo, leg, leg_tam, leg_fundo, celular, nitidez, idioma, avisado; char senha[20], pin[8]; } Ajustes;
enum { LEG_NAO, LEG_AUTO, LEG_PT, LEG_EN, LEG_ES, LEG_RU }; enum { INTRO_PERGUNTA, INTRO_SOZINHO, INTRO_NAO };
extern Ajustes ajustes;
void ajustes_ler(void); void ajustes_gravar(void);

/* ---- abertura.c: reconhece a abertura da serie pelo som */
typedef struct Abertura Abertura;
Abertura *ab_abrir(uint64_t serie, uint64_t ep, int final);     /* final: os creditos, e nao a abertura */
void ab_resto(Abertura *a, double r); double ab_resto_de(Abertura *a);
void ab_som(Abertura *a, const int16_t *s, int n, double t);   /* estereo a 48 kHz; t: segundos desde o comeco */
int ab_trecho(Abertura *a, double *ini, double *fim);          /* 1: a abertura deste episodio e conhecida */
int ab_marcar(Abertura *a, double t);                          /* "a abertura acaba aqui" */
void ab_guardar(Abertura *a); void ab_solta(Abertura *a);

/* ---- player.c */
typedef struct Player Player;
typedef struct { int estado, servidor, tentativa, total, video_w, video_h, faixa, faixas, legendas, legenda, fim, intro, final, pulando; double pos, dur, buffer, fps, intro_fim, mem_ini, mem_fim;   /* mem: o trecho que ja esta na memoria */ char msg[200], codec[40]; } Situ;
enum { ABRINDO, CARREGANDO, TOCANDO, PAUSADO, FALHOU };
Player *player_abrir(const Fonte *f, int tipo, const Item *i, double de, uint64_t serie);
void player_fechar(Player *p);
int player_quadro(Player *p, SDL_Surface *d, int formato, int de_novo);   /* 1: desenhou um quadro novo */
void player_situacao(Player *p, Situ *s);
void player_pausa(Player *p); void player_pular(Player *p, double s); void player_ir(Player *p, double t);
typedef struct { int legenda, i, sel; char nome[100]; } Faixa; int player_faixas(Player *p, Faixa *f, int max); void player_escolher(Player *p, int legenda, int i);   /* legenda -1: nenhuma */
void player_legenda(Player *p, int base); double player_atraso(Player *p, double d); int player_marcar(Player *p); int player_marcar_final(Player *p);
int player_audio(void);
void tela_virou(void); void tela_espera(void);           /* o ritmo da tela */
extern int player_leg_pref; extern char player_som_pref[80];

/* ---- desenho.c */
typedef struct { int x, y, w, h; } Caixa;
extern SDL_Surface *tela; extern Caixa corte;              /* nada sai do corte */
enum { PEQ, ROT, TXT, SUB, TIT, GDE, LG0, LG1, LG2, LG3, NF };       /* 22, 24 forte, 28, 32 forte, 44 forte, 76 forte; legendas */
#define COR(r, g, b) (0xff000000u | (uint32_t)(b) << 16 | (uint32_t)(g) << 8 | (uint32_t)(r))
#define FUNDO COR(17, 14, 24)
#define LATERAL COR(24, 19, 34)
#define PAINEL COR(34, 29, 45)
#define PAINEL2 COR(50, 43, 64)
#define REALCE COR(255, 138, 76)
#define BRANCO COR(244, 240, 250)
#define CINZA COR(178, 170, 194)
#define FRACO COR(122, 113, 142)
#define AMARELO COR(255, 200, 70)
#define VERMELHO COR(255, 98, 98)
#define VERDE COR(70, 210, 130)
int desenho_abrir(void);
void caixa(int x, int y, int w, int h, int r, uint32_t cor, int alfa);
void degrade(int y, int h, int de, int ate);             /* preto, de uma opacidade a outra */
int texto(int f, int x, int y, int max, uint32_t cor, const char *s);      /* corta com ...; volta a largura */
int texto_dir(int f, int x, int y, uint32_t cor, const char *s);
int largura(int f, const char *s);
int altura(int f);
void texto_contorno(int f, int cx, int y, const char *s);   /* centrado, branco de borda preta */
void figura(const uint32_t *px, int w, int h, Caixa c);     /* com transparencia, esticada */
int paragrafo(int f, int x, int y, int max, int linhas, uint32_t cor, const char *s);
enum { B_X, B_O, B_Q, B_T, B_L1R1, B_L2R2, B_OPT, B_CIMABAIXO, B_LADOS };
int botao(int x, int y, int b, const char *s);           /* o simbolo e o que ele faz; volta o proximo x */
void girando(int cx, int cy, int r);
enum { I_BUSCA, I_FILME, I_SERIE, I_TV, I_GUIA, I_AJUSTE, I_ESTRELA, I_CELULAR, I_PLAY, I_LISTA, I_PAUSA, NI };
void icone(int i, int x, int y, uint32_t cor, int alfa);  /* 48 x 48 */
void contorno(Caixa c, int r, int g, uint32_t cor, int alfa);     /* borda por fora */
void brilho(Caixa c, int r, uint32_t cor);               /* a luz em volta do escolhido */
enum { CAPA, CANAL, PANO };                              /* capa recortada; logo inteiro; fundo do destaque */
int imagem(const char *url, int modo, Caixa c, int alfa); /* 0 ainda nao ha */
void imagens_esquecer(void);
extern atomic_int imagens_novas;
void qr(const char *s, int x, int y, int lado);

/* ---- web.c: cadastro pelo celular */
int web_abrir(char *endereco, size_t n, char *pin);      /* 0 no ar */
void web_fechar(void);
extern atomic_int web_mudou;
typedef struct { char op[16], a[200], b[40]; } PedidoWeb; int web_pedido(PedidoWeb *p); void web_resposta(const char *json);   /* o que o celular pediu, atendido pelo fio da tela */
size_t web_json(char *d, size_t n, const char *s);
