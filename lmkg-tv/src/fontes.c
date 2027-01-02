#include <stdarg.h>
/* fontes.c: as listas do usuario (Xtream com servidores reservas, M3U), o cache e os favoritos */
#include <ctype.h>
#include <curl/curl.h>
#include <pthread.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "tv.h"
Fonte fontes[FONTES]; int n_fontes, fonte_ativa;

static char *dados(char *d, size_t n, const char *nome) { snprintf(d, n, "%s/%s", pasta_dados, nome); return d; }

/* ======================================= as fontes */
static void aparar(char *s) { size_t n = strlen(s); while (n && isspace((uint8_t)s[n - 1])) s[--n] = 0; size_t i = 0; while (isspace((uint8_t)s[i])) i++; memmove(s, s + i, n - i + 1); }
static void soltar_url(char *s) { char *o = s; unsigned v; while (*s) { if (*s == '%' && sscanf(s + 1, "%2x", &v) == 1 && v) { *o++ = (char)v; s += 3; } else { *o++ = *s == '+' ? ' ' : *s; s++; } } *o = 0; }
static int parametro(const char *u, const char *nome, char *d, size_t n) {
    size_t l = strlen(nome); const char *p = strchr(u, '?');
    while (p) { p++; if (!strncasecmp(p, nome, l) && p[l] == '=') { snprintf(d, n, "%.*s", (int)strcspn(p + l + 1, "&#"), p + l + 1); soltar_url(d); return 1; } p = strchr(p, '&'); }
    return 0;
}
void fonte_arrumar(Fonte *f) {
    char u[128], s[128];
    for (int i = 0; i < f->n; i++) { aparar(f->link[i]); char t[512]; if (f->link[i][0] && !strstr(f->link[i], "://") && f->link[i][0] != '/') { snprintf(t, sizeof t, "http://%.500s", f->link[i]); COPIA(f->link[i], t); } }
    /* um link get.php e uma conta Xtream: como Xtream ha categorias, filmes e guia */
    for (int i = 0; i < f->n; i++) if ((strstr(f->link[i], "get.php?") || strstr(f->link[i], "player_api.php?")) && parametro(f->link[i], "username", u, sizeof u) && parametro(f->link[i], "password", s, sizeof s)) {
        if (!f->usuario[0]) { COPIA(f->usuario, u); COPIA(f->senha, s); }
        f->tipo = XTREAM;
    }
    aparar(f->usuario); aparar(f->senha); aparar(f->nome); aparar(f->agente);
    if (f->tipo == XTREAM) for (int i = 0; i < f->n; i++) {
        static const char *const fins[] = { "/get.php", "/player_api.php", "/xmltv.php", "/c/" }; char *b = strstr(f->link[i], "://"); if (!b) continue;
        for (int k = 0; k < 4; k++) { char *p = strstr(b + 3, fins[k]); if (p) *p = 0; }
        size_t l = strlen(f->link[i]); while (l && f->link[i][l - 1] == '/') f->link[i][--l] = 0;
    }
    int n = 0; for (int i = 0; i < f->n; i++) { int rep = !f->link[i][0]; for (int k = 0; k < n; k++) rep |= !strcmp(f->link[k], f->link[i]); if (!rep) { if (n != i) memcpy(f->link[n], f->link[i], sizeof f->link[0]); n++; } }
    f->n = n; if (f->atual >= n) f->atual = 0;
    if (!f->nome[0] && n) { const char *h = strstr(f->link[0], "://"); h = h ? h + 3 : f->link[0]; snprintf(f->nome, sizeof f->nome, "%.*s", (int)strcspn(h, "/:?"), h); if (!f->nome[0]) COPIA(f->nome, "Minha lista"); }
    if (!f->id[0]) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); snprintf(f->id, sizeof f->id, "%lx%05lx", (long)t.tv_sec, (t.tv_nsec >> 8) & 0xfffff); }
    if (f->usuario[0]) { segredo(f->usuario); char *e = curl_easy_escape(NULL, f->usuario, 0); segredo(e); curl_free(e); }
    if (f->senha[0]) { segredo(f->senha); char *e = curl_easy_escape(NULL, f->senha, 0); segredo(e); curl_free(e); }
}
void fontes_ler(void) {   /* fontes.txt: pode ser editado no PC e copiado por FTP */
    char c[700], *d = ler_arquivo(dados(c, sizeof c, "fontes.txt"), NULL), *l, *r = d; Fonte *f = NULL; n_fontes = 0; fonte_ativa = 0;
    while (d && (l = strsep(&r, "\n"))) {
        aparar(l); char *v = strchr(l, '='); if (!*l || *l == '#') continue;
        if (!strcasecmp(l, "[fonte]")) { if (n_fontes == FONTES) break; f = &fontes[n_fontes++]; memset(f, 0, sizeof *f); continue; }
        if (!v) continue;
        *v++ = 0; aparar(l); aparar(v); if (!strcmp(l, "ativa")) { fonte_ativa = atoi(v); continue; }
        if (!f) continue;
        if (!strcmp(l, "id")) COPIA(f->id, v); else if (!strcmp(l, "nome")) COPIA(f->nome, v); else if (!strcmp(l, "tipo")) f->tipo = !strcasecmp(v, "m3u") ? M3U : XTREAM;
        else if (!strcmp(l, "link")) { if (f->n < LINKS) COPIA(f->link[f->n++], v); } else if (!strcmp(l, "usuario")) COPIA(f->usuario, v); else if (!strcmp(l, "senha")) COPIA(f->senha, v); else if (!strcmp(l, "agente")) COPIA(f->agente, v);
    }
    free(d); int falta_id = 0; for (int i = 0; i < n_fontes; i++) { falta_id |= !fontes[i].id[0]; fonte_arrumar(&fontes[i]); }
    if (fonte_ativa < 0 || fonte_ativa >= n_fontes) fonte_ativa = 0;
    if (falta_id) fontes_gravar();
    registro("%d fontes", n_fontes);
}
void fontes_gravar(void) {
    char c[700]; size_t cap = 65536 + (size_t)n_fontes * (LINKS * 600 + 1000), o = 0; char *d = malloc(cap); if (!d) return;
    o += (size_t)snprintf(d, cap, "# Lmkg TV. Cada lista comeca em [fonte]. Repita link= para os servidores reservas: o primeiro e o principal.\nativa=%d\n", fonte_ativa);
    for (int i = 0; i < n_fontes; i++) {
        const Fonte *f = &fontes[i]; o += (size_t)snprintf(d + o, cap - o, "\n[fonte]\nid=%s\nnome=%s\ntipo=%s\n", f->id, f->nome, f->tipo == M3U ? "m3u" : "xtream");
        for (int k = 0; k < f->n; k++) o += (size_t)snprintf(d + o, cap - o, "link=%s\n", f->link[k]);
        if (f->usuario[0]) o += (size_t)snprintf(d + o, cap - o, "usuario=%s\nsenha=%s\n", f->usuario, f->senha);
        if (f->agente[0]) o += (size_t)snprintf(d + o, cap - o, "agente=%s\n", f->agente);
    }
    gravar_arquivo(dados(c, sizeof c, "fontes.txt"), d, o); free(d);
}
int fonte_por(const Fonte *nova) {
    Fonte f = *nova; fonte_arrumar(&f); int i = 0; while (i < n_fontes && strcmp(fontes[i].id, f.id)) i++;
    if (i == FONTES) return -1;
    if (i == n_fontes) n_fontes++;
    fontes[i] = f; fontes_gravar(); return i;
}
static void cache(const char *id, int tipo, int grupos, char *d, size_t n) { snprintf(d, n, "%s/cache/%s-%c%c.json", pasta_dados, id, "vfs"[tipo], grupos ? 'g' : 'i'); }
void fonte_tirar(int i) {
    if (i < 0 || i >= n_fontes) return;
    char c[700]; for (int t = 0; t < TIPOS; t++) for (int g = 0; g < 2; g++) { cache(fontes[i].id, t, g, c, sizeof c); unlink(c); }
    memmove(fontes + i, fontes + i + 1, (size_t)(n_fontes - i - 1) * sizeof *fontes); n_fontes--;
    if (fonte_ativa > i || fonte_ativa >= n_fontes) fonte_ativa--;
    if (fonte_ativa < 0) fonte_ativa = 0;
    fontes_gravar();
}

