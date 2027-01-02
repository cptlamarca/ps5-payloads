/* pessoal.c: os ajustes, os perfis e o que cada perfil guarda (favoritos, recentes, onde parou, categorias) */
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "tv.h"
Ajustes ajustes = { .buffer = 2, .conferir = 1, .desentrelacar = 1, .proximo = 1, .leg = LEG_AUTO, .leg_tam = 1, .nitidez = 1 }; Marcas favoritos, recentes; Perfil perfis[PERFIS]; int n_perfis, perfil_ativo, adulto_aberto;
static char *dados(char *d, size_t n, const char *nome) { snprintf(d, n, "%s/%s", pasta_dados, nome); return d; }
/* o primeiro perfil usa os nomes simples, os mesmos das versoes sem perfis */
static char *meu(char *d, size_t n, const char *nome) { const char *id = n_perfis ? perfis[perfil_ativo].id : ""; if (*id && strcmp(id, "0")) snprintf(d, n, "%s/p%s-%s", pasta_dados, id, nome); else dados(d, n, nome); return d; }

/* ======================================= ajustes */
static const struct { const char *nome; size_t onde; int max; } campos[] = {
#define C(x, m) { #x, offsetof(Ajustes, x), m }
    C(buffer, 4), C(formato, 2), C(conferir, 1), C(desentrelacar, 1), C(intro, 2), C(final, 2), C(proximo, 1), C(leg, 5), C(leg_tam, 3), C(leg_fundo, 1), C(celular, 1), C(nitidez, 2), C(idioma, 3), C(avisado, 1) };
#undef C
#define NC (sizeof campos / sizeof *campos)
static int *campo(size_t i) { return (int *)(void *)((char *)&ajustes + campos[i].onde); }
void ajustes_ler(void) {
    char c[700], *d = ler_arquivo(dados(c, sizeof c, "ajustes.txt"), NULL), *r = d, *p; if (!d) return;
    while ((p = strsep(&r, " \r\n"))) {
        char *v = strchr(p, '='); if (!v) continue;
        *v++ = 0; for (size_t i = 0; i < NC; i++) if (!strcmp(p, campos[i].nome)) { int q = atoi(v); if (q >= 0 && q <= campos[i].max) *campo(i) = q; }
        if (!strcmp(p, "senha")) COPIA(ajustes.senha, v);
        if (!strcmp(p, "pin") && strlen(v) == 4 && strspn(v, "0123456789") == 4) COPIA(ajustes.pin, v);
    }
    free(d);
}
void ajustes_gravar(void) {
    char c[700], t[600]; size_t o = 0; for (size_t i = 0; i < NC; i++) o += (size_t)snprintf(t + o, sizeof t - o, "%s=%d\n", campos[i].nome, *campo(i));
    if (ajustes.senha[0]) o += (size_t)snprintf(t + o, sizeof t - o, "senha=%s\n", ajustes.senha);
    if (ajustes.pin[0]) o += (size_t)snprintf(t + o, sizeof t - o, "pin=%s\n", ajustes.pin);
    gravar_arquivo(dados(c, sizeof c, "ajustes.txt"), t, o);
}
static void embaralha(const char *s, char *d, size_t n) { uint64_t h = resumo(s, 0x6c6d6b6774763131ull); for (int i = 0; i < 50000; i++) h = (h ^ (h >> 29)) * 0x9e3779b97f4a7c15ull + (uint64_t)i; snprintf(d, n, "%016llx", (unsigned long long)h); }
int senha_certa(const char *s) { char h[20]; embaralha(s, h, sizeof h); return !strcmp(h, ajustes.senha); }
void senha_por(const char *s) { if (*s) embaralha(s, ajustes.senha, sizeof ajustes.senha); else ajustes.senha[0] = 0; ajustes_gravar(); }

/* ======================================= favoritos e recentes */
static void marcas_gravar(const Marcas *m) {
    char c[700], *d = malloc((size_t)m->n * 17 + 1); size_t o = 0; if (!d) return;
    for (int i = 0; i < m->n; i++) o += (size_t)sprintf(d + o, "%016llx\n", (unsigned long long)m->v[i]);
    gravar_arquivo(meu(c, sizeof c, m->arq), d, o); free(d);
}
static void marca_cabe(Marcas *m) { if (m->n == m->cap) { m->cap = m->cap ? m->cap * 2 : 64; m->v = realloc(m->v, (size_t)m->cap * sizeof *m->v); } }
static void marcas_ler(Marcas *m, const char *arq, int max) {
    COPIA(m->arq, arq); m->max = max; m->n = 0; char c[700], *d = ler_arquivo(meu(c, sizeof c, arq), NULL), *p = d, *f;
    while (p) { uint64_t k = strtoull(p, &f, 16); if (f == p) break; marca_cabe(m); m->v[m->n++] = k; p = f; }
    free(d);
}
int marcado(const Marcas *m, uint64_t k) { for (int i = 0; i < m->n; i++) if (m->v[i] == k) return i; return -1; }
void marcar(Marcas *m, uint64_t k, int por) {
    int i = marcado(m, k); if (i >= 0) { memmove(m->v + i, m->v + i + 1, (size_t)(m->n - i - 1) * sizeof *m->v); m->n--; }
    if (por) { marca_cabe(m); memmove(m->v + 1, m->v, (size_t)m->n * sizeof *m->v); m->v[0] = k; m->n++; if (m->max && m->n > m->max) m->n = m->max; }
    marcas_gravar(m);
}

