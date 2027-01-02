/* main.c: as telas. Menu a esquerda, destaque em cima e uma fileira por categoria. */
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include "tv.h"
#define snprintf(d, n, f, ...) snprintf(d, n, T(f), ##__VA_ARGS__)   /* os modelos de texto tambem tem traducao */
#if defined(__PROSPERO__)
int sceSystemServiceParamGetInt(int, int *); int sceSystemServiceLoadExec(const char *, char *const *);
#endif
pthread_mutex_t mfontes = PTHREAD_MUTEX_INITIALIZER;
enum { T_CIMA, T_BAIXO, T_ESQ, T_DIR, T_X, T_O, T_Q, T_T, T_L1, T_R1, T_L2, T_R2, T_OPT, T_L3, NT };
enum { S_BUSCA, S_FILMES, S_SERIES, S_TV, S_GUIA, S_AJUSTES, S_AJUDA, NS };
static const char *const nome_sec[] = { "Buscar", "Filmes", "Séries", "TV ao vivo", "Guia de TV", "Ajustes", "Ajuda" };
static int sujo = 1, sair, sec = S_TV, no_menu = 1; static double t_sel;   /* quando a escolha mudou pela ultima vez */
static char aviso_t[200]; static double aviso_ate; static int aviso_mau;
static int fuso_ok; static long fuso;
static void hora(time_t t, struct tm *m) { if (fuso_ok) { t += fuso; gmtime_r(&t, m); } else localtime_r(&t, m); }
static void aviso(int mau, const char *f, ...) { va_list a; va_start(a, f); vsnprintf(aviso_t, sizeof aviso_t, T(f), a); va_end(a); aviso_ate = agora() + 4; aviso_mau = mau; sujo = 1; }
static int lim(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

/* ======================================= fileiras */
typedef struct { const char *nome; int tipo; const Lista *l; int *i, n, sel; float desl; int g; } Fileira;   /* g: a categoria, ou -1 */
typedef struct { Fileira *f; int n, sel; int *mem[3]; float y; } Vitrine;
static Lista *listas[TIPOS], *eps; static Vitrine vit[TIPOS], vbusca, veps; static char serie_nome[200], serie_meta[200], serie_fundo[500], serie_capa[500], serie_sin[900]; static int em_serie; static uint64_t serie_chave; static int *ordem_g[TIPOS]; static char fonte_id[20];
static const Item *item_de(const Fileira *f, int k) { return &f->l->i[f->i[k]]; }
static void vit_solta(Vitrine *v) { free(v->f); for (int i = 0; i < 3; i++) free(v->mem[i]); memset(v, 0, sizeof *v); }
static int alto(int tipo) { return tipo == VIVO ? 274 : 452; }
static const Lista *ord_l; static int mais_novo(const void *a, const void *b) { int64_t x = ord_l->i[*(const int *)a].novo, y = ord_l->i[*(const int *)b].novo; return x < y ? 1 : x > y ? -1 : 0; }
static void fila_por(Vitrine *v, const char *nome, int tipo, const Lista *l, int *i, int n) { if (n) v->f[v->n++] = (Fileira){ nome, tipo, l, i, n, 0, 0, -1 }; }
static void montar(Vitrine *v, const Lista *l, int tipo, int extras) {
    char antes[200] = ""; int sel = 0, ant_n = v->sel; float y = v->y; uint64_t ch = 0; if (v->n) { const Fileira *f = &v->f[v->sel]; COPIA(antes, f->nome); sel = f->sel; ch = item_de(f, sel)->chave; } vit_solta(v); if (!l) return;
    int *og = NULL; if (extras) { og = ordem_g[tipo] = realloc(ordem_g[tipo], ((size_t)l->ng + 1) * sizeof *og); categorias_aplicar(fonte_id, tipo, (Lista *)(uintptr_t)l, og); }
    v->f = calloc((size_t)l->ng + 4, sizeof *v->f); int *ini = calloc((size_t)l->ng + 1, sizeof *ini), *t = malloc(((size_t)l->n + 1) * sizeof *t), *p = v->mem[1] = malloc(400 * 3 * sizeof *p); v->mem[0] = t;
    if (extras && l->n) {
        const Marcas *const m[] = { &recentes, &favoritos }; static const char *const nm[] = { "Continuar assistindo", "Favoritos" };
        for (int q = 0; q < 2; q++) { int n = 0, *d = p + q * 400, max = m[q]->n < 400 ? m[q]->n : 400, *onde = malloc((size_t)(max + 1) * sizeof *onde); for (int k = 0; k < max; k++) onde[k] = -1; if (max) for (int k = 0; k < l->n; k++) for (int z = 0; z < max; z++) if (m[q]->v[z] == l->i[k].chave) { if (!(l->g[l->i[k].grupo].fora & 2) && (q || tipo != FILME || posicao_de(l->i[k].chave, NULL) > 0)) onde[z] = k; break; } for (int k = 0; k < max; k++) if (onde[k] >= 0) d[n++] = onde[k]; free(onde); fila_por(v, q ? nm[1] : tipo == VIVO ? "Vistos por último" : nm[0], tipo, l, d, n); }
        if (tipo != VIVO) { int *o = malloc((size_t)l->n * sizeof *o), n = 0; for (int k = 0; k < l->n; k++) if (l->i[k].novo > 0 && !l->g[l->i[k].grupo].fora) o[n++] = k; ord_l = l; if (n) { qsort(o, (size_t)n, sizeof *o, mais_novo); n = n > 60 ? 60 : n; memcpy(p + 800, o, (size_t)n * sizeof *o); fila_por(v, "Adicionados recentemente", tipo, l, p + 800, n); } free(o); }
    }
    int s = 0; for (int g = 0; g < l->ng; g++) { ini[g] = s; s += l->g[g].n; } for (int k = 0; k < l->n; k++) t[ini[l->i[k].grupo]++] = k;
    for (int z = 0; z < l->ng; z++) { int g = og ? og[z] : z, n0 = v->n; if (l->g[g].fora) continue; fila_por(v, l->g[g].nome, tipo, l, t + ini[g] - l->g[g].n, l->g[g].n); if (v->n > n0) v->f[v->n - 1].g = g; } free(ini);
    if (antes[0]) { v->sel = lim(ant_n, 0, v->n ? v->n - 1 : 0); for (int k = 0; k < v->n; k++) if (!strcmp(v->f[k].nome, antes)) { v->sel = k; Fileira *f = &v->f[k]; f->sel = lim(sel, 0, f->n - 1); for (int z = 0; z < f->n; z++) if (item_de(f, z)->chave == ch) { f->sel = z; break; } f->desl = (float)f->sel; break; } v->y = y; }
}
static void remontar(void) { for (int t = 0; t < TIPOS; t++) montar(&vit[t], listas[t], t, 1); sujo = 1; }

/* ======================================= busca */
static char termo[80];
static void buscar(void) {
    vit_solta(&vbusca); if (strlen(termo) < 2) return;
    char b[120]; sem_caso(termo, b, sizeof b); vbusca.f = calloc(3, sizeof *vbusca.f); static const int ordem[] = { VIVO, FILME, SERIE }; static const char *const nm[] = { "TV ao vivo", "Filmes", "Séries" };
    for (int q = 0; q < 3; q++) { const Lista *l = listas[ordem[q]]; int *d = vbusca.mem[q] = malloc(200 * sizeof *d), n = 0; if (!l) continue;
        for (int k = 0; k < l->n && n < 200; k++) if (!l->g[l->i[k].grupo].fora && !strncmp(l->i[k].busca, b, strlen(b))) d[n++] = k;
        for (int k = 0; k < l->n && n < 200; k++) if (!l->g[l->i[k].grupo].fora && strncmp(l->i[k].busca, b, strlen(b)) && strstr(l->i[k].busca, b)) d[n++] = k;
        fila_por(&vbusca, nm[q], ordem[q], l, d, n); }
}

/* ======================================= carregar as listas (outro fio) */
static atomic_int geracao; static pthread_mutex_t mc = PTHREAD_MUTEX_INITIALIZER; static Lista *chegou[TIPOS]; static int chegou_sim[TIPOS]; static char andamento[200]; static int carregando, andamento_mau; static atomic_int novidade, parar_carga;
typedef struct { int ger, forcar; Fonte f; } Carga;
static void posta(int ger, int tipo, Lista *l) { pthread_mutex_lock(&mc); if (ger == atomic_load(&geracao)) { if (chegou_sim[tipo]) lista_solta(chegou[tipo]); chegou[tipo] = l; chegou_sim[tipo] = 1; } else lista_solta(l); pthread_mutex_unlock(&mc); atomic_store(&novidade, 1); }
static void diz(int ger, int mau, int fim, const char *f, ...) { va_list a; va_start(a, f); pthread_mutex_lock(&mc); if (ger == atomic_load(&geracao)) { vsnprintf(andamento, sizeof andamento, T(f), a); andamento_mau = mau; if (fim) carregando = 0; } pthread_mutex_unlock(&mc); va_end(a); atomic_store(&novidade, 1); }
static void guarda_fonte(const Fonte *f) { pthread_mutex_lock(&mfontes); for (int i = 0; i < n_fontes; i++) if (!strcmp(fontes[i].id, f->id)) { fontes[i].atual = f->atual; memcpy(fontes[i].sit, f->sit, sizeof f->sit); COPIA(fontes[i].validade, f->validade); fontes[i].conexoes = f->conexoes; } pthread_mutex_unlock(&mfontes); }
/* o vigia: se a tela ou a carga da lista pararem, o registro diz em que ponto */
static atomic_llong pulso; static atomic_int carga_viva; static pthread_t fio_tela, fio_carga; static double carga_t0;
static void *vigia(void *x) {
    long long p0 = -1, b0 = -1; int pt = 0, pc = 0, dt = 0, dc = 0; char e0[200] = "", e[200];
#ifdef NATIVO
    extern char memoria_txt[]; SDL_Delay(1500); registro("memoria: %s", memoria_txt); int queda_onde(pthread_t);
#else
#define queda_onde(t) (void)(t)
#endif
    for (;; SDL_Delay(1000)) {
        long long p = atomic_load(&pulso), b = atomic_load(&baixados); etapa_ler(e, sizeof e); pt = p == p0 ? pt + 1 : 0; p0 = p; pc = atomic_load(&carga_viva) && b == b0 && !strcmp(e, e0) ? pc + 1 : 0; b0 = b; COPIA(e0, e);
        if (pt && pt % 8 == 0 && dt < 3) { dt++; registro("TELA PARADA ha %d s", pt); queda_onde(fio_tela); SDL_Delay(300); }
        if (pc && pc % 15 == 0 && dc < 4) { dc++; registro("CARGA PARADA ha %d s; ultima coisa: %s", pc, e); queda_onde(fio_carga); }
    } return x;
}
static void *carga_(void *);
static void *carga(void *x) { fio_carga = pthread_self(); atomic_fetch_add(&carga_viva, 1); carga_(x); etapa("%s", ""); atomic_fetch_sub(&carga_viva, 1); return NULL; }
static void com_detalhe(char *b, size_t n) { double m = (double)atomic_load(&baixados) / 1048576; size_t o = strlen(b); if (m >= .05 && atomic_load(&carga_viva) && strstr(b, "...") && strcmp(b, T("Procurando o servidor..."))) snprintf(b + o, n - o, " %.1f MB", m); }
static void *carga_(void *x) {
    Carga *c = x; Fonte *f = &c->f; char e[160] = ""; double velha = 0; int tem = 0; static const int ordem[] = { VIVO, FILME, SERIE }; static const char *const nm[] = { "a TV ao vivo", "os filmes", "as séries" };
    while (atomic_load(&parar_carga) > 1) usleep(20000);   /* a carga anterior termina */
    for (int q = 0; q < 3; q++) { Lista *l = fonte_lista(f, ordem[q], 1, e, sizeof e, NULL); if (l) { tem++; if (l->lido > velha) velha = l->lido; posta(c->ger, ordem[q], l); } }
    diz(c->ger, 0, 0, "Procurando o servidor..."); if (fonte_conectar(f, e, sizeof e, NULL)) { guarda_fonte(f); diz(c->ger, 1, 1, tem ? "%s. Mostrando a lista guardada." : "%s", T_montado(e)); free(c); return NULL; }
    guarda_fonte(f); if (f->atual) diz(c->ger, 0, 0, "Servidor principal fora do ar. Usando o reserva %d.", f->atual);
    if (c->forcar || tem < 3 || velha > 12 * 3600) { int ruim = 0; for (int q = 0; q < 3 && c->ger == atomic_load(&geracao); q++) { diz(c->ger, 0, 0, "Baixando %s...", T(nm[q])); Lista *l = fonte_lista(f, ordem[q], 0, e, sizeof e, NULL); if (l) posta(c->ger, ordem[q], l); else ruim = 1; } guarda_fonte(f); if (ruim && !tem) { diz(c->ger, 1, 1, "%s", e); free(c); return NULL; } }
    diz(c->ger, 0, 1, f->atual ? "Usando o servidor reserva %d" : "", f->atual); free(c); return NULL;
}
static void carregar(int forcar) {
    int g = atomic_fetch_add(&geracao, 1) + 1; pthread_mutex_lock(&mfontes); int ha = n_fontes > 0; Carga *c = calloc(1, sizeof *c); c->ger = g; c->forcar = forcar; if (ha) c->f = fontes[fonte_ativa]; COPIA(fonte_id, c->f.id); pthread_mutex_unlock(&mfontes);
    pthread_mutex_lock(&mc); for (int t = 0; t < TIPOS; t++) { if (chegou_sim[t]) lista_solta(chegou[t]); chegou_sim[t] = 0; } andamento[0] = 0; carregando = ha; carga_t0 = agora(); pthread_mutex_unlock(&mc);
    if (!ha || fio(carga, c)) { free(c); carregando = 0; }
}
static void trocar_fonte(void) { em_serie = 0; vit_solta(&veps); vit_solta(&vbusca); for (int t = 0; t < TIPOS; t++) { vit_solta(&vit[t]); lista_solta(listas[t]); listas[t] = NULL; } termo[0] = 0; carregar(0); sujo = 1; }
static Fonte ativa(void) { Fonte f; memset(&f, 0, sizeof f); pthread_mutex_lock(&mfontes); if (n_fontes) f = fontes[fonte_ativa]; pthread_mutex_unlock(&mfontes); return f; }
static void remontar_tudo(void) { buscar(); remontar(); }
static void receber(void) {
    if (!atomic_exchange(&novidade, 0)) return;
    for (int t = 0; t < TIPOS; t++) { Lista *l = NULL; int ha; pthread_mutex_lock(&mc); ha = chegou_sim[t]; l = chegou[t]; chegou_sim[t] = 0; chegou[t] = NULL; pthread_mutex_unlock(&mc); if (!ha) continue; Lista *v = listas[t]; listas[t] = l; montar(&vit[t], l, t, 1); buscar(); lista_solta(v); } sujo = 1;
}

/* ======================================= guia, detalhes e episodios (um fio ajudante) */
typedef struct { int64_t id; double lido, pedido; int n, e; Programa p[8]; } Guia;
static Guia guias[300]; static int64_t det_id = -1; static Detalhes det; static int det_e; static int64_t serie_id; static int serie_e, serie_ger; static Lista *serie_l; static char serie_erro[160]; static pthread_mutex_t mg = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cg = PTHREAD_COND_INITIALIZER;
static void *ajudante(void *x) {
    for (;;) {
        pthread_mutex_lock(&mg); Guia *g = NULL; double t = agora(); int q = serie_e == 1 ? 1 : det_e == 1 ? 2 : 0;
        if (!q) { for (int i = 0; i < 300; i++) if (guias[i].e == 1) { if (t - guias[i].pedido > 2) { guias[i].e = 0; guias[i].id = -1; } else if (!g || guias[i].pedido > g->pedido) g = &guias[i]; } if (!g) { pthread_cond_wait(&cg, &mg); pthread_mutex_unlock(&mg); continue; } g->e = 2; }
        int64_t id = q == 1 ? serie_id : q == 2 ? det_id : g->id; int ger = atomic_load(&geracao); if (q == 1) serie_e = 2; if (q == 2) det_e = 2; pthread_mutex_unlock(&mg); Fonte f = ativa();
        if (q == 1) { char e[160]; Lista *l = fonte_episodios(&f, id, e, sizeof e); pthread_mutex_lock(&mg); if (serie_id == id && serie_e == 2 && ger == atomic_load(&geracao)) { serie_l = l; COPIA(serie_erro, e); serie_e = 3; serie_ger = ger; } else lista_solta(l); pthread_mutex_unlock(&mg); }
        else if (q == 2) { Detalhes d; fonte_detalhes(&f, id, &d); pthread_mutex_lock(&mg); if (det_id == id) { det = d; det_e = 3; } pthread_mutex_unlock(&mg); }
        else { Programa p[8]; int n = fonte_guia(&f, id, p, 8); pthread_mutex_lock(&mg); memcpy(g->p, p, sizeof p); g->n = n; g->e = 3; g->lido = agora(); pthread_mutex_unlock(&mg); }
        atomic_store(&novidade, 1);
    } return x;
}
static int guia_de(int64_t id, Programa *p, int max) {   /* -1: ainda nao sei */
    if (id < 0) return 0;
    double t = agora(); int velho = -1, n = -1; pthread_mutex_lock(&mg); Guia *g = NULL;
    for (int i = 0; i < 300; i++) { if (guias[i].id == id && guias[i].e) { g = &guias[i]; break; } if (guias[i].e != 2 && (velho < 0 || guias[i].pedido < guias[velho].pedido)) velho = i; }
    if (!g && velho >= 0) { g = &guias[velho]; g->id = id; g->e = 1; g->n = 0; }
    if (g) { g->pedido = t; if (g->e == 3) { time_t h = time(NULL); n = 0; for (int i = 0; i < g->n && n < max; i++) if (g->p[i].fim > h) p[n++] = g->p[i]; if (t - g->lido > (g->n && !n ? 60 : 1800)) g->e = 1; } if (g->e == 1) pthread_cond_signal(&cg); }
    pthread_mutex_unlock(&mg); return n;
}
static void esquecer_guias(void) { pthread_mutex_lock(&mg); for (int i = 0; i < 300; i++) if (guias[i].e != 2) { guias[i].e = 0; guias[i].id = -1; } det_id = -1; det_e = 0; serie_e = 0; pthread_mutex_unlock(&mg); }

/* ======================================= o que esta na tela */
enum { M_NADA, M_TECLADO, M_QR, M_FORM, M_GRUPOS, M_PERGUNTA, M_PERFIL, M_PASSADOS, M_RETOMAR, M_MENSAGEM }; static int modal;
static Player *pl; static char pl_nome[300], pl_grupo[200], pl_logo[500]; static int pl_tipo; static int64_t pl_id; static uint64_t pl_chave; static double pl_osd, pl_salvo; static Vitrine *pl_v; static int pl_arquivo;
enum { V_NADA, V_FAIXAS, V_CANAIS }; static int painel, prox_nao, intro_ja; static double final_em;   /* o que esta por cima do video */
static Vitrine *visivel(void) { return em_serie ? &veps : sec == S_BUSCA ? &vbusca : sec == S_FILMES ? &vit[FILME] : sec == S_SERIES ? &vit[SERIE] : sec == S_TV ? &vit[VIVO] : NULL; }
static const Item *escolhido(void) { Vitrine *v = visivel(); return v && v->n ? item_de(&v->f[v->sel], v->f[v->sel].sel) : NULL; }
static void tempo(double s, char *d, size_t n);
static int do_zero;   /* a resposta a "continuar de onde parou?" */
static void tocar(const Item *i, int tipo, const char *grupo, Vitrine *v) {
    Fonte f = ativa(); player_fechar(pl); double de = tipo == VIVO || do_zero ? 0 : posicao_de(i->chave, NULL); do_zero = 0; if (v != &veps || pl_v != &veps || !pl) { player_leg_pref = -1; player_som_pref[0] = 0; } painel = V_NADA; prox_nao = intro_ja = 0; final_em = 0; pl_arquivo = tipo == VIVO ? i->arquivo : 0; pl_tipo = tipo; pl_id = tipo == VIVO ? i->id : -1; pl_chave = i->chave; pl_v = v; COPIA(pl_grupo, grupo); COPIA(pl_logo, i->logo); pl_salvo = agora();
    if (v == &veps) { snprintf(pl_nome, sizeof pl_nome, "%.140s  ·  T%d E%d", serie_nome, i->temporada, i->numero); } else COPIA(pl_nome, i->nome);
    registro("tocar %s", pl_nome); pl = player_abrir(&f, tipo, i, de, v == &veps ? serie_chave : 0); pl_osd = agora() + 6; if (v == &veps) { ultimo_por(serie_chave, i->chave, i->temporada, i->numero); marcar(&recentes, serie_chave, 1); } else if (!i->quando) marcar(&recentes, i->chave, 1); if (de > 1) { char t[20]; tempo(de, t, sizeof t); aviso(0, "Continuando de %s", t); }
}
static void abrir_serie(const Item *i) { Fonte f = ativa(); COPIA(serie_nome, i->nome); COPIA(serie_meta, i->meta); COPIA(serie_fundo, i->fundo); COPIA(serie_capa, i->logo); COPIA(serie_sin, i->sinopse); serie_chave = i->chave; marcar(&recentes, i->chave, 1); if (f.tipo == M3U) return; pthread_mutex_lock(&mg); serie_id = i->id; serie_e = 1; pthread_cond_signal(&cg); pthread_mutex_unlock(&mg); vit_solta(&veps); lista_solta(eps); eps = NULL; em_serie = 1; sujo = 1; t_sel = agora(); }
static int ret_sel, ret_volta; static double ret_s, ret_d; static uint64_t ret_chave; static char ret_nome[300];
static int retomar(uint64_t k, const char *nome) { ret_s = posicao_de(k, &ret_d); if (ret_s < 1) return 0; ret_chave = k; COPIA(ret_nome, nome); ret_sel = 0; ret_volta = modal; modal = M_RETOMAR; sujo = 1; return 1; }
static void escolher_ja(void) { Vitrine *v = visivel(); const Item *i = escolhido(); if (!i) return; Fileira *f = &v->f[v->sel]; if (!em_serie && f->tipo == SERIE && !i->url) abrir_serie(i); else tocar(i, em_serie ? SERIE : f->tipo, f->nome, v); }
static const Item *proximo_ep(void) { const Vitrine *v = pl_v; if (!pl || v != &veps || !v->n) return NULL; const Fileira *f = &v->f[v->sel]; return f->sel + 1 < f->n ? item_de(f, f->sel + 1) : v->sel + 1 < v->n ? item_de(&v->f[v->sel + 1], 0) : NULL; }
static void guarda_posicao(const Situ *s) {
    if (pl_tipo == VIVO || s->dur <= 60) return;
    int fim = s->fim || (s->final && s->pos > s->dur * .85) || s->pos > s->dur * .95; if (fim || s->pos > 30) posicao_por(pl_chave, fim ? 0 : s->pos, s->dur);
    const Item *i = fim ? proximo_ep() : NULL; if (i) ultimo_por(serie_chave, i->chave, i->temporada, i->numero);
}
static void escolher(void) {
    Vitrine *v = visivel(); const Item *i = escolhido(); if (!i) return; Fileira *f = &v->f[v->sel]; if (!(!em_serie && f->tipo == SERIE && !i->url) && (em_serie || f->tipo != VIVO)) { char n[300]; if (em_serie) snprintf(n, sizeof n, "%.140s  ·  T%d E%d", serie_nome, i->temporada, i->numero); else COPIA(n, i->nome); if (retomar(i->chave, n)) return; }
    escolher_ja();
}
static void parar_video(void) {
    if (!pl) return;
    Situ s; player_situacao(pl, &s); guarda_posicao(&s); player_fechar(pl); pl = NULL; painel = V_NADA; remontar();
}
static void zapear(int d) {
    Vitrine *v = pl_v; if (!v || !v->n) return; Situ s0; player_situacao(pl, &s0); int ja = d != 0; if (ja) guarda_posicao(&s0); Fileira *f = &v->f[v->sel]; int k = f->sel + d; if (v == &veps && k >= f->n && v->sel + 1 < v->n) { v->sel++; f = &v->f[v->sel]; k = 0; } if (k < 0) k = f->n - 1; if (k >= f->n) k = 0; f->sel = k;
    if (!ja) guarda_posicao(&s0); char g[200]; COPIA(g, f->nome); tocar(item_de(f, k), v == &veps ? SERIE : f->tipo, g, v);
}

/* ======================================= teclado na tela */
static char tec_titulo[100], tec_v[520]; static int tec_x, tec_y, tec_mai, tec_dono, tec_max; static const char *const tecs[2][4] = { { "1234567890-_", "qwertyuiop@/", "asdfghjkl:.\"", "zxcvbnm,?&=%" }, { "!#$%&*()+;'~", "QWERTYUIOP[]", "ASDFGHJKL{}|", "ZXCVBNM<>^`\\" } };
static void gu_zera(void);
/* camadas: 0 letras, 1 simbolos e maiusculas, 2 russo */
static const char *const tec_ru[] = { "1234567890-_", "йцукенгшщзхъ", "фывапролджэё", "ячсмитьбю.,:" };
static void tecla_txt(int j, int i, char b[5]) { memset(b, 0, 5); if (tec_mai < 2) { b[0] = tecs[tec_mai][j][i]; return; } const char *p = tec_ru[j]; for (; i; i--) { p++; while (((uint8_t)*p & 0xc0) == 0x80) p++; } int k = 0; do b[k++] = *p++; while (((uint8_t)*p & 0xc0) == 0x80 && k < 4); }
static void tec_camada(void) { tec_mai = idioma == RU ? tec_mai == 2 ? 0 : tec_mai + 1 : tec_mai ^ 1; }
enum { D_BUSCA = 1, D_FORM, D_SENHA, D_PERFIL };
static void form_recebe(const char *v); static void senha_recebe(const char *v); static void perfil_recebe(const char *v);
static void teclado(const char *titulo, const char *v, int dono, int max) { COPIA(tec_titulo, titulo); COPIA(tec_v, v); tec_dono = dono; tec_max = max; tec_x = 0; tec_mai = idioma == RU && (dono == D_BUSCA || dono == D_PERFIL) ? 2 : 0; tec_y = 1; modal = M_TECLADO; sujo = 1; }
static void tec_fim(int ok);
static void tec_por(const char *s) { if (tec_dono == D_SENHA && (*s < '0' || *s > '9')) return; if (strlen(tec_v) + strlen(s) < (size_t)tec_max && strlen(tec_v) + strlen(s) < sizeof tec_v) strcat(tec_v, s); if (tec_dono == D_BUSCA) { COPIA(termo, tec_v); buscar(); } sujo = 1; if (tec_dono == D_SENHA && strlen(tec_v) == 4) tec_fim(1); }
static void tec_apaga(void) { size_t n = strlen(tec_v); while (n && ((uint8_t)tec_v[n - 1] & 0xc0) == 0x80) n--; if (n) tec_v[n - 1] = 0; if (tec_dono == D_BUSCA) { COPIA(termo, tec_v); buscar(); } sujo = 1; }
static void tec_fim(int ok) { int d = tec_dono; modal = d == D_FORM ? M_FORM : M_NADA; if (d == D_FORM && ok) form_recebe(tec_v); if (d == D_SENHA && ok) senha_recebe(tec_v); if (d == D_PERFIL) { modal = M_PERFIL; if (ok && tec_v[0]) perfil_recebe(tec_v); } if (d == D_BUSCA) { COPIA(termo, tec_v); buscar(); no_menu = !vbusca.n; if (ok && strlen(termo) >= 2 && !vbusca.n) aviso(0, "Nada encontrado"); } sujo = 1; }
static void tec_tecla(int t) {
    if (t == T_CIMA) tec_y = (tec_y + 4) % 5; else if (t == T_BAIXO) tec_y = (tec_y + 1) % 5; else if (t == T_ESQ) tec_x = tec_y == 4 ? (tec_x / 3 + 3) % 4 * 3 : (tec_x + 11) % 12; else if (t == T_DIR) tec_x = tec_y == 4 ? (tec_x / 3 + 1) % 4 * 3 : (tec_x + 1) % 12;
    else if (t == T_O) tec_fim(tec_dono == D_BUSCA); else if (t == T_OPT) tec_fim(1); else if (t == T_Q) tec_apaga(); else if (t == T_T) tec_por(" "); else if (t == T_L1 || t == T_R1) tec_camada();
    else if (t == T_X) { if (tec_y < 4) { char b[5]; tecla_txt(tec_y, tec_x, b); tec_por(b); } else if (tec_x < 3) tec_camada(); else if (tec_x < 6) tec_por(" "); else if (tec_x < 9) tec_apaga(); else tec_fim(1); }
    sujo = 1;
}
static void tec_desenha(void) {
    int busca = tec_dono == D_BUSCA, L = 1180, x = (1920 - L) / 2, y = busca ? 560 : 330, h = busca ? 500 : 560; if (!busca) caixa(0, 0, 1920, 1080, 0, COR(8, 6, 12), 190); caixa(x - 34, y - 24, L + 68, h, 26, PAINEL, 252); contorno((Caixa){ x - 34, y - 24, L + 68, h }, 26, 2, PAINEL2, 255);
    texto(SUB, x, y - 6, L, BRANCO, tec_titulo); y += 42; caixa(x, y, L, 58, 12, FUNDO, 255); char esconde[40] = ""; if (tec_dono == D_SENHA) for (size_t z = 0; z < strlen(tec_v) && z < 8; z++) strcat(esconde, "*  "); const char *v = tec_dono == D_SENHA ? esconde : tec_v; while (largura(TXT, v) > L - 50) { v++; while (((uint8_t)*v & 0xc0) == 0x80) v++; } int w = texto(TXT, x + 18, y + 11, 0, BRANCO, v); caixa(x + 20 + w, y + 13, 3, 32, 0, REALCE, 255); y += 74;
    for (int j = 0; j < 5; j++) for (int i = 0; i < (j < 4 ? 12 : 4); i++) { int l = j < 4 ? 12 : 4, c = L / l, X = x + i * c, Y = y + j * 62, s = tec_y == j && (j < 4 ? tec_x == i : tec_x / 3 == i); caixa(X + 4, Y + 4, c - 8, 54, 11, s ? REALCE : PAINEL2, 255); static const char *const e[] = { "Símbolos e maiúsculas", "Espaço", "Apagar", "Pronto" }; char b[5] = ""; if (j < 4) tecla_txt(j, i, b); const char *t = j < 4 ? b : e[i]; int f = j < 4 ? SUB : ROT; texto(f, X + (c - largura(f, t)) / 2, Y + 31 - altura(f) / 2, 0, s ? COR(30, 16, 8) : BRANCO, t); }
    y += 322; x = botao(x, y, B_Q, "Apagar"); x = botao(x, y, B_T, "Espaço"); x = botao(x, y, B_L1R1, "Símbolos"); botao(x, y, B_OPT, "Pronto");
}

/* ======================================= cadastro com o controle */
static Fonte form; static int form_sel, form_de; enum { C_TIPO, C_NOME, C_USUARIO, C_SENHA, C_LINK, C_SALVAR = C_LINK + LINKS };
static void form_abre(const Fonte *f) { if (f) form = *f; else { memset(&form, 0, sizeof form); form.n = 0; } form_sel = 0; modal = M_FORM; sujo = 1; }
static int form_campo(int k) { /* quais aparecem */ return k == C_USUARIO || k == C_SENHA ? form.tipo == XTREAM : k >= C_LINK && k < C_SALVAR ? k - C_LINK <= form.n : 1; }
static void form_recebe(const char *v) { if (form_de == C_NOME) COPIA(form.nome, v); else if (form_de == C_USUARIO) COPIA(form.usuario, v); else if (form_de == C_SENHA) COPIA(form.senha, v); else { int k = form_de - C_LINK; COPIA(form.link[k], v); if (k == form.n && *v) form.n++; if (!*v && k < form.n) { memmove(form.link[k], form.link[k + 1], (size_t)(LINKS - k - 1) * sizeof form.link[0]); form.n--; form.link[LINKS - 1][0] = 0; } } }
static const char *const rotulos[] = { "Tipo da lista", "Nome", "Usuário", "Senha" };
static void form_tecla(int t) {
    if (t == T_O) { modal = M_NADA; return; }
    int d = t == T_CIMA ? -1 : t == T_BAIXO ? 1 : 0; if (d) { int k = form_sel; do k += d; while (k >= 0 && k <= C_SALVAR && !form_campo(k)); if (k >= 0 && k <= C_SALVAR) form_sel = k; }
    if (form_sel == C_TIPO && (t == T_X || t == T_ESQ || t == T_DIR)) form.tipo ^= 1;
    else if (t == T_X && form_sel < C_SALVAR) { form_de = form_sel; int k = form_sel - C_LINK; char b[60]; snprintf(b, sizeof b, k > 0 ? "Link reserva %d" : form.tipo == M3U ? "Link da lista M3U" : "Link do servidor", k); teclado(form_sel < C_LINK ? rotulos[form_sel] : b, form_sel == C_NOME ? form.nome : form_sel == C_USUARIO ? form.usuario : form_sel == C_SENHA ? form.senha : form.link[k][0] ? form.link[k] : "http://", D_FORM, form_sel == C_NOME ? 70 : form_sel < C_LINK ? 120 : 500); }
    else if ((t == T_X && form_sel == C_SALVAR) || t == T_OPT) { Fonte f = form; fonte_arrumar(&f); if (!f.n) aviso(1, "Falta o link"); else if (f.tipo == XTREAM && (!f.usuario[0] || !f.senha[0])) aviso(1, "Faltam o usuário e a senha"); else { pthread_mutex_lock(&mfontes); int i = fonte_por(&f); if (i >= 0) { fonte_ativa = i; fontes_gravar(); } pthread_mutex_unlock(&mfontes); if (i < 0) aviso(1, "Já há 16 listas"); else { modal = M_NADA; esquecer_guias(); trocar_fonte(); aviso(0, "Lista salva"); } } }
    sujo = 1;
}
static void form_desenha(void) {
    caixa(0, 0, 1920, 1080, 0, COR(8, 6, 12), 200); caixa(360, 40, 1200, 1000, 28, PAINEL, 255); texto(TIT, 410, 66, 0, BRANCO, form.id[0] ? "Editar lista" : "Nova lista"); int y = 138;
    for (int k = 0; k <= C_SALVAR; k++) { if (!form_campo(k)) continue; int s = k == form_sel; char b[60]; const char *v; int l = k - C_LINK; if (k == C_SALVAR) { caixa(410, y + 8, 1100, 62, 14, s ? REALCE : PAINEL2, 255); const char *t = "Salvar"; texto(SUB, 960 - largura(SUB, t) / 2, y + 20, 0, s ? COR(30, 16, 8) : BRANCO, t); break; }
        snprintf(b, sizeof b, l > 0 ? "Reserva %d" : form.tipo == M3U ? "Link M3U" : "Servidor", l); v = k == C_TIPO ? form.tipo == M3U ? "M3U" : "Xtream" : k == C_NOME ? form.nome : k == C_USUARIO ? form.usuario : k == C_SENHA ? form.senha : form.link[l]; caixa(410, y, 1100, 60, 14, s ? COR(90, 60, 46) : PAINEL2, 255); if (s) contorno((Caixa){ 410, y, 1100, 60 }, 14, 3, REALCE, 255); texto(ROT, 434, y + 16, 0, CINZA, k < C_LINK ? rotulos[k] : b); texto(TXT, 650, y + 12, 830, *v ? BRANCO : FRACO, *v ? v : l > 0 ? "opcional, usado se o principal cair" : "vazio"); y += 68; }
    int x = botao(410, 992, B_X, form_sel == C_TIPO ? "Trocar" : "Escrever"); x = botao(x, 992, B_OPT, "Salvar"); botao(x, 992, B_O, "Cancelar");
}

/* ======================================= QR code, categorias e pergunta */
static char qr_end[100], qr_pin[8];
static void abrir_qr(void) { if (web_abrir(qr_end, sizeof qr_end, qr_pin)) { aviso(1, "Sem rede: conecte o PS5 à internet para usar o celular"); return; } atomic_store(&web_mudou, 0); modal = M_QR; sujo = 1; }
static void qr_desenha(void) {
    caixa(0, 0, 1920, 1080, 0, FUNDO, 255); char u[140]; snprintf(u, sizeof u, "%s/#%s", qr_end, qr_pin); qr(u, 190, 250, 580); texto(TIT, 880, 250, 0, BRANCO, "Configure pelo celular"); int y = 330; static const char *const p[] = { "Conecte o celular no mesmo Wi-Fi do PS5.", "Aponte a câmera para o QR code e abra o link.", "Preencha o servidor, o usuário e a senha. Dá para pôr links reservas.", "Toque em Salvar: a lista aparece aqui sozinha." };
    for (int i = 0; i < 4; i++) { char n[4]; snprintf(n, sizeof n, "%d", i + 1); caixa(880, y, 44, 44, 22, REALCE, 255); texto(ROT, 902 - largura(ROT, n) / 2, y + 8, 0, COR(30, 16, 8), n); y = paragrafo(TXT, 944, y + 4, 800, 2, BRANCO, p[i]) + 24; } texto(ROT, 880, y + 16, 0, CINZA, "Ou digite no navegador do celular:"); texto(SUB, 880, y + 50, 0, REALCE, qr_end); char c[40]; snprintf(c, sizeof c, "Código: %s", qr_pin); texto(SUB, 880, y + 96, 0, BRANCO, c);
    int x = botao(880, 800, B_O, "Voltar"); botao(x, 800, B_T, "Usar o controle");
}
/* as fileiras e, nas telas de uma lista, tambem as categorias escondidas; aqui se esconde e se muda a ordem */
typedef struct { const char *nome; int n, fil, g, fora; } Gr;
static int gr_sel, gr_move, gr_n; static float gr_y; static Gr *gr; static int tipo_sec(void) { return em_serie || sec == S_BUSCA ? -1 : sec == S_FILMES ? FILME : sec == S_SERIES ? SERIE : sec == S_TV ? VIVO : -1; }
static void gr_monta(void) {
    Vitrine *v = visivel(); int t = tipo_sec(); const Lista *l = t >= 0 ? listas[t] : NULL; gr = realloc(gr, (size_t)((v ? v->n : 0) + (l ? l->ng : 0) + 1) * sizeof *gr); gr_n = 0; if (!v) return;
    for (int k = 0; k < v->n; k++) if (v->f[k].g < 0 || !l) gr[gr_n++] = (Gr){ v->f[k].nome, v->f[k].n, k, -1, 0 };
    if (l && ordem_g[t]) for (int z = 0; z < l->ng; z++) { int g = ordem_g[t][z], k = -1; if (!l->g[g].n || l->g[g].fora & 2) continue; for (int q = 0; q < v->n; q++) if (v->f[q].g == g) k = q; gr[gr_n++] = (Gr){ l->g[g].nome, l->g[g].n, k, g, l->g[g].fora }; }
}
static void gr_abre(void) { Vitrine *v = visivel(); if (!v) return; gr_monta(); gr_move = 0; gr_sel = 0; for (int k = 0; k < gr_n; k++) if (gr[k].fil == v->sel) gr_sel = k; gr_y = (float)lim(gr_sel - 6, 0, gr_n > 12 ? gr_n - 12 : 0); modal = M_GRUPOS; sujo = 1; }
static void gr_grava(void) { int t = tipo_sec(); if (t < 0 || !listas[t]) return; categoria_gravar(fonte_id, t, listas[t], ordem_g[t]); remontar(); gr_monta(); gr_sel = lim(gr_sel, 0, gr_n ? gr_n - 1 : 0); }
static void grupos_tecla(int t) {
    Vitrine *v = visivel(); if (!v || !gr_n) { modal = M_NADA; return; }
    Gr *q = &gr[gr_sel]; int tp = tipo_sec();
    if (gr_move && (t == T_CIMA || t == T_BAIXO)) { int a = gr_sel + (t == T_CIMA ? -1 : 1); if (a < 0 || a >= gr_n || gr[a].g < 0) return; int *o = ordem_g[tp], n = listas[tp]->ng, x = -1, y = -1; for (int k = 0; k < n; k++) { if (o[k] == q->g) x = k; if (o[k] == gr[a].g) y = k; } if (x < 0 || y < 0) return; o[x] = gr[a].g; o[y] = q->g; Gr z = *q; *q = gr[a]; gr[a] = z; gr_sel = a; return; }
    if (gr_move) { if (t == T_T || t == T_X || t == T_O) { gr_move = 0; gr_grava(); } return; }
    if (t == T_CIMA) gr_sel = (gr_sel + gr_n - 1) % gr_n; else if (t == T_BAIXO) gr_sel = (gr_sel + 1) % gr_n; else if (t == T_L2 || t == T_L1) gr_sel = lim(gr_sel - 10, 0, gr_n - 1); else if (t == T_R2 || t == T_R1) gr_sel = lim(gr_sel + 10, 0, gr_n - 1);
    else if (t == T_Q && q->g >= 0) { Lista *l = (Lista *)listas[tp]; l->g[q->g].fora ^= 1; gr_grava(); } else if (t == T_T && q->g >= 0) gr_move = 1;
    else if (t == T_X) { if (q->fil < 0) { aviso(0, "Está escondida. Aperte Quadrado para mostrar"); return; } v->sel = lim(q->fil, 0, v->n - 1); modal = M_NADA; no_menu = 0; t_sel = agora(); } else if (t == T_O || t == T_OPT || t == T_ESQ) modal = M_NADA;
}
static void grupos_desenha(void) {
    Vitrine *v = visivel(); if (!v) { modal = M_NADA; return; } caixa(0, 0, 1920, 1080, 0, COR(8, 6, 12), 170); caixa(1180, 0, 740, 1080, 0, PAINEL, 255); texto(TIT, 1230, 40, 0, BRANCO, em_serie ? "Temporadas" : "Categorias");
    float a = (float)lim(gr_sel - 6, 0, gr_n > 12 ? gr_n - 12 : 0); gr_y += (a - gr_y) * .35f; if (fabsf(a - gr_y) > .01f) sujo = 1; corte = (Caixa){ 1180, 120, 740, 860 };
    for (int i = 0; i < gr_n; i++) { int y = 120 + (int)(((float)i - gr_y) * 70); if (y < 50 || y > 1000) continue; if (i == gr_sel) { caixa(1210, y, 680, 62, 14, gr_move ? REALCE : COR(90, 60, 46), 255); contorno((Caixa){ 1213, y + 3, 674, 56 }, 12, 3, REALCE, 255); } char n[24]; snprintf(n, sizeof n, "%d", gr[i].n); int f = gr[i].fora & 1, m = gr_move && i == gr_sel; texto_dir(ROT, 1868, y + 17, m ? COR(30, 16, 8) : f ? FRACO : CINZA, f ? "escondida" : n); texto(TXT, 1236, y + 13, 500, m ? COR(30, 16, 8) : f ? FRACO : BRANCO, gr[i].nome); }
    corte = (Caixa){ 0, 0, 1920, 1080 }; if (tipo_sec() < 0) return; int x = 1230, y = 1000; if (gr_move) { x = botao(x, y, B_CIMABAIXO, "Levar"); botao(x, y, B_X, "Soltar aqui"); } else if (gr_n && gr[gr_sel].g >= 0) { x = botao(x, y, B_Q, gr[gr_sel].fora & 1 ? "Mostrar" : "Esconder"); botao(x, y, B_T, "Mudar de lugar"); }
}
static char perg[200]; static int perg_sim, perg_qual, perg_i;
static void perguntar(int qual, int i, const char *t) { perg_qual = qual; perg_i = i; COPIA(perg, t); perg_sim = 0; modal = M_PERGUNTA; sujo = 1; }
static void pergunta_desenha(void) { caixa(0, 0, 1920, 1080, 0, COR(8, 6, 12), 190); caixa(560, 390, 800, 300, 26, PAINEL, 255); paragrafo(SUB, 620, 440, 680, 2, BRANCO, perg); for (int k = 0; k < 2; k++) { int s = perg_sim == k, x = 620 + k * 350; const char *t = k ? "Sim" : "Não"; caixa(x, 580, 330, 64, 14, s ? REALCE : PAINEL2, 255); texto(SUB, x + 165 - largura(SUB, t) / 2, 593, 0, s ? COR(30, 16, 8) : BRANCO, t); } }

/* ======================================= senha e perfis */
enum { P_ABRIR = 1, P_NOVA, P_TIRAR, P_PERFIL }; static int senha_para, senha_alvo, perf_sel, perf_nome;
static void pedir_senha(int para, int alvo) { senha_para = para; senha_alvo = alvo; teclado(para == P_NOVA ? "Crie uma senha de 4 números" : "Digite a senha de 4 números", "", D_SENHA, 5); tec_y = 0; }
static void perfil_entra(int i) { perfil_usar(i); perfis_gravar(); modal = M_NADA; em_serie = 0; gu_zera(); remontar_tudo(); aviso(0, "Olá, %s", perfis[perfil_ativo].nome); }
static void senha_recebe(const char *v) {
    if (strlen(v) != 4) { aviso(1, "A senha tem 4 números"); return; }
    if (senha_para == P_NOVA) { senha_por(v); adulto_aberto = 0; remontar_tudo(); aviso(0, "Senha criada. O conteúdo adulto está escondido"); return; }
    if (!senha_certa(v)) { aviso(1, "Senha errada"); if (senha_para == P_PERFIL) modal = M_PERFIL; return; }
    if (senha_para == P_ABRIR) { adulto_aberto = 1; remontar_tudo(); aviso(0, "Conteúdo adulto liberado até fechar o aplicativo"); } else if (senha_para == P_TIRAR) { senha_por(""); remontar_tudo(); aviso(0, "Senha removida"); } else perfil_entra(senha_alvo);
}
static void perfis_abre(void) { modal = M_PERFIL; perf_sel = perfil_ativo; sujo = 1; }
static void perfil_recebe(const char *v) { char n[60]; snprintf(n, sizeof n, "%.40s", v); for (char *p = n; *p; p++) if ((uint8_t)*p < 32) *p = ' '; if (perf_nome >= 0) { COPIA(perfis[perf_nome].nome, n); perfis_gravar(); } else { int i = perfil_novo(n); if (i >= 0) perf_sel = i; } }
static void perfis_tecla(int t) {
    int n = n_perfis + (n_perfis < PERFIS), preso = perfis[perfil_ativo].infantil && ajustes.senha[0]; if (t == T_ESQ && perf_sel) perf_sel--; else if (t == T_DIR && perf_sel < n - 1) perf_sel++; else if (t == T_O) modal = M_NADA;
    else if (t == T_X && perf_sel < n_perfis) { if (preso && perf_sel != perfil_ativo) pedir_senha(P_PERFIL, perf_sel); else perfil_entra(perf_sel); }
    else if (preso) { if (t == T_X || t == T_T || t == T_Q || t == T_OPT) aviso(1, "Saia do perfil infantil primeiro"); }
    else if (t == T_X) { perf_nome = -1; teclado("Nome do novo perfil", "", D_PERFIL, 40); } else if (perf_sel >= n_perfis) return;
    else if (t == T_T) { perf_nome = perf_sel; teclado("Nome do perfil", perfis[perf_sel].nome, D_PERFIL, 40); } else if (t == T_OPT) { perfis[perf_sel].infantil ^= 1; perfis_gravar(); if (perf_sel == perfil_ativo) remontar_tudo(); if (perfis[perf_sel].infantil && !ajustes.senha[0]) aviso(0, "Crie uma senha em Ajustes para ninguém sair do perfil infantil"); }
    else if (t == T_Q) { if (n_perfis < 2) aviso(1, "É preciso ter pelo menos um perfil"); else { char b[200]; snprintf(b, sizeof b, "Apagar o perfil %s e os favoritos dele?", perfis[perf_sel].nome); perguntar(3, perf_sel, b); } }
}
static void perfis_desenha(void) {
    caixa(0, 0, 1920, 1080, 0, FUNDO, 255); const char *t = "Quem está assistindo?"; texto(GDE, 960 - largura(GDE, t) / 2, 190, 0, BRANCO, t); int n = n_perfis + (n_perfis < PERFIS), w = 220, x = 960 - (n * (w + 36) - 36) / 2; static const uint32_t c[] = { COR(255, 138, 76), COR(92, 150, 255), COR(70, 200, 140), COR(225, 110, 190), COR(240, 190, 70), COR(150, 120, 240) };
    for (int k = 0; k < n; k++, x += w + 36) { int s = k == perf_sel; Caixa q = { x, 400, w, w }; if (s) brilho(q, 30, REALCE); caixa(x, 400, w, w, 30, k < n_perfis ? c[k] : PAINEL2, 255); if (s) contorno(q, 30, 5, BRANCO, 255); char b[8] = "+"; const char *m = T(k < n_perfis ? perfis[k].nome : "Novo perfil"); if (k < n_perfis) { int z = 1; while (z < 4 && ((uint8_t)m[z] & 0xc0) == 0x80) z++; snprintf(b, sizeof b, "%.*s", z, m); } texto(GDE, x + (w - largura(GDE, b)) / 2, 400 + w / 2 - altura(GDE) / 2, 0, BRANCO, b); int l = largura(TXT, m); texto(TXT, l > w + 20 ? x - 10 : x + (w - l) / 2, 640, w + 20, s ? BRANCO : CINZA, m); if (k < n_perfis && perfis[k].infantil) { const char *i = "Infantil"; texto(ROT, x + (w - largura(ROT, i)) / 2, 684, 0, AMARELO, i); } }
    x = 480; x = botao(x, 900, B_X, perf_sel < n_perfis ? "Entrar" : "Criar"); if (perf_sel < n_perfis) { x = botao(x, 900, B_T, "Nome"); x = botao(x, 900, B_OPT, "Infantil"); x = botao(x, 900, B_Q, "Apagar"); } botao(x, 900, B_O, "Voltar");
}

/* ======================================= programas que ja passaram (o servidor guarda alguns dias) */
#define NPAS 600
static Programa pas[NPAS], pas_veio[NPAS]; static int pas_n, pas_e, pas_sel, pas_nveio, pas_dias; static atomic_int pas_ger; static float pas_y; static int64_t pas_id; static char pas_nome[200], pas_logo[500]; static uint64_t pas_chave;
typedef struct { int ger, dias; int64_t id; Fonte f; } PedPas;
static void *pas_busca(void *x) { PedPas *q = x; Programa *p = calloc(NPAS, sizeof *p); int n = p ? fonte_passados(&q->f, q->id, q->dias, p, NPAS) : -1; pthread_mutex_lock(&mg); if (q->ger == atomic_load(&pas_ger)) { if (n > 0) memcpy(pas_veio, p, (size_t)n * sizeof *p); pas_nveio = n; pas_e = 2; } pthread_mutex_unlock(&mg); free(p); free(q); atomic_store(&novidade, 1); return NULL; }
static void passados_abre(const Item *i) {
    if (!i || i->id < 0) return;
    if (!i->arquivo) { aviso(0, "Este canal não guarda os programas que já passaram"); return; }
    pas_id = i->id; pas_dias = i->arquivo > 30 ? 30 : i->arquivo; COPIA(pas_nome, i->nome); COPIA(pas_logo, i->logo); pas_chave = i->chave; pas_n = pas_sel = 0; pas_y = 0; PedPas *q = calloc(1, sizeof *q); q->f = ativa(); q->id = pas_id; q->dias = pas_dias; pthread_mutex_lock(&mg); q->ger = atomic_fetch_add(&pas_ger, 1) + 1; pas_e = 1; pthread_mutex_unlock(&mg); if (fio(pas_busca, q)) { free(q); pas_e = 0; } modal = M_PASSADOS; sujo = 1;
}
static void passados_toca(int ja) {
    if (!ja && retomar((pas_chave ^ (uint64_t)pas[pas_sel].ini) * 0x9e3779b97f4a7c15ull, pas[pas_sel].titulo)) return;
    static char quando[20], logo[500]; const Programa *p = &pas[pas_sel]; time_t h = time(NULL); Item i; memset(&i, 0, sizeof i); char n[300]; snprintf(n, sizeof n, "%s", p->titulo); COPIA(quando, p->quando); COPIA(logo, pas_logo); i.nome = n; i.logo = logo; i.ext = i.fundo = i.meta = i.sinopse = ""; i.id = pas_id; i.quando = quando; long long z = p->fim < h ? p->fim : h; i.minutos = (int)((z - p->ini + 59) / 60); if (i.minutos < 1) i.minutos = 1; i.chave = (pas_chave ^ (uint64_t)p->ini) * 0x9e3779b97f4a7c15ull; tocar(&i, FILME, pas_nome, NULL);
}
static void passados_tecla(int t) { if (t == T_O) { atomic_fetch_add(&pas_ger, 1); modal = M_NADA; } else if (!pas_n) return; else if (t == T_CIMA) pas_sel = lim(pas_sel - 1, 0, pas_n - 1); else if (t == T_BAIXO) pas_sel = lim(pas_sel + 1, 0, pas_n - 1); else if (t == T_L2 || t == T_L1) pas_sel = lim(pas_sel - 10, 0, pas_n - 1); else if (t == T_R2 || t == T_R1) pas_sel = lim(pas_sel + 10, 0, pas_n - 1); else if (t == T_ESQ || t == T_DIR) { struct tm a, b; hora(pas[pas_sel].ini, &a); int k = pas_sel, d = t == T_DIR ? 1 : -1; for (; k >= 0 && k < pas_n; k += d) { hora(pas[k].ini, &b); if (b.tm_yday != a.tm_yday) break; } pas_sel = lim(k, 0, pas_n - 1); } else if (t == T_X) passados_toca(0); }
static void dia_de(time_t t, char *d, size_t n) { static const char *const s[] = { "domingo", "segunda", "terça", "quarta", "quinta", "sexta", "sábado" }; struct tm a, h; hora(t, &a); hora(time(NULL), &h); if (a.tm_yday == h.tm_yday) snprintf(d, n, "%s", T("Hoje")); else { hora(time(NULL) - 86400, &h); if (a.tm_yday == h.tm_yday) snprintf(d, n, "%s", T("Ontem")); else snprintf(d, n, "%s, %02d/%02d", T(s[a.tm_wday]), a.tm_mday, a.tm_mon + 1); } }
static void passados_desenha(void) {
    pthread_mutex_lock(&mg); if (pas_e == 2) { pas_n = pas_nveio; if (pas_n > 0) memcpy(pas, pas_veio, (size_t)pas_n * sizeof *pas); pas_e = 3; } int e = pas_e, n = pas_n; pthread_mutex_unlock(&mg); caixa(0, 0, 1920, 1080, 0, FUNDO, 255); caixa(110, 50, 150, 100, 14, PAINEL, 255); imagem(pas_logo, CANAL, (Caixa){ 120, 58, 130, 84 }, 255); texto(ROT, 290, 54, 0, REALCE, "Programas que já passaram"); texto(TIT, 290, 86, 1400, BRANCO, pas_nome);
    if (e == 1) { girando(140, 250, 20); texto(SUB, 190, 230, 0, BRANCO, "Buscando a programação..."); sujo = 1; } else if (n <= 0) { pas_n = 0; texto(SUB, 110, 230, 0, CINZA, n < 0 ? "O servidor não respondeu. Tente de novo." : "O servidor não mandou a programação deste canal."); }
    else { float a = (float)lim(pas_sel - 4, 0, n > 10 ? n - 10 : 0); pas_y += (a - pas_y) * .35f; if (fabsf(a - pas_y) > .01f) sujo = 1; corte = (Caixa){ 0, 180, 1920, 810 }; time_t h = time(NULL); char b[80], d[40];
        for (int k = 0; k < n; k++) { int y = 184 + (int)(((float)k - pas_y) * 80), s = k == pas_sel; if (y < 90 || y > 1000) continue; const Programa *p = &pas[k]; caixa(110, y, 1700, 72, 14, s ? COR(90, 60, 46) : PAINEL, 255); if (s) contorno((Caixa){ 113, y + 3, 1694, 66 }, 12, 3, REALCE, 255); struct tm i, z; hora(p->ini, &i); hora(p->fim, &z); dia_de(p->ini, d, sizeof d); texto(ROT, 138, y + 21, 220, CINZA, d); snprintf(b, sizeof b, "%02d:%02d - %02d:%02d", i.tm_hour, i.tm_min, z.tm_hour, z.tm_min); texto(ROT, 370, y + 21, 0, CINZA, b); texto(TXT, 580, y + 17, 1000, BRANCO, p->titulo); if (p->fim > h) texto_dir(ROT, 1786, y + 21, VERDE, "no ar: ver do começo"); else if (posicao_de((pas_chave ^ (uint64_t)p->ini) * 0x9e3779b97f4a7c15ull, NULL) > 0) texto_dir(ROT, 1786, y + 21, REALCE, "continuar"); }
        corte = (Caixa){ 0, 0, 1920, 1080 }; }
    int x = botao(110, 1016, B_X, "Assistir"); x = botao(x, 1016, B_LADOS, "Dia"); x = botao(x, 1016, B_L2R2, "Página"); botao(x, 1016, B_O, "Voltar");
}

/* ======================================= continuar de onde parou? */
static void retomar_tecla(int t) {
    if (t == T_CIMA || t == T_BAIXO) ret_sel ^= 1; else if (t == T_O) modal = ret_volta; else if (t == T_X) { modal = ret_volta; do_zero = ret_sel; if (modal == M_PASSADOS) passados_toca(1); else { const Item *i = escolhido(); if (i && i->chave == ret_chave) escolher_ja(); } do_zero = 0; }
}
static void retomar_desenha(void) {
    caixa(0, 0, 1920, 1080, 0, COR(8, 6, 12), 190); caixa(510, 300, 900, 470, 26, PAINEL, 255); char a[20], b[20], t[100]; tempo(ret_s, a, sizeof a); tempo(ret_d, b, sizeof b); texto(SUB, 560, 336, 800, BRANCO, ret_nome); if (ret_d > ret_s) snprintf(t, sizeof t, "Você parou em %s de %s", a, b); else snprintf(t, sizeof t, "Você parou em %s", a); texto(TXT, 560, 390, 800, CINZA, t);
    if (ret_d > 0) { caixa(560, 446, 800, 8, 4, PAINEL2, 255); caixa(560, 446, lim((int)(800 * ret_s / ret_d), 8, 800), 8, 4, REALCE, 255); }
    for (int k = 0; k < 2; k++) { int s = k == ret_sel, y = 486 + k * 84; if (k) snprintf(t, sizeof t, "Ver do começo"); else snprintf(t, sizeof t, "Continuar de %s", a); caixa(560, y, 800, 68, 14, s ? REALCE : PAINEL2, 255); texto(SUB, 960 - largura(SUB, t) / 2, y + 15, 0, s ? COR(30, 16, 8) : BRANCO, t); }
    int x = botao(560, 690, B_X, "Escolher"); botao(x, 690, B_O, "Voltar");
}

/* ======================================= ajuda e a mensagem do autor */
static int mensagem(int x, int y, int w) {
    texto(TIT, x, y, w, REALCE, "Este aplicativo é livre e gratuito"); y = paragrafo(TXT, x, y + 68, w, 2, BRANCO, "Ele foi desenvolvido com o uso de inteligência artificial.") + 4; y = paragrafo(SUB, x, y, w, 2, AMARELO, "NÃO PAGUE POR APLICATIVOS FEITOS POR IA.") + 12;
    y = paragrafo(TXT, x, y, w, 6, BRANCO, "O valor nasce do trabalho humano. Onde quase não houve trabalho, cobrar é tomar para si um conhecimento que é de todos: a IA só existe porque aprendeu com a obra de milhões de trabalhadores, que quase nunca recebem por isso.") + 10;
    y = paragrafo(TXT, x, y, w, 3, BRANCO, "O que nasce do trabalho coletivo deve pertencer à coletividade. Use, copie, compartilhe e melhore.") + 14; return paragrafo(ROT, x, y, w, 2, CINZA, "\xe2\x80\x9c" "De cada um segundo suas capacidades, a cada um segundo suas necessidades.\xe2\x80\x9d  Karl Marx");
}
static void mensagem_desenha(void) { caixa(0, 0, 1920, 1080, 0, FUNDO, 255); caixa(260, 150, 1400, 780, 30, PAINEL, 255); caixa(924, 196, 72, 72, 20, REALCE, 255); icone(I_PLAY, 937, 208, BRANCO, 255); mensagem(330, 296, 1260); const char *t = "Entendi"; caixa(810, 826, 300, 70, 16, REALCE, 255); texto(SUB, 960 - largura(SUB, t) / 2, 842, 0, COR(30, 16, 8), t); }
static void mensagem_fecha(void) { ajustes.avisado = 1; ajustes_gravar(); modal = M_NADA; if (n_perfis > 1) perfis_abre(); sujo = 1; }
static void ajuda_desenha(void) {
    texto(TIT, 300, 46, 0, BRANCO, "Ajuda"); caixa(300, 116, 1560, 520, 24, PAINEL, 255); mensagem(340, 152, 1480); int y = 664; texto(SUB, 300, y, 0, REALCE, "Nos menus"); texto(SUB, 1090, y, 0, REALCE, "Durante o vídeo");
    static const struct { int b; const char *t; } a[] = { { B_X, "Abrir ou assistir" }, { B_T, "Pôr ou tirar dos favoritos" }, { B_Q, "Buscar" }, { B_OPT, "Categorias: esconder e mudar a ordem" }, { B_L1R1, "Pular várias fileiras" } }, v[] = { { B_Q, "Áudio, legendas e abertura das séries" }, { B_LADOS, "Filme: 10 s. TV ao vivo: lista de canais" }, { B_CIMABAIXO, "TV ao vivo: trocar de canal" }, { B_L2R2, "Filme: 1 minuto" }, { B_OPT, "Formato da imagem" } };
    for (int k = 0; k < 5; k++) { botao(300, y + 54 + k * 54, a[k].b, a[k].t); botao(1090, y + 54 + k * 54, v[k].b, v[k].t); } char b[120]; snprintf(b, sizeof b, "Lmkg TV %s. Software livre, GPL-3.0.", VERSAO); texto(PEQ, 300, 1010, 0, FRACO, b);
}

/* ======================================= ajustes */
static int aj_sel, aj_n; static float aj_y; enum { A_FONTE, A_QR, A_CONTROLE, A_ATUALIZAR, A_PERFIL, A_SENHA, A_CELULAR, A_INTRO, A_FINAL, A_PROX, A_LEG, A_LEGTAM, A_LEGFUNDO, A_BUFFER, A_FORMATO, A_NITIDEZ, A_DESEN, A_CERT, A_IDIOMA, A_SAIR };
static int aj_de(int k, int *i) { *i = 0; if (k < n_fontes) { *i = k; return A_FONTE; } return A_QR + k - n_fontes; }
static const char *const bufs[] = { "Mínima", "1 segundo", "2 segundos", "4 segundos", "8 segundos" }, *const fmts[] = { "Original", "Esticar", "Preencher a tela" }, *const legs[] = { "Desligada", "Automática", "Português", "Inglês", "Espanhol", "Russo" }, *const tams[] = { "Pequena", "Média", "Grande", "Enorme" }, *const nits[] = { "Original", "Mais nítida", "Forte" }, *const finais[] = { "Mostrar o botão", "Contagem de 10 s", "Não" }, *const intros[] = { "Mostrar o botão", "Pular sozinho", "Não" };
static void ajustes_desenha(void) {
    texto(TIT, 300, 60, 0, BRANCO, "Ajustes"); aj_n = n_fontes + A_SAIR; aj_sel = lim(aj_sel, 0, aj_n - 1); float a = (float)lim(aj_sel - 6, 0, aj_n > 11 ? aj_n - 11 : 0); aj_y += (a - aj_y) * .3f; if (fabsf(a - aj_y) > .01f) sujo = 1; corte = (Caixa){ 212, 140, 1708, 850 };
    for (int k = 0; k < aj_n; k++) { int i, q = aj_de(k, &i), y = 146 + (int)(((float)k - aj_y) * 76), s = k == aj_sel && !no_menu; if (y < 60 || y > 1000) continue; caixa(300, y, 860, 66, 14, s ? COR(90, 60, 46) : PAINEL, 255); if (s) contorno((Caixa){ 303, y + 3, 854, 60 }, 12, 3, REALCE, 255); const char *t = "", *v = ""; char b[120];
        switch (q) { case A_FONTE: t = fontes[i].nome; v = i == fonte_ativa ? "em uso" : ""; break; case A_QR: t = "Adicionar lista pelo celular"; v = "QR code"; break; case A_CONTROLE: t = "Adicionar lista com o controle"; break; case A_ATUALIZAR: t = "Atualizar as listas agora"; break; case A_PERFIL: t = "Trocar de perfil"; v = perfis[perfil_ativo].nome; break; case A_SENHA: t = "Conteúdo adulto"; v = !ajustes.senha[0] ? "Sem senha" : adulto_aberto ? "Liberado" : "Escondido"; break; case A_CELULAR: t = "Celular como controle"; v = ajustes.celular ? "Sim" : "Não"; break; case A_INTRO: t = "Pular a abertura das séries"; v = intros[ajustes.intro]; break; case A_FINAL: t = "Pular o final das séries"; v = finais[ajustes.final]; break; case A_PROX: t = "Próximo episódio sozinho"; v = ajustes.proximo ? "Sim" : "Não"; break; case A_LEG: t = "Legenda"; v = legs[ajustes.leg]; break; case A_LEGTAM: t = "Tamanho da legenda"; v = tams[ajustes.leg_tam]; break; case A_LEGFUNDO: t = "Fundo escuro na legenda"; v = ajustes.leg_fundo ? "Sim" : "Não"; break; case A_BUFFER: t = "Espera antes de tocar"; v = bufs[ajustes.buffer]; break; case A_FORMATO: t = "Formato da imagem"; v = fmts[ajustes.formato]; break; case A_NITIDEZ: t = "Nitidez"; v = nits[ajustes.nitidez]; break; case A_DESEN: t = "Melhorar canais entrelaçados"; v = ajustes.desentrelacar ? "Sim" : "Não"; break; case A_IDIOMA: { static const char *const li[] = { "Português", "English", "Русский" }; static char z[80]; t = idioma == PT ? "Idioma (Language)" : "Idioma"; if (ajustes.idioma) v = li[idioma]; else { snprintf(z, sizeof z, "Automático (%s)", li[idioma]); v = z; } break; } case A_CERT: t = "Conferir certificado HTTPS"; v = ajustes.conferir ? "Sim" : "Não"; break; default: t = "Sair do aplicativo"; }
        int x = 330; if (q == A_FONTE || q == A_QR) { icone(q == A_QR ? I_CELULAR : I_LISTA, 318, y + 9, i == fonte_ativa || q == A_QR ? REALCE : CINZA, 255); x = 384; } snprintf(b, sizeof b, "%s", v); int w = *v ? texto_dir(ROT, 1132, y + 19, q == A_FONTE ? VERDE : CINZA, b) : 0; texto(TXT, x, y + 15, 1100 - x - w, BRANCO, t); }
    corte = (Caixa){ 0, 0, 1920, 1080 }; int i, q = aj_de(aj_sel, &i); caixa(1210, 146, 640, 560, 20, PAINEL, 255);
    if (q == A_FONTE && n_fontes) { const Fonte *f = &fontes[i]; texto(SUB, 1244, 170, 570, BRANCO, f->nome); char b[160]; snprintf(b, sizeof b, "%s%s%s", f->tipo == M3U ? "M3U" : "Xtream", f->validade[0] ? T("  ·  vence em ") : "", f->validade); texto(ROT, 1244, 218, 570, CINZA, b); int y = 268; for (int k = 0; k < f->n && y < 660; k++) { const Situacao *s = &f->sit[k]; int nunca = !s->ok && !s->erro[0]; const char *h = strstr(f->link[k], "://"); h = h ? h + 3 : f->link[k]; char u[120]; snprintf(u, sizeof u, "%.*s", (int)strcspn(h, "/?"), h); caixa(1244, y + 12, 12, 12, 6, nunca ? FRACO : s->ok ? VERDE : VERMELHO, 255); texto(ROT, 1270, y, 400, BRANCO, u); texto_dir(PEQ, 1818, y + 1, k == f->atual && i == fonte_ativa ? VERDE : FRACO, k == f->atual && i == fonte_ativa && s->ok ? "em uso" : k ? "reserva" : "principal"); if (s->ok) snprintf(b, sizeof b, "Respondeu em %d ms", s->ms); else snprintf(b, sizeof b, "%s", nunca ? "Ainda não testado" : s->erro); texto(PEQ, 1270, y + 30, 540, CINZA, b); y += 72; } }
    else { static const char *const d[] = { [A_QR] = "Mostra um QR code. Leia com a câmera do celular e preencha a lista por lá, sem digitar com o controle.", [A_CONTROLE] = "Digite o servidor, o usuário e a senha com o teclado na tela.", [A_ATUALIZAR] = "Baixa de novo os canais, os filmes e as séries. O aplicativo já faz isso sozinho a cada 12 horas.", [A_PERFIL] = "Cada perfil tem os seus favoritos, as suas categorias e o ponto onde parou. Um perfil infantil nunca mostra conteúdo adulto.", [A_SENHA] = "Com uma senha, as categorias adultas somem de tudo, até da busca. Abrir aqui pede a senha e libera até fechar o aplicativo.", [A_CELULAR] = "Use o celular para escrever, buscar e escolher o que tocar. Leia o QR code e guarde a página: o código não muda. Vale enquanto o aplicativo estiver aberto.", [A_INTRO] = "O aplicativo aprende a abertura pelo som: depois de dois episódios da mesma série, ele a reconhece nos próximos. Para ensinar já no primeiro, aperte Quadrado quando ela acabar.", [A_FINAL] = "Quando os créditos começam, oferece o próximo episódio. O aplicativo aprende pela música, depois de dois episódios assistidos até o fim. Para ensinar já no primeiro, aperte Quadrado quando os créditos começarem.", [A_PROX] = "No fim do episódio, mostra uma contagem e passa para o próximo. Dá para cancelar com Círculo.", [A_LEG] = "Automática: liga a legenda no idioma do aplicativo quando o áudio está em outra língua. Durante o filme, Quadrado mostra todas as opções.", [A_LEGTAM] = "O tamanho do texto. Legendas que são figuras, como as de DVD, não mudam.", [A_LEGFUNDO] = "Uma faixa escura atrás do texto, para ler melhor em cenas claras.", [A_BUFFER] = "Quanto vídeo guardar antes de começar. Aumente se os canais travam; diminua para trocar de canal mais rápido.", [A_FORMATO] = "Original mantém a proporção. Preencher corta as bordas para ocupar a tela toda.", [A_NITIDEZ] = "Realça os contornos do vídeo até 1080p. Se a imagem parecer artificial ou com chiado, use Original.", [A_DESEN] = "Tira os riscos dos canais 1080i e deixa o movimento mais suave.", [A_CERT] = "Deixe em Sim. Só mude se a sua lista usa um endereço https com certificado inválido.", [A_IDIOMA] = "O idioma dos textos do aplicativo. Automático segue o idioma do PS5.", [A_SAIR] = "Lmkg TV " VERSAO }; if (q != A_FONTE) paragrafo(TXT, 1244, 176, 570, 10, CINZA, d[q]); }
    int x = botao(300, 1016, B_X, q == A_FONTE ? "Usar esta" : q >= A_CELULAR && q < A_SAIR ? "Mudar" : q == A_SENHA ? !ajustes.senha[0] ? "Criar senha" : adulto_aberto ? "Esconder" : "Liberar" : "Abrir"); if (q == A_SENHA && ajustes.senha[0]) botao(x, 1016, B_T, "Tirar a senha"); if (q == A_FONTE) { x = botao(x, 1016, B_T, "Editar"); botao(x, 1016, B_Q, "Apagar"); }
}
static void ajustes_tecla(int t) {
    int i, q = aj_de(aj_sel, &i); if (t == T_CIMA && aj_sel) aj_sel--; else if (t == T_BAIXO && aj_sel < aj_n - 1) aj_sel++; else if (t == T_ESQ || t == T_O) no_menu = 1;
    else if (q == A_FONTE && t == T_X) { if (i != fonte_ativa) { pthread_mutex_lock(&mfontes); fonte_ativa = i; fontes_gravar(); pthread_mutex_unlock(&mfontes); esquecer_guias(); trocar_fonte(); aviso(0, "Usando %s", fontes[i].nome); } } else if (q == A_FONTE && t == T_T) form_abre(&fontes[i]); else if (q == A_FONTE && t == T_Q) { char b[200]; snprintf(b, sizeof b, "Apagar a lista %s?", fontes[i].nome); perguntar(1, i, b); }
    else if (q == A_SENHA && t == T_T && ajustes.senha[0]) pedir_senha(P_TIRAR, 0);
    else if (q == A_SENHA && t == T_X) { if (perfis[perfil_ativo].infantil) aviso(1, "Saia do perfil infantil primeiro"); else if (!ajustes.senha[0]) pedir_senha(P_NOVA, 0); else if (adulto_aberto) { adulto_aberto = 0; remontar_tudo(); } else pedir_senha(P_ABRIR, 0); }
    else if (t == T_X || t == T_DIR) switch (q) { case A_PERFIL: if (t == T_X) perfis_abre(); break; case A_CELULAR: ajustes.celular ^= 1; ajustes_gravar(); if (ajustes.celular) abrir_qr(); else web_fechar(); break; case A_INTRO: ajustes.intro = (ajustes.intro + 1) % 3; ajustes_gravar(); break; case A_FINAL: ajustes.final = (ajustes.final + 1) % 3; ajustes_gravar(); break; case A_PROX: ajustes.proximo ^= 1; ajustes_gravar(); break; case A_LEG: ajustes.leg = (ajustes.leg + 1) % 6; ajustes_gravar(); break; case A_LEGTAM: ajustes.leg_tam = (ajustes.leg_tam + 1) % 4; ajustes_gravar(); break; case A_LEGFUNDO: ajustes.leg_fundo ^= 1; ajustes_gravar(); break; case A_QR: if (t == T_X) abrir_qr(); break; case A_CONTROLE: if (t == T_X) form_abre(NULL); break; case A_ATUALIZAR: if (t == T_X) { if (!n_fontes) aviso(1, "Adicione uma lista primeiro"); else if (carregando) aviso(0, "Já estou atualizando"); else { carregar(1); aviso(0, "Atualizando..."); } } break; case A_BUFFER: ajustes.buffer = (ajustes.buffer + 1) % 5; ajustes_gravar(); break; case A_FORMATO: ajustes.formato = (ajustes.formato + 1) % 3; ajustes_gravar(); break; case A_NITIDEZ: ajustes.nitidez = (ajustes.nitidez + 1) % 3; ajustes_gravar(); break; case A_DESEN: ajustes.desentrelacar ^= 1; ajustes_gravar(); break; case A_CERT: ajustes.conferir ^= 1; ajustes_gravar(); break; case A_IDIOMA: ajustes.idioma = (ajustes.idioma + 1) % 4; ajustes_gravar(); idioma_definir(); aviso_ate = 0; break; case A_SAIR: if (t == T_X) perguntar(2, 0, "Sair do Lmkg TV?"); break; default: break; }
    sujo = 1;
}

/* ======================================= guia de TV */
static int gu_g = -1, gu_i; static float gu_y; static time_t gu_de;
static void gu_zera(void) { gu_g = -1; gu_i = 0; gu_y = 0; gu_de = 0; }
static void guia_grupo(int d) { Vitrine *v = &vit[VIVO]; if (!v->n) return; gu_g = lim(gu_g + d, 0, v->n - 1); gu_i = 0; gu_y = 0; gu_de = 0; }
static void guia_desenha(void) {
    Vitrine *v = &vit[VIVO]; texto(TIT, 300, 46, 0, BRANCO, "Guia de TV"); if (!v->n) { texto(TXT, 300, 130, 0, CINZA, "Os canais ainda não chegaram."); return; } if (gu_g < 0) gu_g = !strcmp(v->f[0].nome, "Vistos por último") && v->n > 1; gu_g = lim(gu_g, 0, v->n - 1); Fileira *f = &v->f[gu_g]; gu_i = lim(gu_i, 0, f->n - 1); texto(SUB, 300, 110, 900, REALCE, f->nome);
    time_t h = time(NULL), ini = (h - h % 1800) + gu_de; const int X = 640, L = 1240, dur = 10800; struct tm m; char b[200]; for (int k = 0; k < 6; k++) { hora(ini + k * 1800, &m); snprintf(b, sizeof b, "%02d:%02d", m.tm_hour, m.tm_min); texto(ROT, X + k * L / 6, 160, 0, CINZA, b); }
    float a = (float)lim(gu_i - 4, 0, f->n > 9 ? f->n - 9 : 0); gu_y += (a - gu_y) * .35f; if (fabsf(a - gu_y) > .01f) sujo = 1; corte = (Caixa){ 212, 200, 1708, 796 };
    for (int k = 0; k < f->n; k++) { int y = 204 + (int)(((float)k - gu_y) * 88), s = k == gu_i && !no_menu; if (y < 110 || y > 1000) continue; const Item *i = item_de(f, k); caixa(300, y, 324, 80, 12, s ? COR(90, 60, 46) : PAINEL, 255); if (s) contorno((Caixa){ 303, y + 3, 318, 74 }, 10, 3, REALCE, 255); imagem(i->logo, CANAL, (Caixa){ 312, y + 12, 74, 56 }, 255); paragrafo(PEQ, 398, y + 12, 216, 2, BRANCO, i->nome); Programa p[8]; int n = guia_de(i->id, p, 8);
        if (n <= 0) { caixa(X, y, L, 80, 12, PAINEL, 130); texto(ROT, X + 18, y + 26, 0, FRACO, n ? "..." : "Sem programação"); continue; }
        for (int z = 0; z < n; z++) { long long x0 = X + (p[z].ini - ini) * L / dur, x1 = X + (p[z].fim - ini) * L / dur; if (x0 < X) x0 = X; if (x1 > X + L) x1 = X + L; if (x1 - x0 < 12) continue; int ag = p[z].ini <= h && p[z].fim > h; caixa((int)x0 + 2, y, (int)(x1 - x0) - 4, 80, 12, ag ? PAINEL2 : PAINEL, 255); if (x1 - x0 > 70) { texto(ROT, (int)x0 + 16, y + 12, (int)(x1 - x0) - 30, BRANCO, p[z].titulo); struct tm q; hora(p[z].ini, &m); hora(p[z].fim, &q); snprintf(b, sizeof b, "%02d:%02d - %02d:%02d", m.tm_hour, m.tm_min, q.tm_hour, q.tm_min); texto(PEQ, (int)x0 + 16, y + 43, (int)(x1 - x0) - 30, CINZA, b); } } }
    if (h >= ini && h < ini + dur) caixa(X + (int)((h - ini) * L / dur), 200, 3, 800, 0, REALCE, 220);
    corte = (Caixa){ 0, 0, 1920, 1080 }; int x = botao(300, 1020, B_X, "Assistir"); x = botao(x, 1020, B_LADOS, "Horário"); x = botao(x, 1020, B_L1R1, "Categoria"); x = botao(x, 1020, B_L2R2, "Página"); if (item_de(f, gu_i)->arquivo) botao(x, 1020, B_T, "Já passou");
}
static void guia_tecla(int t) {
    Vitrine *v = &vit[VIVO]; if (!v->n) { no_menu = 1; return; } Fileira *f = &v->f[lim(gu_g, 0, v->n - 1)]; if (t == T_CIMA && gu_i) gu_i--; else if (t == T_BAIXO && gu_i < f->n - 1) gu_i++; else if (t == T_L2) gu_i = lim(gu_i - 8, 0, f->n - 1); else if (t == T_R2) gu_i = lim(gu_i + 8, 0, f->n - 1); else if (t == T_L1) guia_grupo(-1); else if (t == T_R1) guia_grupo(1); else if (t == T_DIR) gu_de = gu_de < 86400 ? gu_de + 3600 : gu_de; else if (t == T_ESQ) { if (gu_de > 0) gu_de -= 3600; else no_menu = 1; } else if (t == T_O) no_menu = 1; else if (t == T_T) passados_abre(item_de(f, lim(gu_i, 0, f->n - 1))); else if (t == T_X) { v->sel = lim(gu_g, 0, v->n - 1); f->sel = gu_i; f->desl = (float)gu_i; char g[200]; COPIA(g, f->nome); tocar(item_de(f, gu_i), VIVO, g, v); } sujo = 1;
}

/* ======================================= menu, destaque e fileiras */
static void relogio_desenha(void) { struct tm m; hora(time(NULL), &m); char b[16]; snprintf(b, sizeof b, "%02d:%02d", m.tm_hour, m.tm_min); texto_dir(SUB, 1872, 36, BRANCO, b); }
static void menu_desenha(void) {
    caixa(0, 0, 212, 1080, 0, LATERAL, 255); caixa(211, 0, 1, 1080, 0, PAINEL2, 255); caixa(74, 40, 64, 64, 18, REALCE, 255); icone(I_PLAY, 83, 48, BRANCO, 255); static const int ic[] = { I_BUSCA, I_FILME, I_SERIE, I_TV, I_GUIA, I_AJUSTE };
    for (int k = 0; k < NS; k++) { int y = 138 + k * 132, e = k == sec; if (e) { caixa(28, y, 156, 112, 20, no_menu ? COR(112, 72, 52) : PAINEL2, 255); if (no_menu) contorno((Caixa){ 28, y, 156, 112 }, 20, 3, REALCE, 255); }
        if (k < S_AJUDA) icone(ic[k], 82, y + 14, e ? BRANCO : CINZA, 255); else { caixa(86, y + 18, 40, 40, 20, e ? BRANCO : CINZA, 255); texto(SUB, 106 - largura(SUB, "?") / 2, y + 18, 0, e ? COR(112, 72, 52) : LATERAL, "?"); } texto(ROT, 106 - largura(ROT, nome_sec[k]) / 2, y + 70, 0, e ? BRANCO : CINZA, nome_sec[k]); }
}
static void destaque(void) {
    Vitrine *v = visivel(); const Item *i = escolhido(); int parado = agora() - t_sel > .3; if (!parado) sujo = 1;
    const char *nome, *meta = "", *sin = "", *fundo = "", *capa = "", *cima = ""; Detalhes d; int tipo = FILME; char b[260];
    if (em_serie) { nome = serie_nome; meta = serie_meta; sin = serie_sin; fundo = serie_fundo; capa = serie_capa; cima = "Série"; if (i) { snprintf(b, sizeof b, "T%d E%d   ·   %.200s", i->temporada, i->numero, i->nome); cima = b; } }
    else { if (!i) return; Fileira *f = &v->f[v->sel]; tipo = f->tipo; nome = i->nome; meta = i->meta; sin = i->sinopse; fundo = i->fundo; capa = i->logo; cima = f->nome; if (tipo == FILME && i->id >= 0 && parado) { pthread_mutex_lock(&mg); if (det_id != i->id) { det_id = i->id; det_e = 1; pthread_cond_signal(&cg); } d.meta[0] = d.sinopse[0] = d.fundo[0] = 0; if (det_e == 3) d = det; pthread_mutex_unlock(&mg); if (d.meta[0]) meta = d.meta; sin = d.sinopse; fundo = d.fundo; } }
    if (parado || em_serie) { Caixa c = { 820, 0, 1100, 620 }; if (tipo == VIVO) imagem(capa, CANAL, (Caixa){ 1380, 110, 400, 240 }, 255); else if (*fundo) { if (imagem(fundo, PANO, c, 235) < 0) imagem(capa, PANO, c, 130); } else if (em_serie || tipo != FILME || det_e == 3) imagem(capa, PANO, c, 130); }
    char c2[400]; if (i && (em_serie || tipo != VIVO)) { const Ultimo *u = tipo == SERIE && !em_serie ? ultimo_de(i->chave) : NULL; double du, ps = tipo == SERIE && !em_serie && !u && !i->url ? 0 : posicao_de(u ? u->ep : i->chave, &du); if (ps > 0) { char a[20], z[20]; tempo(ps, a, sizeof a); tempo(du, z, sizeof z); size_t o = (size_t)snprintf(c2, sizeof c2, "%.220s   ·   Parou ", cima); if (u) o += (size_t)snprintf(c2 + o, sizeof c2 - o, "no T%d E%d, ", u->t, u->n); snprintf(c2 + o, sizeof c2 - o, du > ps ? "em %s de %s" : "em %s", a, z); cima = c2; } }
    int y = 92; texto(ROT, 300, y, 1240, REALCE, cima); texto(largura(GDE, nome) > 1240 ? TIT : GDE, 297, y + 34, 1240, BRANCO, nome); y += 140;
    if (tipo == VIVO && i && !em_serie) {
        Programa p[2]; int n = parado ? guia_de(i->id, p, 2) : -1; if (n > 0) { struct tm a, z; hora(p[0].ini, &a); hora(p[0].fim, &z); time_t h = time(NULL); int ag = p[0].ini <= h; snprintf(b, sizeof b, "%s  %02d:%02d - %02d:%02d", T(ag ? "Agora" : "Depois"), a.tm_hour, a.tm_min, z.tm_hour, z.tm_min); texto(ROT, 300, y, 0, CINZA, b); texto(SUB, 300, y + 32, 1000, BRANCO, p[0].titulo); if (ag && p[0].fim > p[0].ini) { caixa(300, y + 84, 520, 6, 3, PAINEL2, 255); caixa(300, y + 84, (int)(520 * (h - p[0].ini) / (p[0].fim - p[0].ini)), 6, 3, REALCE, 255); } if (n > 1) { hora(p[1].ini, &a); snprintf(b, sizeof b, "Depois  %02d:%02d  %.160s", a.tm_hour, a.tm_min, p[1].titulo); texto(ROT, 300, y + 104, 1000, CINZA, b); } } else if (!n) texto(TXT, 300, y, 0, CINZA, "Sem programação");
    } else { if (*meta) texto(TXT, 300, y, 1100, BRANCO, meta); if (*sin) paragrafo(ROT, 300, y + 48, 820, 3, CINZA, sin); }
}
static void fileiras(Vitrine *v) {
    int y0 = 424; float alvo = 0; for (int k = 0; k < v->sel; k++) alvo += (float)alto(v->f[k].tipo); v->y += (alvo - v->y) * .28f; if (fabsf(alvo - v->y) > .6f) sujo = 1; else v->y = alvo; corte = (Caixa){ 212, y0 - 4, 1708, 1080 - y0 + 4 }; float y = (float)y0 - v->y;
    for (int k = 0; k < v->n; y += (float)alto(v->f[k].tipo), k++) {
        Fileira *f = &v->f[k]; int vivo = f->tipo == VIVO || em_serie, w = vivo ? 252 : 218, h = vivo ? 142 : 326, passo = w + 24; if (y > 1080 || y + (float)alto(f->tipo) < (float)y0) { f->desl = (float)f->sel; continue; } int Y = (int)y; if (k < v->sel && Y < y0 - 30) { /* saindo por cima */ }
        texto(SUB, 300, Y, 1200, k == v->sel ? BRANCO : CINZA, f->nome); char n[40]; snprintf(n, sizeof n, "%d de %d", f->sel + 1, f->n); if (k == v->sel && !no_menu) texto_dir(PEQ, 1872, Y + 8, FRACO, n); float a = (float)lim(f->sel - 2, 0, f->n > 6 ? f->n - 5 : 0); f->desl += (a - f->desl) * .3f; if (fabsf(a - f->desl) > .004f) sujo = 1; else f->desl = a;
        int Yc = Y + 54; for (int c = (int)f->desl - 1 < 0 ? 0 : (int)f->desl - 1; c < f->n; c++) { int x = 300 + (int)(((float)c - f->desl) * (float)passo); if (x > 1920) break; if (x + w < 212) continue; const Item *i = item_de(f, c); Caixa q = { x, Yc, w, h }; int s = k == v->sel && c == f->sel && !no_menu;
            if (s) brilho(q, 16, REALCE);
            caixa(x, Yc, w, h, 16, s && vivo ? PAINEL2 : PAINEL, 255); int r; if (vivo && !em_serie) r = imagem(i->logo, CANAL, (Caixa){ x + 36, Yc + 16, w - 72, h - 32 }, 255); else r = imagem(em_serie && !*i->logo ? serie_capa : i->logo, CAPA, q, 255);
            if (r != 1 && (!*i->logo || r < 0) && !em_serie) paragrafo(ROT, x + 16, Yc + (vivo ? 24 : 60), w - 32, vivo ? 3 : 6, CINZA, i->nome);
            if (s) contorno(q, 16, 4, REALCE, 255); if (marcado(&favoritos, i->chave) >= 0 && !em_serie) icone(I_ESTRELA, x + w - 50, Yc + 4, AMARELO, 255); const Ultimo *u = f->tipo == SERIE && !em_serie && f->g < 0 ? ultimo_de(i->chave) : NULL; double du, ps = f->tipo == VIVO && !em_serie ? 0 : posicao_de(u ? u->ep : i->chave, &du); if (ps > 0) { int l = w - 24, q = du > 0 ? (int)(l * ps / du) : 40; caixa(x + 12, Yc + h - 18, l, 8, 4, COR(8, 6, 12), 190); caixa(x + 12, Yc + h - 18, lim(q, 8, l), 8, 4, REALCE, 255); } if (u) { char z[24]; snprintf(z, sizeof z, "T%d E%d", u->t, u->n); int l = largura(PEQ, z); caixa(x + 12, Yc + 12, l + 20, 34, 10, COR(8, 6, 12), 210); texto(PEQ, x + 22, Yc + 15, 0, BRANCO, z); } char b[300]; if (em_serie) snprintf(b, sizeof b, "%d. %.260s", i->numero, i->nome); texto(ROT, x + 2, Yc + h + 10, w - 4, s ? BRANCO : CINZA, em_serie ? b : i->nome); }
    } corte = (Caixa){ 0, 0, 1920, 1080 };
}
static void vazio_desenha(int tipo) {
    char b[200]; int c, mau; pthread_mutex_lock(&mc); COPIA(b, andamento); c = carregando; mau = andamento_mau; pthread_mutex_unlock(&mc);
    if (!n_fontes) { texto(TIT, 300, 300, 0, BRANCO, "Bem-vindo ao Lmkg TV"); paragrafo(TXT, 300, 370, 900, 3, CINZA, "Adicione a sua lista Xtream ou M3U para começar. O jeito mais fácil é pelo celular, lendo um QR code."); int x = botao(300, 500, B_X, "Mostrar o QR code"); botao(x, 500, B_T, "Usar o controle"); return; }
    if (c) { girando(330, 332, 22); texto(SUB, 380, 312, 0, BRANCO, (com_detalhe(b, sizeof b), b[0]) ? b : "Carregando..."); if (agora() - carga_t0 > 8) { char e[200]; etapa_ler(e, sizeof e); texto(PEQ, 380, 366, 1300, FRACO, e); } sujo = 1; return; } if (mau) { texto(TIT, 300, 290, 1400, BRANCO, "Não consegui abrir a lista"); texto(TXT, 300, 356, 1400, VERMELHO, b); int x = botao(300, 430, B_X, "Tentar de novo"); botao(x, 430, B_T, "Ver os servidores em Ajustes"); return; } texto(SUB, 300, 312, 0, CINZA, tipo == VIVO ? "Esta lista não tem canais ao vivo." : tipo == FILME ? "Esta lista não tem filmes." : "Esta lista não tem séries.");
}
static void inicio_desenha(void) {
    caixa(0, 0, 1920, 1080, 0, FUNDO, 255); Vitrine *v = visivel(); if (sec == S_AJUSTES) ajustes_desenha(); else if (sec == S_AJUDA) ajuda_desenha(); else if (sec == S_GUIA) guia_desenha();
    else if (em_serie) { destaque(); if (veps.n) fileiras(&veps); else { girando(330, 480, 22); texto(SUB, 380, 460, 0, BRANCO, "Buscando os episódios..."); sujo = 1; } }
    else if (sec == S_BUSCA && !vbusca.n) { icone(I_BUSCA, 300, 70, CINZA, 255); texto(TIT, 366, 66, 1300, termo[0] ? BRANCO : FRACO, termo[0] ? termo : "O que você quer ver?"); texto(TXT, 300, 150, 0, CINZA, strlen(termo) < 2 ? "Procure em canais, filmes e séries ao mesmo tempo." : "Nada encontrado."); if (modal != M_TECLADO) botao(300, 220, B_X, "Escrever"); }
    else if (v && v->n) { destaque(); fileiras(v); } else vazio_desenha(sec == S_TV ? VIVO : sec == S_FILMES ? FILME : SERIE);
    menu_desenha(); if ((sec != S_AJUSTES || no_menu) && sec != S_AJUDA) relogio_desenha(); char b[200]; int c, mau; pthread_mutex_lock(&mc); COPIA(b, andamento); c = carregando; mau = andamento_mau; pthread_mutex_unlock(&mc);
    if (c) com_detalhe(b, sizeof b);
    if (b[0] && (v && v->n) && modal != M_TECLADO) { int w = largura(PEQ, b); caixa(1872 - w - 60, 84, w + 66, 40, 20, PAINEL, 235); if (c) { girando(1872 - w - 38, 104, 9); sujo = 1; } else caixa(1872 - w - 44, 98, 12, 12, 6, mau ? VERMELHO : AMARELO, 255); texto(PEQ, 1872 - w - 14, 90, 0, CINZA, b); }
}
static void mover(Vitrine *v, int t) {
    Fileira *f = &v->f[v->sel]; int s0 = v->sel, i0 = f->sel;
    if (t == T_CIMA) { if (v->sel) v->sel--; } else if (t == T_BAIXO) { if (v->sel < v->n - 1) v->sel++; } else if (t == T_L1) v->sel = lim(v->sel - 4, 0, v->n - 1); else if (t == T_R1) v->sel = lim(v->sel + 4, 0, v->n - 1); else if (t == T_ESQ) { if (f->sel) f->sel--; else if (!em_serie) no_menu = 1; } else if (t == T_DIR) { if (f->sel < f->n - 1) f->sel++; } else if (t == T_L2) f->sel = lim(f->sel - 6, 0, f->n - 1); else if (t == T_R2) f->sel = lim(f->sel + 6, 0, f->n - 1);
    if (v->sel != s0 || f->sel != i0) t_sel = agora();
}
static double o_em;
static void inicio_tecla(int t) {
    sujo = 1; Vitrine *v = visivel();
    if (no_menu && !em_serie) {
        if (t == T_CIMA && sec) { sec--; t_sel = agora(); } else if (t == T_BAIXO && sec < NS - 1) { sec++; t_sel = agora(); }
        else if (t == T_DIR || t == T_X) { if (sec == S_BUSCA) { if (vbusca.n && t == T_DIR) no_menu = 0; else if (n_fontes) teclado("Buscar", termo, D_BUSCA, 60); } else if (sec == S_AJUDA) { } else if (sec == S_AJUSTES || (sec == S_GUIA && vit[VIVO].n)) no_menu = 0; else if (v && v->n) no_menu = 0; else if (!n_fontes) abrir_qr(); else if (!carregando && andamento_mau) carregar(0); }
        else if (t == T_T && !n_fontes) form_abre(NULL); else if (t == T_T && v && !v->n && andamento_mau) { sec = S_AJUSTES; no_menu = 0; } else if (t == T_O) { if (agora() - o_em < 3) sair = 1; else { o_em = agora(); aviso(0, "Aperte Círculo de novo para sair"); } } return;
    }
    if (sec == S_AJUSTES) { ajustes_tecla(t); return; } if (sec == S_GUIA) { guia_tecla(t); return; }
    if (t == T_O) { if (em_serie) { em_serie = 0; t_sel = agora(); pthread_mutex_lock(&mg); serie_e = 0; pthread_mutex_unlock(&mg); } else no_menu = 1; return; } if (!v || !v->n) { if (!em_serie) no_menu = 1; return; }
    if (t == T_X) escolher(); else if (t == T_T && !em_serie) { const Item *i = escolhido(); int ha = marcado(&favoritos, i->chave) >= 0; char n[120]; snprintf(n, sizeof n, "%.110s", i->nome); marcar(&favoritos, i->chave, !ha); remontar(); aviso(0, ha ? "%s saiu dos favoritos" : "%s está nos favoritos", n); } else if (t == T_Q && !em_serie) { if (sec != S_BUSCA) { sec = S_BUSCA; } teclado("Buscar", termo, D_BUSCA, 60); } else if (t == T_OPT) gr_abre(); else mover(v, t);
}

/* ======================================= video */
static void tempo(double s, char *d, size_t n) { int t = (int)s; if (t >= 3600) snprintf(d, n, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60); else snprintf(d, n, "%d:%02d", t / 60, t % 60); }
static void video_desenha(const Situ *s) {
    int espera = (s->estado == ABRINDO || s->estado == CARREGANDO) && !s->pulando; if (espera && s->estado != FALHOU) { girando(960, 500, 46); char b[260]; if (s->msg[0] && s->estado == ABRINDO) snprintf(b, sizeof b, s->total > 1 ? "%.120s. Tentando o servidor %d de %d..." : "%.120s. Tentando de novo...", T_montado(s->msg), s->servidor + 1, s->total); else snprintf(b, sizeof b, "%s", s->msg); if (b[0]) { int w = largura(TXT, b); caixa(960 - w / 2 - 26, 580, w + 52, 60, 16, COR(8, 6, 12), 200); texto(TXT, 960 - w / 2, 592, 0, BRANCO, b); } }
    if (s->estado == FALHOU) { caixa(510, 370, 900, 320, 26, PAINEL, 250); texto(TIT, 560, 400, 800, BRANCO, pl_tipo == VIVO ? "Canal indisponível" : "Vídeo indisponível"); char b[260]; snprintf(b, sizeof b, s->total > 1 ? "%.150s. Tentei os %d servidores." : "%.150s.", T_montado(s->msg), s->total); paragrafo(TXT, 560, 470, 800, 3, CINZA, b); int x = botao(560, 620, B_X, "Tentar de novo"); x = botao(x, 620, B_CIMABAIXO, pl_tipo == VIVO ? "Outro canal" : "Outro"); botao(x, 620, B_O, "Voltar"); return; }
    if (agora() > pl_osd && s->estado != PAUSADO) return;
    degrade(0, 190, 200, 0); degrade(620, 190, 0, 205); degrade(810, 270, 205, 240); relogio_desenha(); char b[300]; int vivo = pl_tipo == VIVO, y = 820; int x = 110; if (vivo) { caixa(110, 820, 190, 130, 16, PAINEL, 235); imagem(pl_logo, CANAL, (Caixa){ 124, 830, 162, 110 }, 255); x = 336; }
    texto(ROT, x, y - 4, 1200, REALCE, pl_grupo); texto(TIT, x, y + 24, 1400, BRANCO, pl_nome); snprintf(b, sizeof b, "%s%s%dx%d%s", T(s->total > 1 ? s->servidor ? "Servidor reserva" : "Servidor principal" : ""), s->total > 1 && s->video_w ? "  ·  " : "", s->video_w, s->video_h, s->faixas > 1 ? "  ·  " : ""); if (!s->video_w) snprintf(b, sizeof b, "%s", s->total > 1 ? s->servidor ? "Servidor reserva" : "Servidor principal" : ""); if (s->faixas > 1 && s->video_w) { size_t o = strlen(b); snprintf(b + o, sizeof b - o, "Áudio %d de %d", s->faixa + 1, s->faixas); } texto_dir(PEQ, 1810, y, CINZA, b);
    if (vivo) { Programa p[2]; int n = guia_de(pl_id, p, 2); time_t h = time(NULL); if (n > 0 && p[0].ini <= h) { struct tm a, z; hora(p[0].ini, &a); hora(p[0].fim, &z); texto(TXT, x, y + 86, 1000, BRANCO, p[0].titulo); snprintf(b, sizeof b, "%02d:%02d - %02d:%02d", a.tm_hour, a.tm_min, z.tm_hour, z.tm_min); texto_dir(ROT, 1810, y + 90, CINZA, b); caixa(x, y + 128, 1810 - x, 6, 3, BRANCO, 60); caixa(x, y + 128, (int)((1810 - x) * (h - p[0].ini) / (p[0].fim - p[0].ini)), 6, 3, REALCE, 255); } }
    else { char t1[20], t2[20]; tempo(s->pos, t1, sizeof t1); tempo(s->dur, t2, sizeof t2); icone(s->estado == PAUSADO ? I_PAUSA : I_PLAY, x - 4, y + 92, BRANCO, 255); texto(ROT, x + 58, y + 100, 0, BRANCO, t1); int w = largura(ROT, t2), x0 = x + 170, L = 1810 - w - 24 - x0; texto_dir(ROT, 1810, y + 100, CINZA, t2); caixa(x0, y + 112, L, 8, 4, BRANCO, 60); if (s->dur > 0) { if (s->mem_fim > s->mem_ini) { int a = lim((int)(L * s->mem_ini / s->dur), 0, L), b = lim((int)(L * s->mem_fim / s->dur), 0, L); caixa(x0 + a, y + 112, b - a, 8, 4, BRANCO, 90); } int q = (int)(L * (s->pos / s->dur)); q = lim(q, 0, L); caixa(x0, y + 112, q, 8, 4, REALCE, 255); caixa(x0 + q - 10, y + 106, 20, 20, 10, BRANCO, 255); } }
    x = 110; y = 1000; if (vivo) { x = botao(x, y, B_CIMABAIXO, "Canal"); x = botao(x, y, B_LADOS, "Lista"); } else { x = botao(x, y, B_X, s->estado == PAUSADO ? "Continuar" : "Pausar"); x = botao(x, y, B_LADOS, "10 s"); x = botao(x, y, B_L2R2, "1 min"); } if (pl_v && pl_v != &veps) x = botao(x, y, B_T, marcado(&favoritos, pl_chave) >= 0 ? "Tirar dos favoritos" : "Favoritar"); x = botao(x, y, B_Q, "Áudio e legendas"); x = botao(x, y, B_OPT, fmts[ajustes.formato]); botao(x, y, B_O, "Voltar");
}
/* ---- audio e legendas, por cima do video */
static int fx_sel; static float cl_y; static int cl_g, cl_i;
enum { O_FAIXA, O_TAM, O_FUNDO, O_ATRASO, O_MARCAR, O_CREDITOS, O_PASSADOS, O_FORMATO };
typedef struct { int op; Faixa f; } Opcao;
static int opcoes(Opcao *o, const Situ *s) {
    Faixa f[50]; int n = 0, m = player_faixas(pl, f, 49); for (int i = 0; i < m; i++) o[n++] = (Opcao){ O_FAIXA, f[i] };
    if (s->legendas) { o[n++].op = O_TAM; o[n++].op = O_FUNDO; o[n++].op = O_ATRASO; } if (pl_v == &veps && ajustes.intro != INTRO_NAO) o[n++].op = O_MARCAR; if (pl_v == &veps && ajustes.final != INTRO_NAO) o[n++].op = O_CREDITOS; if (pl_arquivo) o[n++].op = O_PASSADOS; o[n++].op = O_FORMATO; return n;
}
static void faixas_desenha(const Situ *s) {
    static Opcao o[60]; int n = opcoes(o, s), y = 110; fx_sel = lim(fx_sel, 0, n - 1); caixa(1220, 0, 700, 1080, 0, COR(20, 16, 28), 238); texto(TIT, 1262, 34, 0, BRANCO, "Áudio e legendas"); int de = fx_sel > 11 ? fx_sel - 11 : 0, ant = -1;
    for (int k = de; k < n; k++) {
        int q = o[k].op == O_FAIXA ? o[k].f.legenda : 2; if (q != ant) { ant = q; texto(ROT, 1262, y + 6, 0, REALCE, q == 0 ? "Áudio" : q == 1 ? "Legenda" : "Opções"); y += 42; } if (y > 960) break;
        int e = k == fx_sel; caixa(1250, y, 640, 56, 12, e ? COR(90, 60, 46) : PAINEL, 255); if (e) contorno((Caixa){ 1253, y + 3, 634, 50 }, 10, 3, REALCE, 255); char b[60] = ""; const char *t = "";
        switch (o[k].op) { case O_FAIXA: t = o[k].f.nome; if (o[k].f.sel) snprintf(b, sizeof b, "em uso"); break; case O_TAM: t = "Tamanho"; snprintf(b, sizeof b, "%s", tams[ajustes.leg_tam]); break; case O_FUNDO: t = "Fundo escuro"; snprintf(b, sizeof b, "%s", ajustes.leg_fundo ? "Sim" : "Não"); break; case O_ATRASO: { t = "Adiantar ou atrasar a legenda"; double a = player_atraso(pl, 0); if (fabs(a) < .05) snprintf(b, sizeof b, "0 s"); else { int z = (int)(fabs(a) * 10 + .5); snprintf(b, sizeof b, "%c%d,%d s", a < 0 ? '-' : '+', z / 10, z % 10); } break; } case O_MARCAR: t = "A abertura da série acabou agora"; break; case O_CREDITOS: t = "Os créditos começaram agora"; break; case O_PASSADOS: t = "Programas que já passaram"; break; default: t = "Formato da imagem"; snprintf(b, sizeof b, "%s", fmts[ajustes.formato]); }
        int w = b[0] ? texto_dir(ROT, 1872, y + 14, o[k].op == O_FAIXA ? VERDE : CINZA, b) : 0; texto(TXT, 1272, y + 10, 580 - w, BRANCO, t); y += 62;
    }
    int x = botao(1262, 1020, B_X, "Escolher"); if (o[fx_sel].op == O_ATRASO) x = botao(x, 1020, B_LADOS, "0,5 s"); botao(x, 1020, B_O, "Fechar");
}
static void faixas_tecla(int t, const Situ *s) {
    static Opcao o[60]; int n = opcoes(o, s); fx_sel = lim(fx_sel, 0, n - 1); const Opcao *q = &o[fx_sel]; if (t == T_O || t == T_Q) { painel = V_NADA; return; } if (t == T_CIMA) { fx_sel = (fx_sel + n - 1) % n; return; } if (t == T_BAIXO) { fx_sel = (fx_sel + 1) % n; return; }
    if (q->op == O_ATRASO) { if (t == T_ESQ) player_atraso(pl, -.5); else if (t == T_DIR) player_atraso(pl, .5); else if (t == T_X) player_atraso(pl, -player_atraso(pl, 0)); return; } if (t != T_X) return;
    switch (q->op) {
        case O_FAIXA: player_escolher(pl, q->f.legenda, q->f.i); break; case O_TAM: ajustes.leg_tam = (ajustes.leg_tam + 1) % 4; ajustes_gravar(); break; case O_FUNDO: ajustes.leg_fundo ^= 1; ajustes_gravar(); break; case O_FORMATO: ajustes.formato = (ajustes.formato + 1) % 3; ajustes_gravar(); break;
        case O_MARCAR: painel = V_NADA; if (player_marcar(pl)) aviso(1, "Não deu: assista à abertura inteira e aperte quando ela acabar"); else aviso(0, "Pronto! Nos próximos episódios aparece o botão de pular"); break;
        case O_CREDITOS: painel = V_NADA; if (player_marcar_final(pl)) aviso(1, "Aperte isto perto do fim do episódio, quando os créditos começarem"); else aviso(0, "Pronto! Nos próximos episódios aparece o botão nesta hora"); break;
        case O_PASSADOS: { const Lista *l = listas[VIVO]; Item i; int ha = 0; for (int k = 0; l && k < l->n && !ha; k++) if (l->i[k].chave == pl_chave) { i = l->i[k]; ha = 1; } parar_video(); if (ha) passados_abre(&i); break; } default: break; }
}
/* ---- a lista de canais, por cima do video */
static Vitrine *canais_de(void) { Vitrine *v = pl_v && pl_v != &vbusca && pl_v->n && pl_v->f[0].tipo == VIVO ? pl_v : &vit[VIVO]; return v->n ? v : NULL; }
static void canais_abre(void) { Vitrine *v = canais_de(); if (!v) return; cl_g = lim(v->sel, 0, v->n - 1); cl_i = lim(v->f[cl_g].sel, 0, v->f[cl_g].n - 1); if (item_de(&v->f[cl_g], cl_i)->chave != pl_chave) for (int g = v->n - 1; g >= 0; g--) for (int k = 0; k < v->f[g].n; k++) if (item_de(&v->f[g], k)->chave == pl_chave) { cl_g = g; cl_i = k; break; } cl_y = (float)lim(cl_i - 4, 0, v->f[cl_g].n > 10 ? v->f[cl_g].n - 10 : 0); painel = V_CANAIS; }
static void canais_desenha(void) {
    Vitrine *v = canais_de(); if (!v) { painel = V_NADA; return; } cl_g = lim(cl_g, 0, v->n - 1); Fileira *f = &v->f[cl_g]; cl_i = lim(cl_i, 0, f->n - 1); caixa(0, 0, 820, 1080, 0, COR(20, 16, 28), 238); texto(SUB, 50, 36, 600, REALCE, f->nome); char b[200]; snprintf(b, sizeof b, "%d de %d", cl_i + 1, f->n); texto_dir(PEQ, 784, 44, FRACO, b);
    float a = (float)lim(cl_i - 4, 0, f->n > 10 ? f->n - 10 : 0); cl_y += (a - cl_y) * .4f; if (fabsf(a - cl_y) > .01f) sujo = 1; else cl_y = a; corte = (Caixa){ 0, 96, 820, 900 }; time_t h = time(NULL);
    for (int k = lim((int)cl_y - 1, 0, f->n); k < f->n; k++) { int y = 100 + (int)(((float)k - cl_y) * 90); if (y > 1000) break; const Item *i = item_de(f, k); int s = k == cl_i; caixa(36, y, 760, 82, 12, s ? COR(90, 60, 46) : PAINEL, 255); if (s) contorno((Caixa){ 39, y + 3, 754, 76 }, 10, 3, REALCE, 255); imagem(i->logo, CANAL, (Caixa){ 50, y + 11, 90, 60 }, 255); texto(TXT, 160, y + 8, i->chave == pl_chave ? 500 : 620, BRANCO, i->nome); if (i->chave == pl_chave) texto_dir(PEQ, 780, y + 14, VERDE, "no ar"); Programa p[1]; int n = guia_de(i->id, p, 1); if (n > 0 && p[0].ini <= h && p[0].fim > p[0].ini) { texto(PEQ, 160, y + 44, 470, CINZA, p[0].titulo); caixa(650, y + 56, 130, 5, 2, PAINEL2, 255); caixa(650, y + 56, (int)(130 * (h - p[0].ini) / (p[0].fim - p[0].ini)), 5, 2, REALCE, 255); } }
    corte = (Caixa){ 0, 0, 1920, 1080 }; int x = botao(50, 1020, B_X, "Assistir"); x = botao(x, 1020, B_LADOS, "Categoria"); botao(x, 1020, B_O, "Fechar");
}
static void canais_tecla(int t) {
    Vitrine *v = canais_de(); if (!v || t == T_O) { painel = V_NADA; return; } cl_g = lim(cl_g, 0, v->n - 1); Fileira *f = &v->f[cl_g]; if (t == T_CIMA) cl_i = (cl_i + f->n - 1) % f->n; else if (t == T_BAIXO) cl_i = (cl_i + 1) % f->n; else if (t == T_L2) cl_i = lim(cl_i - 9, 0, f->n - 1); else if (t == T_R2) cl_i = lim(cl_i + 9, 0, f->n - 1);
    else if (t == T_ESQ || t == T_DIR || t == T_L1 || t == T_R1) { cl_g = (cl_g + (t == T_ESQ || t == T_L1 ? v->n - 1 : 1)) % v->n; cl_i = lim(v->f[cl_g].sel, 0, v->f[cl_g].n - 1); cl_y = (float)lim(cl_i - 4, 0, v->f[cl_g].n > 10 ? v->f[cl_g].n - 10 : 0); }
    else if (t == T_X) { const Item *i = item_de(f, lim(cl_i, 0, f->n - 1)); if (i->chave == pl_chave) { painel = V_NADA; return; } v->sel = cl_g; f->sel = cl_i; f->desl = (float)cl_i; char g[200]; COPIA(g, f->nome); tocar(i, VIVO, g, v); }
}
/* ---- pular a abertura e o proximo episodio */
static int cartao(const Situ *s) {   /* 1 pular a abertura, 2 proximo episodio com contagem, 3 creditos com botao */
    if (painel || pl_tipo == VIVO) return 0;
    if (s->intro && ajustes.intro == INTRO_PERGUNTA && (s->estado == TOCANDO || s->estado == PAUSADO)) return 1;
    if (prox_nao || (s->estado != TOCANDO && s->estado != PAUSADO) || !proximo_ep()) return 0;
    if (ajustes.proximo && s->estado == TOCANDO && s->dur > 120 && s->pos > s->dur - 11) return 2;
    return s->final ? ajustes.final == INTRO_SOZINHO ? 2 : 3 : 0;
}
/* segundos ate passar: o fim do episodio, ou 10 s depois que os creditos comecam */
static double falta_prox(const Situ *s) { double a = s->dur - s->pos, b = s->final && ajustes.final == INTRO_SOZINHO && final_em > 0 ? final_em - s->pos : 1e9; return a < b ? a : b; }
static void cartao_desenha(int q, const Situ *s) {
    if (q == 1 || q == 3) { const char *t = q == 1 ? "Pular abertura" : "Próximo episódio"; int w = largura(SUB, t) + 110, x = 1810 - w; caixa(x, 690, w, 74, 18, COR(20, 16, 28), 240); contorno((Caixa){ x, 690, w, 74 }, 18, 3, REALCE, 255); botao(x + 24, 710, B_X, ""); texto(SUB, x + 74, 706, 0, BRANCO, t); return; }
    const Item *i = proximo_ep(); if (!i) return; double a = falta_prox(s); int f = (int)(a + .99), x = 1150; char b[300]; caixa(x, 560, 660, 210, 20, COR(20, 16, 28), 242); snprintf(b, sizeof b, "Próximo episódio em %d", f < 0 ? 0 : f); texto(ROT, x + 30, 580, 0, REALCE, b); snprintf(b, sizeof b, "T%d E%d  ·  %.200s", i->temporada, i->numero, i->nome); texto(SUB, x + 30, 614, 600, BRANCO, b); caixa(x + 30, 668, 600, 6, 3, PAINEL2, 255); caixa(x + 30, 668, lim((int)(600 * (1 - a / 11)), 0, 600), 6, 3, REALCE, 255); int k = botao(x + 30, 704, B_X, "Assistir agora"); botao(k, 704, B_O, "Cancelar");
}
static void video_tecla(int t, const Situ *s) {
    sujo = 1; if (painel == V_FAIXAS) { faixas_tecla(t, s); return; } if (painel == V_CANAIS) { canais_tecla(t); return; }
    int q = cartao(s); if (q == 1 && t == T_X) { player_ir(pl, s->intro_fim); return; } if ((q == 2 || q == 3) && t == T_X) { zapear(1); return; } if (q == 2 && t == T_O) { prox_nao = 1; return; }
    pl_osd = agora() + 5; if (t == T_O) { parar_video(); return; }
    if (t == T_T && pl_v != &veps && !(pl_tipo != VIVO && !pl_v)) { int ha = marcado(&favoritos, pl_chave) >= 0; marcar(&favoritos, pl_chave, !ha); aviso(0, ha ? "Saiu dos favoritos" : "Está nos favoritos"); return; } if (t == T_OPT) { ajustes.formato = (ajustes.formato + 1) % 3; ajustes_gravar(); return; } if (t == T_Q && s->estado != FALHOU) { painel = V_FAIXAS; fx_sel = 0; return; }
    if (s->estado == FALHOU && t == T_X) { if (pl_v) zapear(0); else parar_video(); return; } if (pl_tipo == VIVO && (t == T_ESQ || t == T_DIR)) { canais_abre(); return; } if (pl_tipo == VIVO || s->estado == FALHOU) { if (t == T_CIMA || t == T_R1) zapear(1); else if (t == T_BAIXO || t == T_L1) zapear(-1); return; }
    if (t == T_X) player_pausa(pl); else if (t == T_ESQ) player_pular(pl, -10); else if (t == T_DIR) player_pular(pl, 10); else if (t == T_L2) player_pular(pl, -60); else if (t == T_R2) player_pular(pl, 60); else if (t == T_R1) zapear(1); else if (t == T_L1) zapear(-1);
}

/* ======================================= controle */
static void tecla(int t, const Situ *s) {
    if (pl) { video_tecla(t, s); return; } sujo = 1;
    switch (modal) {
        case M_TECLADO: tec_tecla(t); return; case M_FORM: form_tecla(t); return;
        case M_QR: if (t == T_O) { web_fechar(); modal = M_NADA; } else if (t == T_T) { web_fechar(); form_abre(NULL); } return;
        case M_GRUPOS: grupos_tecla(t); return; case M_PERFIL: perfis_tecla(t); return; case M_PASSADOS: passados_tecla(t); return; case M_RETOMAR: retomar_tecla(t); return; case M_MENSAGEM: if (t == T_X || t == T_O) mensagem_fecha(); return;
        case M_PERGUNTA: if (t == T_ESQ || t == T_DIR) perg_sim ^= 1; else if (t == T_O) modal = M_NADA; else if (t == T_X) { modal = M_NADA; if (perg_qual == 3) { int eu = perg_i == perfil_ativo; if (perg_sim) { perfil_tirar(perg_i); if (eu) remontar_tudo(); perf_sel = perfil_ativo; } modal = M_PERFIL; } else if (perg_sim && perg_qual == 2) sair = 1; else if (perg_sim) { pthread_mutex_lock(&mfontes); int era = perg_i == fonte_ativa; fonte_tirar(perg_i); pthread_mutex_unlock(&mfontes); if (era) { esquecer_guias(); trocar_fonte(); } aviso(0, "Lista apagada"); } } return;
        default: inicio_tecla(t);
    }
}
/* o que o celular pediu (web.c espera a resposta) */
static void celular(void) {
    PedidoWeb w; if (!web_pedido(&w)) return;
    static char d[60000]; size_t o = 0; const size_t N = sizeof d; Situ s; memset(&s, 0, sizeof s); if (pl) player_situacao(pl, &s); sujo = 1;
    if (!strcmp(w.op, "texto")) { if (modal == M_TECLADO && !pl && tec_dono != D_SENHA) { tec_v[0] = 0; for (char *p = w.a; *p; p++) if ((uint8_t)*p < 32) *p = ' '; tec_por(w.a); } }
    else if (!strcmp(w.op, "pular")) { if (pl && pl_tipo != VIVO) { player_pular(pl, atof(w.a)); pl_osd = agora() + 4; } }
    else if (!strcmp(w.op, "buscar")) {
        snprintf(termo, sizeof termo, "%.70s", w.a); for (char *p = termo; *p; p++) if ((uint8_t)*p < 32) *p = ' '; if (pl_v == &vbusca) pl_v = NULL; buscar(); if (!pl && (modal == M_NADA || modal == M_TECLADO || modal == M_QR) && !em_serie) { modal = M_NADA; sec = S_BUSCA; no_menu = 1; t_sel = agora(); }
        o = (size_t)snprintf(d, N, "{\"achados\":["); int v = 0; for (int k = 0; k < vbusca.n; k++) for (int z = 0; z < vbusca.f[k].n && z < 40 && o < N - 2000; z++) { const Item *i = item_de(&vbusca.f[k], z); o += (size_t)snprintf(d + o, N - o, "%s{\"t\":%d,\"k\":\"%016llx\",\"n\":", v++ ? "," : "", vbusca.f[k].tipo, (unsigned long long)i->chave); o += web_json(d + o, 400, i->nome); o += (size_t)snprintf(d + o, N - o, ",\"g\":"); o += web_json(d + o, 200, vbusca.f[k].l->g[i->grupo].nome); d[o++] = '}'; } snprintf(d + o, N - o, "]}"); web_resposta(d); return;
    }
    else if (!strcmp(w.op, "tocar")) { uint64_t c = strtoull(w.a, NULL, 16); for (int k = 0; k < vbusca.n; k++) for (int z = 0; z < vbusca.f[k].n; z++) { const Item *i = item_de(&vbusca.f[k], z); if (i->chave != c) continue; int serie = vbusca.f[k].tipo == SERIE && !i->url; if (pl && serie) parar_video(); modal = M_NADA; em_serie = 0; sec = S_BUSCA; no_menu = 0; vbusca.sel = k; vbusca.f[k].sel = z; escolher(); k = vbusca.n; break; } if (pl) player_situacao(pl, &s); }
    o = (size_t)snprintf(d, N, "{\"tocando\":"); o += web_json(d + o, 600, pl ? pl_nome : ""); snprintf(d + o, N - o, ",\"vivo\":%d,\"pausado\":%d,\"pos\":%.0f,\"dur\":%.0f,\"teclado\":%d}", pl && pl_tipo == VIVO, pl && s.estado == PAUSADO, s.pos, s.dur, modal == M_TECLADO && !pl && tec_dono != D_SENHA); web_resposta(d);
    /* as teclas por ultimo: uma delas pode fechar a pagina, e o celular ja tem a resposta */
    if (!strcmp(w.op, "tecla")) { static const char *const nm[] = { "cima", "baixo", "esq", "dir", "x", "o", "q", "t", "l1", "r1", "l2", "r2", "opt" }; for (int i = 0; i < 13; i++) if (!strcmp(w.a, nm[i])) tecla(i, &s); }
}
static int do_teclado(SDL_Keycode k) { switch (k) { case SDLK_UP: return T_CIMA; case SDLK_DOWN: return T_BAIXO; case SDLK_LEFT: return T_ESQ; case SDLK_RIGHT: return T_DIR; case SDLK_RETURN: return T_X; case SDLK_ESCAPE: return T_O; case SDLK_F1: return T_Q; case SDLK_F2: return T_T; case SDLK_F3: return T_OPT; case SDLK_PAGEUP: return T_L2; case SDLK_PAGEDOWN: return T_R2; case SDLK_F5: return T_L1; case SDLK_F6: return T_R1; default: return -1; } }
static int do_controle(int b) { switch (b) { case SDL_CONTROLLER_BUTTON_DPAD_UP: return T_CIMA; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return T_BAIXO; case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return T_ESQ; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return T_DIR; case SDL_CONTROLLER_BUTTON_A: return T_X; case SDL_CONTROLLER_BUTTON_B: return T_O; case SDL_CONTROLLER_BUTTON_X: return T_Q; case SDL_CONTROLLER_BUTTON_Y: return T_T; case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return T_L1; case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return T_R1; case SDL_CONTROLLER_BUTTON_START: return T_OPT; case SDL_CONTROLLER_BUTTON_LEFTSTICK: return T_L3; default: return -1; } }
static int segurada = -1; static double repete; static void aperta(int t, const Situ *s) { if (t < 0) return; tecla(t, s); if (t <= T_DIR || t == T_L2 || t == T_R2 || (t == T_Q && modal == M_TECLADO)) { segurada = t; repete = agora() + .38; } } static void solta(int t) { if (t == segurada) segurada = -1; }
static void eventos(const Situ *s) {
    SDL_Event e; static int eixo[SDL_CONTROLLER_AXIS_MAX]; while (SDL_PollEvent(&e)) switch (e.type) {
        case SDL_QUIT: sair = 1; break; case SDL_CONTROLLERDEVICEADDED: SDL_GameControllerOpen(e.cdevice.which); break; case SDL_WINDOWEVENT: sujo = 1; break;
        case SDL_TEXTINPUT: if (modal == M_TECLADO && !pl) tec_por(e.text.text); break;
        case SDL_KEYDOWN: if (modal == M_TECLADO && e.key.keysym.sym == SDLK_BACKSPACE) { tec_apaga(); break; } if (modal == M_TECLADO && e.key.keysym.sym == SDLK_RETURN && !getenv("LMKGTV_TESTE")) { tec_fim(1); break; } if (!e.key.repeat) aperta(do_teclado(e.key.keysym.sym), s); break; case SDL_KEYUP: solta(do_teclado(e.key.keysym.sym)); break;
        case SDL_CONTROLLERBUTTONDOWN: aperta(do_controle(e.cbutton.button), s); break; case SDL_CONTROLLERBUTTONUP: solta(do_controle(e.cbutton.button)); break;
        case SDL_CONTROLLERAXISMOTION: { int a = e.caxis.axis, v = e.caxis.value, n = a == SDL_CONTROLLER_AXIS_TRIGGERLEFT || a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT ? v > 16000 : v > 20000 ? 1 : v < -20000 ? -1 : abs(v) < 12000 ? 0 : eixo[a]; if (n == eixo[a]) break; int t[2] = { -1, -1 }; if (a == SDL_CONTROLLER_AXIS_LEFTX) { t[0] = T_ESQ; t[1] = T_DIR; } else if (a == SDL_CONTROLLER_AXIS_LEFTY) { t[0] = T_CIMA; t[1] = T_BAIXO; } else if (a == SDL_CONTROLLER_AXIS_TRIGGERLEFT) t[1] = T_L2; else if (a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) t[1] = T_R2; if (eixo[a]) solta(t[eixo[a] > 0]); eixo[a] = n; if (n) aperta(t[n > 0], s); break; }
        default: break; }
    if (segurada >= 0 && agora() > repete) { repete = agora() + (pl ? .25 : .085); tecla(segurada, s); }
}
#ifdef TESTE   /* roteiro para o PC: "tempo:tecla" e "tempo:foto" em LMKGTV_ROTEIRO */
static void roteiro(const Situ *s) { static const char *p; static double t0; static int n; if (!t0) { t0 = agora(); p = getenv("LMKGTV_ROTEIRO"); } float q; char k[40]; int l; while (p && sscanf(p, " %f:%39[^ ]%n", &q, k, &l) == 2) { if (agora() - t0 < q) return; p += l; static const char *const nm[] = { "cima", "baixo", "esq", "dir", "x", "o", "q", "t", "l1", "r1", "l2", "r2", "opt", "l3" }; if (!strncmp(k, "foto", 4)) { char c[200]; snprintf(c, sizeof c, "%s/%02d-%s.bmp", getenv("LMKGTV_FOTOS"), ++n, k + 4); SDL_SaveBMP(tela, c); } else if (!strcmp(k, "fim")) sair = 1; else if (!strncmp(k, "txt=", 4)) tec_por(k + 4); else for (int i = 0; i < NT; i++) if (!strcmp(k, nm[i])) tecla(i, s); return; } }
#endif
/* um titulo nativo nao pode so sair do main: o PS5 mostraria um erro sem explicacao */
static int desistir(const char *t) {
#ifdef NATIVO
    int sceKernelSendNotificationRequest(int, void *, size_t, int); static struct { char a[45], t[3075]; } n; snprintf(n.t, sizeof n.t, "Lmkg TV: %s", T(t)); sceKernelSendNotificationRequest(0, &n, sizeof n, 0); SDL_Delay(1500); sceSystemServiceLoadExec("exit", NULL); SDL_Delay(5000);
#else
    (void)t;
#endif
    return 1;
}
int main(int c, char **v) {
    signal(SIGPIPE, SIG_IGN); pastas(c ? v[0] : NULL);
#if defined(__PROSPERO__)
    { int z = 0, h = 0; if (!sceSystemServiceParamGetInt(4, &z)) { if (sceSystemServiceParamGetInt(5, &h)) h = 0; fuso = (z + (h == 1 ? 60 : 0)) * 60L; fuso_ok = 1; registro("fuso %d min, verao %d", z, h); } }
#endif
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1"); if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER)) { registro("SDL: %s", SDL_GetError()); return desistir("o PS5 não liberou o vídeo"); }
    registro("SDL iniciado");
    SDL_Window *w = SDL_CreateWindow("Lmkg TV", 0, 0, 1920, 1080, 0); SDL_Surface *j = w ? SDL_GetWindowSurface(w) : NULL; if (!j) { registro("janela: %s", SDL_GetError()); return desistir("a tela não abriu"); }
    int direto = j->w == 1920 && j->h == 1080 && j->format->format == SDL_PIXELFORMAT_ABGR8888; tela = direto ? j : SDL_CreateRGBSurfaceWithFormat(0, 1920, 1080, 32, SDL_PIXELFORMAT_ABGR8888); registro("tela %dx%d %s", j->w, j->h, SDL_GetPixelFormatName(j->format->format)); SDL_SetSurfaceBlendMode(tela, SDL_BLENDMODE_NONE); if (desenho_abrir()) return desistir("faltam arquivos na pasta do aplicativo");
    registro("desenho pronto");
    ajustes_ler(); fontes_ler(); idioma_definir(); perfis_ler(); if (!ajustes.avisado) modal = M_MENSAGEM; else if (n_perfis > 1) perfis_abre(); if (ajustes.celular && web_abrir(qr_end, sizeof qr_end, qr_pin)) registro("celular: sem rede"); player_audio(); for (int i = 0; i < 300; i++) guias[i].id = -1; fio_tela = pthread_self(); fio(ajudante, NULL); fio(vigia, NULL); carregar(0); registro("pronto"); const double comeco = agora(); int firme = 0; t_sel = agora(); double ult = 0; int ult_min = -1, tinha_osd = 0; Situ s; memset(&s, 0, sizeof s);
    while (!sair) {
        if (!firme && agora() - comeco > 4) { firme = 1; char m[600]; snprintf(m, sizeof m, "%s/abrindo", pasta_dados); unlink(m); }
        atomic_fetch_add(&pulso, 1); if (pl) player_situacao(pl, &s);
        eventos(&s);
#ifdef TESTE
        roteiro(&s);
#endif
        celular(); receber(); if (atomic_exchange(&imagens_novas, 0)) sujo = 1;
        pthread_mutex_lock(&mg); Lista *l = NULL; int chg = 0; if (serie_e == 3) { l = serie_l; serie_l = NULL; serie_e = 0; chg = 1; } pthread_mutex_unlock(&mg); if (chg) { if (l && em_serie) { vit_solta(&veps); lista_solta(eps); eps = l; montar(&veps, eps, VIVO, 0); const Ultimo *u = ultimo_de(serie_chave); for (int a = 0; u && a < veps.n; a++) for (int k = 0; k < veps.f[a].n; k++) if (item_de(&veps.f[a], k)->chave == u->ep) { veps.sel = a; veps.f[a].sel = k; } t_sel = agora(); sujo = 1; } else { lista_solta(l); if (em_serie) { em_serie = 0; aviso(1, "%s", serie_erro); } } }
        int wm = atomic_exchange(&web_mudou, 0); if (wm) { esquecer_guias(); trocar_fonte(); if (wm == 2 && modal == M_QR) { web_fechar(); modal = M_NADA; if (sec == S_AJUSTES || sec == S_BUSCA) sec = S_TV; no_menu = 1; aviso(0, "Lista recebida do celular"); } }
        time_t h = time(NULL); if (h / 20 != ult_min) { ult_min = (int)(h / 20); sujo = 1; } int ha_aviso = agora() < aviso_ate; static int tinha_aviso; if (ha_aviso != tinha_aviso) { tinha_aviso = ha_aviso; sujo = 1; }
        int mostra = 0;
        if (pl) {
            player_situacao(pl, &s); if (s.intro && ajustes.intro == INTRO_SOZINHO && !intro_ja && s.estado == TOCANDO) { intro_ja = 1; player_ir(pl, s.intro_fim); aviso(0, "Abertura pulada"); ha_aviso = 1; } if (s.final && ajustes.final == INTRO_SOZINHO && !prox_nao && proximo_ep()) { if (final_em <= 0 || s.pos < final_em - 11) final_em = s.pos + 10; if (s.estado == TOCANDO && s.pos >= final_em) { zapear(1); continue; } } int ct = cartao(&s), osd = agora() <= pl_osd || s.estado != TOCANDO || ha_aviso || painel || ct; if (s.estado != TOCANDO && s.estado != PAUSADO && s.estado != FALHOU) sujo = 1; if (osd != tinha_osd || (osd && agora() - ult > .25)) sujo = 1; tinha_osd = osd;
            if (pl_tipo != VIVO && agora() - pl_salvo > 20 && s.estado == TOCANDO && s.dur > 60 && s.pos > 30) { pl_salvo = agora(); posicao_por(pl_chave, s.pos, s.dur); }
            if (s.fim) { if (ajustes.proximo && !prox_nao && proximo_ep()) zapear(1); else parar_video(); continue; }
            int de_novo = sujo; sujo = 0; mostra = player_quadro(pl, tela, ajustes.formato, de_novo) || de_novo; if (mostra && osd && (!painel || s.estado != TOCANDO)) video_desenha(&s); if (mostra) player_legenda(pl, painel == V_NADA && (agora() <= pl_osd || s.estado == PAUSADO) ? ct ? 680 : 800 : 1030); if (mostra && osd) { if (painel == V_FAIXAS) faixas_desenha(&s); else if (painel == V_CANAIS) canais_desenha(); else if (ct) cartao_desenha(ct, &s); ult = agora(); }
        } else if (sujo) { sujo = 0; if (modal == M_QR) qr_desenha(); else { inicio_desenha(); if (modal == M_TECLADO) tec_desenha(); else if (modal == M_FORM) form_desenha(); else if (modal == M_GRUPOS) grupos_desenha(); else if (modal == M_PERGUNTA) pergunta_desenha(); else if (modal == M_PERFIL) perfis_desenha(); else if (modal == M_PASSADOS) passados_desenha(); else if (modal == M_RETOMAR) retomar_desenha(); else if (modal == M_MENSAGEM) mensagem_desenha(); } mostra = 1; }
        if (mostra && ha_aviso) { int q = largura(TXT, aviso_t); if (q > 1500) q = 1500; int ya = pl || modal == M_TECLADO ? 50 : 940; caixa(960 - q / 2 - 34, ya, q + 68, 66, 20, aviso_mau ? COR(120, 36, 44) : COR(70, 60, 92), 250); texto(TXT, 960 - q / 2, ya + 15, 1500, BRANCO, aviso_t); }
        if (mostra) { if (!direto) { SDL_Surface *o = SDL_GetWindowSurface(w); if (o) SDL_BlitSurface(tela, NULL, o, NULL); } SDL_UpdateWindowSurface(w); tela_virou(); } else if (pl) tela_espera(); else SDL_Delay(3);
    }
    if (pl) parar_video(); ajustes.celular = 0; web_fechar(); registro("fim"); SDL_Delay(300);
#ifdef NATIVO
    sceSystemServiceLoadExec("exit", NULL); SDL_Delay(5000);   /* um titulo nao encerra o proprio processo: pede ao sistema */
#endif
    SDL_Quit(); return 0;
}