/* ======================================= a rede */
typedef struct { Resposta *r; size_t max; atomic_int *parar; char e[CURL_ERROR_SIZE]; } Baixa;
#define DE_LISTA (100u << 20)   /* so as listas passam deste limite */
atomic_llong baixados; static char etapa_t[200]; static pthread_mutex_t me = PTHREAD_MUTEX_INITIALIZER;
void etapa(const char *f, ...) { char t[200]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); t[strcspn(t, "\r\n")] = 0; pthread_mutex_lock(&me); int novo = strcmp(t, etapa_t) != 0; COPIA(etapa_t, t); pthread_mutex_unlock(&me); if (novo && *t) registro("  %s", t); }
void etapa_ler(char *d, size_t n) { pthread_mutex_lock(&me); snprintf(d, n, "%s", etapa_t); pthread_mutex_unlock(&me); }
/* A limpeza fecha conexoes e espera fios do curl. Ela fica com um fio so dela: se algo ali parar, o aplicativo segue. */
typedef struct Lixo { struct Lixo *prox; CURL *c; CURLM *m; } Lixo;
static Lixo *lixo, **lixo_fim = &lixo; static pthread_mutex_t ml = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cl = PTHREAD_COND_INITIALIZER; static int faxineiro;
static void *faxina(void *x) { for (;;) { pthread_mutex_lock(&ml); while (!lixo) pthread_cond_wait(&cl, &ml); Lixo *l = lixo; lixo = l->prox; if (!lixo) lixo_fim = &lixo; pthread_mutex_unlock(&ml); if (l->c) curl_easy_cleanup(l->c); if (l->m) curl_multi_cleanup(l->m); free(l); } return x; }
static void limpar(CURL *c, CURLM *m) {
    if (c) { curl_easy_setopt(c, CURLOPT_ERRORBUFFER, NULL); curl_easy_setopt(c, CURLOPT_NOPROGRESS, 1L); curl_easy_setopt(c, CURLOPT_VERBOSE, 0L); curl_easy_setopt(c, CURLOPT_WRITEDATA, NULL); }
    Lixo *l = calloc(1, sizeof *l); if (!l) return;
    l->c = c; l->m = m; pthread_mutex_lock(&ml); if (!faxineiro) faxineiro = !fio(faxina, NULL); *lixo_fim = l; lixo_fim = &l->prox; pthread_cond_signal(&cl); pthread_mutex_unlock(&ml);
}
static int contar(CURL *c, curl_infotype t, char *d, size_t n, void *x) { (void)c; (void)x; if (t == CURLINFO_TEXT && n && !strstr(d, "player_api") && !strstr(d, "password") && !strstr(d, "another request")) etapa("%.*s", (int)(n < 190 ? n : 190), d); return 0; }
static size_t chegou(char *p, size_t t, size_t n, void *x) {
    Baixa *b = x; if (!b) return 0; Resposta *r = b->r; n *= t; if (b->max > DE_LISTA) atomic_fetch_add(&baixados, (long long)n); if (r->n + n > b->max) return 0;
    if (r->n + n + 1 > r->cap) { size_t c = r->cap ? r->cap * 2 : 65536; while (c < r->n + n + 1) c *= 2; char *d = realloc(r->d, c); if (!d) return 0; r->d = d; r->cap = c; }
    memcpy(r->d + r->n, p, n); r->n += n; r->d[r->n] = 0; return n;
}
static int andando(void *x, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) { (void)a; (void)b; (void)c; (void)d; const Baixa *k = x; return k->parar && atomic_load(k->parar); }
static CURL *pedido(const char *url, const char *agente, int seg, Baixa *b) {
    static char ca[640]; CURL *c = curl_easy_init(); if (!c) return NULL;
    if (!ca[0]) snprintf(ca, sizeof ca, "%s/assets/cacert.pem", pasta_app);
    curl_easy_setopt(c, CURLOPT_URL, url); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L); curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L); curl_easy_setopt(c, CURLOPT_MAXREDIRS, 6L);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https"); curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https"); curl_easy_setopt(c, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L); curl_easy_setopt(c, CURLOPT_TIMEOUT, (long)seg); curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 50L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 25L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, agente && *agente ? agente : "LmkgTV/" VERSAO); curl_easy_setopt(c, CURLOPT_CAINFO, ca);
    if (!ajustes.conferir) { curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 0L); curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 0L); }
    b->e[0] = 0; curl_easy_setopt(c, CURLOPT_ERRORBUFFER, b->e); curl_easy_setopt(c, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, chegou); curl_easy_setopt(c, CURLOPT_WRITEDATA, b); curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, andando); curl_easy_setopt(c, CURLOPT_XFERINFODATA, b); curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    return c;
}
static int avaliar(CURL *c, CURLcode r, Resposta *v, const char *e) {
    if (r != CURLE_OK && *e) registro("curl %d: %s", (int)r, e);
    long h = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &h); v->http = (int)h; v->erro[0] = 0;
    if (r == CURLE_OK && h >= 200 && h < 300) return 0;
    if (r == CURLE_OK) snprintf(v->erro, sizeof v->erro, h == 401 || h == 403 ? "Acesso negado (erro %ld)" : "O servidor respondeu erro %ld", h);
    else switch (r) {
        case CURLE_COULDNT_RESOLVE_HOST: COPIA(v->erro, "Endereço não encontrado"); break;
        case CURLE_COULDNT_CONNECT: COPIA(v->erro, "Servidor fora do ar"); break;
        case CURLE_OPERATION_TIMEDOUT: COPIA(v->erro, "O servidor demorou demais"); break;
        case CURLE_PEER_FAILED_VERIFICATION: COPIA(v->erro, "Certificado HTTPS inválido"); break;
        case CURLE_FAILED_INIT: COPIA(v->erro, "A rede do aplicativo não iniciou"); break;
        case CURLE_GOT_NOTHING: COPIA(v->erro, "O servidor fechou sem responder"); break;
        case CURLE_ABORTED_BY_CALLBACK: COPIA(v->erro, "Cancelado"); break;
        default: snprintf(v->erro, sizeof v->erro, "Falha de rede: %.90s", curl_easy_strerror(r));
    }
    return -1;
}
int baixar(const char *url, const char *agente, int seg, size_t max, Resposta *v, atomic_int *parar) {
    memset(v, 0, sizeof *v); Baixa b = { .r = v, .max = max, .parar = parar }; CURL *c = pedido(url, agente, seg, &b); if (!c) { COPIA(v->erro, "Sem memória"); return -1; }
    if (max > DE_LISTA) { atomic_store(&baixados, 0); curl_easy_setopt(c, CURLOPT_VERBOSE, 1L); curl_easy_setopt(c, CURLOPT_DEBUGFUNCTION, contar); }
    int r = avaliar(c, curl_easy_perform(c), v, b.e); limpar(c, NULL); if (!v->d && !r) { v->d = calloc(1, 1); } return r;
}
static void api(const Fonte *f, int s, const char *resto, char *d, size_t n) {
    char *u = curl_easy_escape(NULL, f->usuario, 0), *p = curl_easy_escape(NULL, f->senha, 0);
    snprintf(d, n, "%s/player_api.php?username=%s&password=%s%s", f->link[s], u, p, resto); curl_free(u); curl_free(p);
}
/* Pergunta a todos os servidores ao mesmo tempo. O principal tem preferencia: os reservas so valem se ele falhar ou passar de 4 s. */
int fonte_conectar(Fonte *f, char *erro, size_t ne, atomic_int *parar) {
    Resposta v[LINKS]; Baixa b[LINKS]; CURL *c[LINKS]; int pronto[LINKS] = { 0 }, n = f->n, melhor = -1, negado = 0, faltam = n; double t0 = agora();
    if (f->tipo == M3U) return 0;
    if (!n) { snprintf(erro, ne, "A lista não tem nenhum link"); return -1; }
    CURLM *m = curl_multi_init(); memset(v, 0, sizeof v);
    for (int i = 0; i < n; i++) { char u[1400]; api(f, i, "", u, sizeof u); b[i] = (Baixa){ .r = &v[i], .max = 4 << 20, .parar = parar }; c[i] = pedido(u, f->agente, 12, &b[i]); curl_easy_setopt(c[i], CURLOPT_VERBOSE, 1L); curl_easy_setopt(c[i], CURLOPT_DEBUGFUNCTION, contar); curl_multi_add_handle(m, c[i]); f->sit[i] = (Situacao){ 0, 0, "Sem resposta" }; }
    while (faltam && !(parar && atomic_load(parar))) {
        int vivos, r; CURLMsg *g; curl_multi_perform(m, &vivos);
        while ((g = curl_multi_info_read(m, &r))) if (g->msg == CURLMSG_DONE) for (int i = 0; i < n; i++) if (c[i] == g->easy_handle) {
            pronto[i] = 1; faltam--; f->sit[i].ms = (int)((agora() - t0) * 1000); Situacao *s = &f->sit[i];
            if (avaliar(c[i], g->data.result, &v[i], b[i].e)) { COPIA(s->erro, v[i].erro); if (v[i].http == 401 || v[i].http == 403) negado = 1; break; }
            Arena a = { 0 }; const char *p = v[i].d ? v[i].d : ""; Json *j = json_ler(&a, &p, p + v[i].n); const Json *u = json_de(j, "user_info"); const char *est = json_txt(u, "status");
            if (!u) COPIA(s->erro, "Não é um servidor Xtream"); else if (json_num(u, "auth", 0) != 1) { COPIA(s->erro, "Usuário ou senha incorretos"); negado = 1; }
            else if (*est && strcasecmp(est, "Active")) { snprintf(s->erro, sizeof s->erro, !strcasecmp(est, "Expired") ? "Assinatura vencida" : "Conta não ativa (%.30s)", est); negado = 1; }
            else { s->ok = 1; s->erro[0] = 0; time_t e = (time_t)json_num(u, "exp_date", 0); struct tm z; f->validade[0] = 0; if (e > 0 && localtime_r(&e, &z)) strftime(f->validade, sizeof f->validade, "%d/%m/%Y", &z); f->conexoes = (int)json_num(u, "max_connections", 0); }
            arena_solta(&a); break;
        }
        melhor = -1; for (int i = n - 1; i >= 0; i--) if (f->sit[i].ok) melhor = i;
        int antes = 0; for (int i = 0; i < (melhor < 0 ? 0 : melhor); i++) antes |= !pronto[i];
        if (melhor >= 0 && (!antes || agora() - t0 > 4)) break;
        curl_multi_poll(m, NULL, 0, 100, NULL);
    }
    for (int i = 0; i < n; i++) { if (melhor >= 0 && !pronto[i]) f->sit[i].erro[0] = 0; curl_multi_remove_handle(m, c[i]); limpar(c[i], NULL); free(v[i].d); registro("servidor %d de %s: %s (%d ms)", i + 1, f->nome, f->sit[i].ok ? "ok" : f->sit[i].erro[0] ? f->sit[i].erro : "nao precisou", f->sit[i].ms); }
    limpar(NULL, m); if (melhor >= 0) { f->atual = melhor; return 0; }
    int k = 0; if (negado) while (k < n - 1 && strncmp(f->sit[k].erro, "Usu", 3) && strncmp(f->sit[k].erro, "Ass", 3) && strncmp(f->sit[k].erro, "Conta", 5) && strncmp(f->sit[k].erro, "Acesso", 6)) k++;
    if (n > 1 && !negado) snprintf(erro, ne, "Nenhum dos %d servidores respondeu", n); else snprintf(erro, ne, "%s", f->sit[k].erro);
    return -1;
}
/* um pedido a API; se o servidor atual falha, os outros na ordem */
static int pedir(Fonte *f, const char *resto, int seg, Resposta *v, atomic_int *parar) {
    char u[1500];
    for (int k = 0; k < f->n; k++) {
        int s = (f->atual + k) % f->n; api(f, s, resto, u, sizeof u); int r = baixar(u, f->agente, seg, 400u << 20, v, parar); const char *p = v->d; while (p && *p && strchr(" \r\n\t\xef\xbb\xbf", *p)) p++;
        if (!r && p && (*p == '[' || *p == '{')) { if (s != f->atual) { registro("servidor %d no lugar do %d", s + 1, f->atual + 1); f->atual = s; } return 0; }
        if (!r) COPIA(v->erro, "O servidor mandou uma resposta inválida");
        registro("servidor %d: %s", s + 1, v->erro); char e[120]; COPIA(e, v->erro); free(v->d); memset(v, 0, sizeof *v); COPIA(v->erro, e);
        if (parar && atomic_load(parar)) break;
    }
    return -1;
}