/* ======================================= onde cada video parou, e em que episodio cada serie ficou */
#define NPOS 600
static struct { uint64_t k; int s, d; } pos[NPOS]; static int npos; static Ultimo ult[200]; static int nult;
static void pos_ler(void) {
    npos = 0; char c[700], *d = ler_arquivo(meu(c, sizeof c, "posicoes.txt"), NULL), *r = d, *l;
    while (d && (l = strsep(&r, "\n")) && npos < NPOS) { unsigned long long k; int s, t = 0; if (sscanf(l, "%llx %d %d", &k, &s, &t) >= 2) { pos[npos].k = k; pos[npos].s = s; pos[npos++].d = t; } }
    free(d);
}
double posicao_de(uint64_t k, double *dur) { for (int i = 0; i < npos; i++) if (pos[i].k == k) { if (dur) *dur = pos[i].d; return pos[i].s; } if (dur) *dur = 0; return 0; }
void posicao_por(uint64_t k, double s, double dur) {
    int i = 0; while (i < npos && pos[i].k != k) i++;
    if (i < npos) memmove(pos + 1, pos, (size_t)i * sizeof *pos); else { if (s < 1) return; if (npos < NPOS) npos++; memmove(pos + 1, pos, (size_t)(npos - 1) * sizeof *pos); }
    pos[0].k = k; pos[0].s = (int)s; pos[0].d = (int)dur; if (s < 1) { memmove(pos, pos + 1, (size_t)(npos - 1) * sizeof *pos); npos--; }
    char c[700], *t = malloc((size_t)npos * 48 + 1); size_t o = 0; if (!t) return;
    for (i = 0; i < npos; i++) o += (size_t)sprintf(t + o, "%016llx %d %d\n", (unsigned long long)pos[i].k, pos[i].s, pos[i].d);
    gravar_arquivo(meu(c, sizeof c, "posicoes.txt"), t, o); free(t);
}
static void ult_ler(void) {
    nult = 0; char c[700], *d = ler_arquivo(meu(c, sizeof c, "episodios.txt"), NULL), *r = d, *l;
    while (d && (l = strsep(&r, "\n")) && nult < 200) { unsigned long long a, b; Ultimo u; if (sscanf(l, "%llx %llx %d %d", &a, &b, &u.t, &u.n) == 4) { u.serie = a; u.ep = b; ult[nult++] = u; } }
    free(d);
}
const Ultimo *ultimo_de(uint64_t serie) { for (int i = 0; i < nult; i++) if (ult[i].serie == serie) return &ult[i]; return NULL; }
void ultimo_por(uint64_t serie, uint64_t ep, int t, int n) {
    int i = 0; while (i < nult && ult[i].serie != serie) i++;
    if (i == nult) { if (nult < 200) nult++; else i--; }
    memmove(ult + 1, ult, (size_t)i * sizeof *ult); ult[0] = (Ultimo){ serie, ep, t, n }; char c[700], *b = malloc((size_t)nult * 64 + 1); size_t o = 0; if (!b) return;
    for (i = 0; i < nult; i++) o += (size_t)sprintf(b + o, "%016llx %016llx %d %d\n", (unsigned long long)ult[i].serie, (unsigned long long)ult[i].ep, ult[i].t, ult[i].n);
    gravar_arquivo(meu(c, sizeof c, "episodios.txt"), b, o); free(b);
}