/* ======================================= as listas */
void lista_solta(Lista *l) { if (l) { free(l->i); free(l->g); arena_solta(&l->a); free(l); } }
static Item *novo_item(Lista *l, int *cap) { if (l->n == *cap) { *cap = *cap ? *cap * 2 : 1024; l->i = realloc(l->i, (size_t)*cap * sizeof *l->i); if (!l->i) abort(); } Item *i = &l->i[l->n++]; memset(i, 0, sizeof *i); i->logo = i->ext = i->fundo = i->meta = i->sinopse = ""; return i; }
static Grupo *novo_grupo(Lista *l, int *cap) { if (l->ng == *cap) { *cap = *cap ? *cap * 2 : 64; l->g = realloc(l->g, (size_t)*cap * sizeof *l->g); if (!l->g) abort(); } Grupo *g = &l->g[l->ng++]; memset(g, 0, sizeof *g); return g; }
static const char *guarda(Lista *l, const char *s) { while (*s == ' ') s++; size_t n = strlen(s); while (n && s[n - 1] == ' ') n--; const char *r = arena_txt(&l->a, s, n); if (n && n < 60 && eh_texto(r)) { char b[64]; snprintf(b, sizeof b, "%s ", r); r = arena_txt(&l->a, b, n + 1); } return r; }
static const char *para_busca(Lista *l, const char *s) { char b[300]; sem_caso(s, b, sizeof b); return arena_txt(&l->a, b, strlen(b)); }
/* categoria pelo id: tabela de espalhamento */
typedef struct { int *t; unsigned m; } Indice;
static void indice(Indice *x, const Lista *l, int por_nome) { x->m = 64; while (x->m < (unsigned)l->ng * 2) x->m *= 2; x->t = malloc(x->m * sizeof *x->t); memset(x->t, 255, x->m * sizeof *x->t); for (int i = 0; i < l->ng; i++) { unsigned h = (unsigned)resumo(por_nome ? l->g[i].nome : l->g[i].id, 0) & (x->m - 1); while (x->t[h] >= 0) h = (h + 1) & (x->m - 1); x->t[h] = i; } }
static int acha(const Indice *x, const Lista *l, const char *k, int por_nome) { for (unsigned h = (unsigned)resumo(k, 0) & (x->m - 1); x->t[h] >= 0; h = (h + 1) & (x->m - 1)) if (!strcmp(por_nome ? l->g[x->t[h]].nome : l->g[x->t[h]].id, k)) return x->t[h]; return -1; }

/* "2026 · 8.0 · Drama" do que o servidor mandar */
static void ficha(const Json *j, char *d, size_t n) {
    const char *g = json_txt(j, "genre"), *t = json_txt(j, "duration"), *r = json_txt(j, "rating"), *y = json_txt(j, "releaseDate"); size_t o = 0; d[0] = 0;
    static const char *const datas[] = { "releasedate", "release_date", "year" }; for (int k = 0; k < 3 && !*y; k++) y = json_txt(j, datas[k]);
    if (y[0] >= '1' && y[0] <= '2' && strlen(y) >= 4) o += (size_t)snprintf(d + o, n - o, "%.4s", y);
    if (*r && atof(r) > 0) o += (size_t)snprintf(d + o, n - o, "%s%.1f", o ? "   \u00b7   " : "", atof(r));
    if (*t && strcmp(t, "00:00:00")) o += (size_t)snprintf(d + o, n - o, "%s%.8s", o ? "   \u00b7   " : "", t);
    if (*g) snprintf(d + o, n - o, "%s%.70s", o ? "   \u00b7   " : "", g);
    for (size_t k = strlen(d); k && ((uint8_t)d[k - 1] >= 0xc0); k--) d[k - 1] = 0;
}
static const char *pano(const Json *j) { const Json *b = json_de(j, "backdrop_path"); const char *s = b && b->tipo == '[' ? b->filho && b->filho->txt ? b->filho->txt : "" : json_txt(j, "backdrop_path"); return !strncmp(s, "http", 4) ? s : ""; }
static Lista *montar(const Fonte *f, int tipo, const Resposta *g, const Resposta *v) {
    Lista *l = calloc(1, sizeof *l); Arena a = { 0 }; int cg = 0, ci = 0; const char *p = g->d, *fim = g->d + g->n; Json *j; uint64_t base = resumo(f->id, 0) + (uint64_t)tipo * 77;
    if (json_lista(&p, fim)) while ((j = json_item(&a, &p, fim))) { if (*json_txt(j, "category_name")) { Grupo *k = novo_grupo(l, &cg); k->nome = guarda(l, json_txt(j, "category_name")); k->id = guarda(l, json_txt(j, "category_id")); } arena_solta(&a); }
    arena_solta(&a); Indice x; indice(&x, l, 0); int sem = -1; p = v->d; fim = p + v->n;
    if (json_lista(&p, fim)) while ((j = json_item(&a, &p, fim))) {
        int64_t id = json_num(j, tipo == SERIE ? "series_id" : "stream_id", -1); const char *nome = json_txt(j, "name");
        if (id >= 0 && *nome) {
            Item *i = novo_item(l, &ci); i->id = id; i->nome = guarda(l, nome); i->busca = para_busca(l, i->nome); const char *s = json_txt(j, tipo == SERIE ? "cover" : "stream_icon"); if (!strncmp(s, "http", 4)) i->logo = guarda(l, s);
            if (tipo == FILME) i->ext = guarda(l, *json_txt(j, "container_extension") ? json_txt(j, "container_extension") : "mp4");
            i->novo = json_num(j, tipo == SERIE ? "last_modified" : "added", 0); char me[200]; ficha(j, me, sizeof me); if (*me) i->meta = guarda(l, me);
            if (tipo == SERIE) { const char *b = pano(j); if (*b) i->fundo = guarda(l, b); char si[900]; COPIA(si, json_txt(j, "plot")); size_t t = strlen(si); while (t && ((uint8_t)si[t - 1] & 0xc0) == 0x80) si[--t] = 0; if (t > 890) si[t - 1] = 0; i->sinopse = guarda(l, si); }
            i->numero = (int)json_num(j, "num", 0); if (tipo == VIVO && json_num(j, "tv_archive", 0)) { i->arquivo = (int)json_num(j, "tv_archive_duration", 1); if (i->arquivo < 1) i->arquivo = 1; } i->chave = (base ^ (uint64_t)id) * 0x9e3779b97f4a7c15ull; i->grupo = acha(&x, l, json_txt(j, "category_id"), 0);
            if (i->grupo < 0) { if (sem < 0) { Grupo *k = novo_grupo(l, &cg); k->nome = "Sem categoria"; k->id = ""; sem = l->ng - 1; } i->grupo = sem; }
            l->g[i->grupo].n++;
        }
        arena_solta(&a);
    }
    arena_solta(&a); free(x.t); return l;
}
static const char *atributo(const char *l, const char *k, char *d, size_t n) {
    size_t t = strlen(k); d[0] = 0; for (const char *p = l; (p = strcasestr(p, k)); p += t) if (p[t] == '=' && p[t + 1] == '"') { const char *e = strchr(p + t + 2, '"'); if (e) snprintf(d, n, "%.*s", (int)(e - p - (long)t - 2), p + t + 2); break; } return d;
}
/* um arquivo M3U tem canais, filmes e series juntos: o endereco diz o que cada um e */
static Lista *montar_m3u(const Fonte *f, int tipo, char *d) {
    Lista *l = calloc(1, sizeof *l); int cg = 0, ci = 0; char *r = d, *s, nome[400] = "", logo_[800] = "", grupo[200] = "", grp[200] = ""; uint64_t base = resumo(f->id, 0); Grupo *k; Indice x = { 0 }; int feito = 0;
    while ((s = strsep(&r, "\n"))) {
        size_t n = strlen(s); while (n && isspace((uint8_t)s[n - 1])) s[--n] = 0;
        while (isspace((uint8_t)*s)) s++;
        if (!*s) continue;
        if (!strncasecmp(s, "#EXTINF", 7)) { atributo(s, "tvg-logo", logo_, sizeof logo_); atributo(s, "group-title", grupo, sizeof grupo); const char *v = s; int q = 0; for (const char *p = s; *p; p++) { if (*p == '"') q = !q; else if (*p == ',' && !q) { v = p + 1; break; } } if (v == s && (v = strrchr(s, ','))) v++; snprintf(nome, sizeof nome, "%s", v && *v ? v : ""); if (!nome[0]) atributo(s, "tvg-name", nome, sizeof nome); continue; }
        if (!strncasecmp(s, "#EXTGRP:", 8)) { COPIA(grp, s + 8); continue; }
        if (*s == '#' || !strstr(s, "://")) continue;
        const char *pt = strrchr(s, '.'); int vod = pt && (!strncasecmp(pt, ".mp4", 4) || !strncasecmp(pt, ".mkv", 4) || !strncasecmp(pt, ".avi", 4)); int t = strstr(s, "/series/") ? SERIE : strstr(s, "/movie/") || vod ? FILME : VIVO;
        if (t == tipo) {
            const char *g = grupo[0] ? grupo : grp[0] ? grp : "Sem categoria"; if (!feito || (unsigned)l->ng * 2 > x.m) { free(x.t); indice(&x, l, 1); feito = 1; }
            int gi = acha(&x, l, g, 1); if (gi < 0) { k = novo_grupo(l, &cg); k->nome = arena_txt(&l->a, g, strlen(g)); k->id = k->nome; gi = l->ng - 1; free(x.t); indice(&x, l, 1); }
            Item *i = novo_item(l, &ci); i->id = -1; i->nome = guarda(l, nome[0] ? nome : s); i->busca = para_busca(l, i->nome); i->url = guarda(l, s); if (!strncmp(logo_, "http", 4)) i->logo = guarda(l, logo_);
            i->grupo = gi; i->chave = resumo(s, base); i->numero = l->n; l->g[gi].n++;
        }
        nome[0] = logo_[0] = grupo[0] = grp[0] = 0;
    }
    free(x.t); for (int i = 0; i < l->ng; i++) if (strcmp(l->g[i].nome, "Sem categoria")) l->g[i].nome = guarda(l, l->g[i].nome);
    return l;
}
static double idade(const char *c) { struct stat s; return stat(c, &s) ? 1e9 : difftime(time(NULL), s.st_mtime); }
Lista *fonte_lista(Fonte *f, int tipo, int so_disco, char *erro, size_t ne, atomic_int *parar) {
    char cg[700], ci[700]; Resposta g = { 0 }, v = { 0 }; Lista *l = NULL; cache(f->id, tipo, 1, cg, sizeof cg); cache(f->id, f->tipo == M3U ? VIVO : tipo, 0, ci, sizeof ci); double t0 = agora();
    if (f->tipo == M3U) {
        /* uma lista para os tres tipos: baixada uma vez */
        if (!so_disco && (tipo == VIVO || idade(ci) > 600)) {
            int ok = 0;
            for (int k = 0; k < f->n && !ok; k++) {
                int s = (f->atual + k) % f->n; if (f->link[s][0] == '/') { v.d = ler_arquivo(f->link[s], &v.n); if (!v.d) COPIA(v.erro, "Arquivo não encontrado"); ok = v.d != NULL; } else ok = !baixar(f->link[s], f->agente, 180, 400u << 20, &v, parar);
                if (ok && !strstr(v.d, "#EXT")) { ok = 0; COPIA(v.erro, "O link não é uma lista M3U"); }
                f->sit[s].ok = ok; COPIA(f->sit[s].erro, v.erro); if (ok) f->atual = s; else { registro("lista %d: %s", s + 1, v.erro); free(v.d); v.d = NULL; }
            }
            if (!ok) { snprintf(erro, ne, "%s", v.erro); return NULL; }
            gravar_arquivo(ci, v.d, v.n);
        } else if (!(v.d = ler_arquivo(ci, &v.n))) { snprintf(erro, ne, "Lista ainda não baixada"); return NULL; }
        l = montar_m3u(f, tipo, v.d);
    } else {
        static const char *const ag[] = { "&action=get_live_categories", "&action=get_vod_categories", "&action=get_series_categories" }, *const ai[] = { "&action=get_live_streams", "&action=get_vod_streams", "&action=get_series" };
        if (so_disco) { g.d = ler_arquivo(cg, &g.n); v.d = ler_arquivo(ci, &v.n); }
        else if (pedir(f, ag[tipo], 60, &g, parar) || pedir(f, ai[tipo], 240, &v, parar)) { snprintf(erro, ne, "%s", v.erro[0] ? v.erro : g.erro); free(g.d); free(v.d); return NULL; }
        if (!g.d || !v.d) { free(g.d); free(v.d); snprintf(erro, ne, "Lista ainda não baixada"); return NULL; }
        l = montar(f, tipo, &g, &v); if (!so_disco && (l->n || l->ng)) { gravar_arquivo(cg, g.d, g.n); gravar_arquivo(ci, v.d, v.n); }
    }
    l->do_disco = so_disco; l->lido = so_disco ? idade(ci) : 0; free(g.d); free(v.d);
    registro("%s: %d itens em %d categorias%s (%.1f s)", (const char *[]){ "ao vivo", "filmes", "series" }[tipo], l->n, l->ng, so_disco ? ", do cache" : "", agora() - t0); return l;
}
Lista *fonte_episodios(Fonte *f, int64_t serie, char *erro, size_t ne) {
    char r[80]; Resposta v; snprintf(r, sizeof r, "&action=get_series_info&series_id=%lld", (long long)serie); if (pedir(f, r, 60, &v, NULL)) { snprintf(erro, ne, "%s", v.erro); return NULL; }
    Arena a = { 0 }; const char *p = v.d; Json *j = json_ler(&a, &p, v.d + v.n); const Json *e = json_de(j, "episodes"); Lista *l = calloc(1, sizeof *l); int cg = 0, ci = 0; uint64_t base = resumo(f->id, 0) + 999;
    for (const Json *t = e ? e->filho : NULL; t; t = t->irmao) {
        if (!t->filho) continue;
        long long nt = json_num(t->filho, "season", t->chave ? atoll(t->chave) : l->ng + 1); char b[60]; snprintf(b, sizeof b, nt ? "Temporada %lld" : "Especiais", nt); Grupo *g = novo_grupo(l, &cg); g->nome = arena_txt(&l->a, b, strlen(b)); g->id = g->nome; int gi = l->ng - 1;
        for (const Json *x = t->filho; x; x = x->irmao) {
            long long id = json_num(x, "id", -1); if (id < 0) continue;
            Item *i = novo_item(l, &ci); i->id = id; i->temporada = (int)nt; i->numero = (int)json_num(x, "episode_num", l->g[gi].n + 1); const char *n = json_txt(x, "title"); char u[400]; if (*n) COPIA(u, n); else snprintf(u, sizeof u, "Episódio %d", i->numero);
            i->nome = guarda(l, u); i->busca = para_busca(l, i->nome); i->ext = guarda(l, *json_txt(x, "container_extension") ? json_txt(x, "container_extension") : "mp4"); const char *im = json_txt(json_de(x, "info"), "movie_image"); if (!strncmp(im, "http", 4)) i->logo = guarda(l, im);
            i->grupo = gi; i->chave = (base ^ (uint64_t)id) * 0x9e3779b97f4a7c15ull; l->g[gi].n++;
        }
    }
    arena_solta(&a); free(v.d); if (!l->n) { lista_solta(l); snprintf(erro, ne, "O servidor não tem os episódios desta série"); return NULL; } return l;
}
/* todos os enderecos onde o canal pode estar: o servidor em uso, depois os reservas */
int fonte_enderecos(const Fonte *f, int tipo, const Item *i, char d[][1200], int servidor[], int max) {
    if (i->url) { snprintf(d[0], 1200, "%s", i->url); servidor[0] = 0; return 1; }
    static const char *const via[] = { "live", "movie", "series" }; int n = 0; char *u = curl_easy_escape(NULL, f->usuario, 0), *p = curl_easy_escape(NULL, f->senha, 0);
    if (i->quando) {   /* um programa que ja passou: as duas formas que os servidores aceitam */
        for (int k = 0; k < f->n; k++) { int s = (f->atual + k) % f->n; for (int e = 0; e < 2 && n < max; e++) { if (e) snprintf(d[n], 1200, "%s/streaming/timeshift.php?username=%s&password=%s&stream=%lld&start=%s&duration=%d", f->link[s], u, p, (long long)i->id, i->quando, i->minutos); else snprintf(d[n], 1200, "%s/timeshift/%s/%s/%d/%s/%lld.ts", f->link[s], u, p, i->minutos, i->quando, (long long)i->id); servidor[n++] = s; } }
        curl_free(u); curl_free(p); return n;
    }
    for (int k = 0; k < f->n; k++) {
        int s = (f->atual + k) % f->n; for (int e = 0; e < (tipo == VIVO ? 2 : 1) && n < max; e++) { snprintf(d[n], 1200, "%s/%s/%s/%s/%lld.%s", f->link[s], via[tipo], u, p, (long long)i->id, tipo == VIVO ? e ? "m3u8" : "ts" : i->ext); servidor[n++] = s; }
    }
    curl_free(u); curl_free(p); return n;
}
static void base64(const char *s, char *d, size_t n) {
    unsigned v = 0; int b = 0; size_t o = 0;
    for (; *s && o + 1 < n; s++) { int c = *s >= 'A' && *s <= 'Z' ? *s - 'A' : *s >= 'a' && *s <= 'z' ? *s - 'a' + 26 : *s >= '0' && *s <= '9' ? *s - '0' + 52 : *s == '+' || *s == '-' ? 62 : *s == '/' || *s == '_' ? 63 : -1; if (c < 0) continue; v = v << 6 | (unsigned)c; if ((b += 6) >= 8) { b -= 8; char x = (char)(v >> b); d[o++] = x == '\n' || x == '\r' ? ' ' : x; } }
    d[o] = 0;
}
int fonte_guia(Fonte *f, int64_t id, Programa *g, int max) {
    if (f->tipo != XTREAM || id < 0) return 0;
    char r[90], u[1500]; Resposta v; int n = 0; snprintf(r, sizeof r, "&action=get_short_epg&stream_id=%lld&limit=%d", (long long)id, max); api(f, f->atual, r, u, sizeof u); if (baixar(u, f->agente, 12, 4 << 20, &v, NULL)) { free(v.d); return 0; }
    Arena a = { 0 }; const char *p = v.d; const Json *e = json_de(json_ler(&a, &p, v.d + v.n), "epg_listings");
    for (const Json *j = e ? e->filho : NULL; j && n < max; j = j->irmao) { Programa *q = &g[n]; base64(json_txt(j, "title"), q->titulo, sizeof q->titulo); if (eh_texto(q->titulo) && strlen(q->titulo) + 2 < sizeof q->titulo) strcat(q->titulo, " "); q->ini = json_num(j, "start_timestamp", 0); q->fim = json_num(j, "stop_timestamp", 0); if (q->titulo[0] && q->fim > time(NULL)) n++; }
    arena_solta(&a); free(v.d); return n;
}
static int mais_recente(const void *a, const void *b) { long long x = ((const Programa *)a)->ini, y = ((const Programa *)b)->ini; return x < y ? 1 : x > y ? -1 : 0; }
/* o que ja passou no canal e ainda esta guardado no servidor, do mais novo ao mais velho; -1: nao respondeu */
int fonte_passados(Fonte *f, int64_t id, int dias, Programa *g, int max) {
    if (f->tipo != XTREAM || id < 0) return 0;
    char r[90]; Resposta v; int n = 0; snprintf(r, sizeof r, "&action=get_simple_data_table&stream_id=%lld", (long long)id); if (pedir(f, r, 40, &v, NULL)) { free(v.d); return -1; }
    Arena a = { 0 }; const char *p = v.d; const Json *e = json_de(json_ler(&a, &p, v.d + v.n), "epg_listings"); time_t h = time(NULL);
    for (const Json *j = e ? e->filho : NULL; j && n < max; j = j->irmao) {
        Programa *q = &g[n]; q->ini = json_num(j, "start_timestamp", 0); q->fim = json_num(j, "stop_timestamp", 0); const char *s = json_txt(j, "start"); int A, M, D, H, N;
        if (q->ini >= h || q->fim <= q->ini || q->ini < h - dias * 86400LL || (q->fim < h && !json_num(j, "has_archive", 1)) || sscanf(s, "%d-%d-%d %d:%d", &A, &M, &D, &H, &N) != 5) continue;
        base64(json_txt(j, "title"), q->titulo, sizeof q->titulo); if (eh_texto(q->titulo) && strlen(q->titulo) + 2 < sizeof q->titulo) strcat(q->titulo, " "); snprintf(q->quando, sizeof q->quando, "%04d-%02d-%02d:%02d-%02d", A % 10000, M % 100, D % 100, H % 100, N % 100); if (q->titulo[0]) n++;
    }
    arena_solta(&a); free(v.d); qsort(g, (size_t)n, sizeof *g, mais_recente); return n;
}
int fonte_detalhes(Fonte *f, int64_t id, Detalhes *d) {
    memset(d, 0, sizeof *d); if (f->tipo != XTREAM || id < 0) return -1;
    char r[90], u[1500]; Resposta v; snprintf(r, sizeof r, "&action=get_vod_info&vod_id=%lld", (long long)id); api(f, f->atual, r, u, sizeof u); if (baixar(u, f->agente, 15, 4 << 20, &v, NULL)) { free(v.d); return -1; }
    Arena a = { 0 }; const char *p = v.d; const Json *i = json_de(json_ler(&a, &p, v.d + v.n), "info"); ficha(i, d->meta, sizeof d->meta); COPIA(d->sinopse, *json_txt(i, "plot") ? json_txt(i, "plot") : json_txt(i, "description")); COPIA(d->fundo, pano(i));
    arena_solta(&a); free(v.d); return 0;
}