/* ======================================= categorias: ordem, escondidas e adultas */
typedef struct { uint64_t k; int ordem, fora; } Cat;
static Cat *cat; static int ncat, ccat;
static uint64_t cat_chave(const char *fonte, int tipo, const char *nome) { char b[300]; COPIA(b, nome); size_t n = strlen(b); if (n && b[n - 1] == ' ') b[n - 1] = 0; return resumo(strlen(nome) < sizeof b ? b : nome, resumo(fonte, 0) + (uint64_t)tipo + 1); }
static Cat *cat_de(uint64_t k) { for (int i = 0; i < ncat; i++) if (cat[i].k == k) return &cat[i]; return NULL; }
static Cat *cat_nova(uint64_t k) { if (ncat == ccat) { ccat = ccat ? ccat * 2 : 128; cat = realloc(cat, (size_t)ccat * sizeof *cat); } cat[ncat] = (Cat){ k, -1, 0 }; return &cat[ncat++]; }
static void cat_ler(void) {
    ncat = 0; char c[700], *d = ler_arquivo(meu(c, sizeof c, "categorias.txt"), NULL), *r = d, *l;
    while (d && (l = strsep(&r, "\n"))) { unsigned long long k; int o, f; if (sscanf(l, "%llx %d %d", &k, &o, &f) == 3) { Cat *q = cat_nova(k); q->ordem = o; q->fora = f & 1; } }
    free(d);
}
static int adulta(const char *nome) {
    static const char *const p[] = { "adult", "xxx", "+18", "18+", "+ 18", "18 +", "porn", "erotic", "hentai", "playboy", "sexy", "sex ", "взросл", "эрот", "порн" }; char b[300]; sem_caso(nome, b, sizeof b - 1); size_t n = strlen(b); b[n] = ' '; b[n + 1] = 0;
    if (strstr(b, "adult swim")) return 0;
    for (size_t i = 0; i < sizeof p / sizeof *p; i++) if (strstr(b, p[i])) return 1;
    return 0;
}
static const int *ord_de; static int por_ordem(const void *a, const void *b) { int x = *(const int *)a, y = *(const int *)b; return ord_de[x] != ord_de[y] ? ord_de[x] < ord_de[y] ? -1 : 1 : x < y ? -1 : 1; }
void categorias_aplicar(const char *fonte, int tipo, Lista *l, int *ordem) {
    int *o = malloc(((size_t)l->ng + 1) * sizeof *o), tranca = (ajustes.senha[0] && !adulto_aberto) || (n_perfis && perfis[perfil_ativo].infantil);
    for (int g = 0; g < l->ng; g++) { const Cat *c = cat_de(cat_chave(fonte, tipo, l->g[g].nome)); ordem[g] = g; o[g] = c && c->ordem >= 0 ? c->ordem : 1000000 + g; l->g[g].fora = (c ? c->fora : 0) | (tranca && adulta(l->g[g].nome) ? 2 : 0); }
    ord_de = o; qsort(ordem, (size_t)l->ng, sizeof *ordem, por_ordem); free(o);
}
void categoria_gravar(const char *fonte, int tipo, const Lista *l, const int *ordem) {
    for (int i = 0; i < l->ng; i++) { int g = ordem[i]; uint64_t k = cat_chave(fonte, tipo, l->g[g].nome); Cat *c = cat_de(k); if (!c) c = cat_nova(k); c->ordem = i; c->fora = l->g[g].fora & 1; }
    char a[700], *t = malloc((size_t)ncat * 32 + 1); size_t o = 0; if (!t) return;
    for (int i = 0; i < ncat; i++) o += (size_t)sprintf(t + o, "%016llx %d %d\n", (unsigned long long)cat[i].k, cat[i].ordem, cat[i].fora);
    gravar_arquivo(meu(a, sizeof a, "categorias.txt"), t, o); free(t);
}

/* ======================================= perfis */
void perfis_gravar(void) {
    char c[700], t[1200]; size_t o = (size_t)snprintf(t, sizeof t, "ativo=%d\n", perfil_ativo); for (int i = 0; i < n_perfis; i++) o += (size_t)snprintf(t + o, sizeof t - o, "%s %d %s\n", perfis[i].id, perfis[i].infantil, perfis[i].nome);
    gravar_arquivo(dados(c, sizeof c, "perfis.txt"), t, o);
}
void perfil_usar(int i) { perfil_ativo = i < 0 || i >= n_perfis ? 0 : i; adulto_aberto = 0; marcas_ler(&favoritos, "favoritos.txt", 2000); marcas_ler(&recentes, "recentes.txt", 120); pos_ler(); ult_ler(); cat_ler(); }
void perfis_ler(void) {
    char c[700], *d = ler_arquivo(dados(c, sizeof c, "perfis.txt"), NULL), *r = d, *l; int at = 0; n_perfis = 0;
    while (d && (l = strsep(&r, "\r\n")) && n_perfis < PERFIS) { Perfil p; if (sscanf(l, "ativo=%d", &at) == 1) continue; if (sscanf(l, "%11[0-9a-f] %d %59[^\n]", p.id, &p.infantil, p.nome) == 3) perfis[n_perfis++] = p; }
    free(d); if (!n_perfis) perfis[n_perfis++] = (Perfil){ "0", "Principal", 0 };
    perfil_usar(at);
}
int perfil_novo(const char *nome) {
    if (n_perfis == PERFIS) return -1;
    Perfil *p = &perfis[n_perfis]; memset(p, 0, sizeof *p); COPIA(p->nome, nome); snprintf(p->id, sizeof p->id, "%lx", (long)time(NULL)); for (int i = 0; i < n_perfis; i++) if (!strcmp(perfis[i].id, p->id)) strcat(p->id, "a");
    n_perfis++; perfis_gravar(); return n_perfis - 1;
}
void perfil_tirar(int i) {
    if (n_perfis < 2 || i < 0 || i >= n_perfis) return;
    int at = perfil_ativo; perfil_ativo = i; static const char *const a[] = { "favoritos.txt", "recentes.txt", "posicoes.txt", "episodios.txt", "categorias.txt" }; char c[700]; for (int k = 0; k < 5; k++) unlink(meu(c, sizeof c, a[k]));
    memmove(perfis + i, perfis + i + 1, (size_t)(n_perfis - i - 1) * sizeof *perfis); n_perfis--; perfil_usar(at > i ? at - 1 : at == i ? 0 : at); perfis_gravar();
}
