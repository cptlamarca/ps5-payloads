/* web.c: a pagina que o celular abre pelo QR code. Fica no ar com a tela do QR aberta ou, se o usuario ligar "Celular como controle", enquanto o
 * aplicativo estiver aberto. Exige o codigo de 4 numeros. */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "pagina.h"
#include "tv.h"
#define PORTA 8095
static int ouvindo = -1; static atomic_int no_ar; static pthread_t fiow; static char pin[8]; static int erros; static double erro_em; atomic_int web_mudou; extern pthread_mutex_t mfontes;
static void campo(const char *b, const char *k, char *d, size_t n) {
    size_t t = strlen(k), o = 0; d[0] = 0;
    for (const char *p = b; p && *p; p = strchr(p, '&'), p = p ? p + 1 : p) if (!strncmp(p, k, t) && p[t] == '=') { for (p += t + 1; *p && *p != '&' && o + 1 < n; p++) { unsigned v; if (*p == '%' && sscanf(p + 1, "%2x", &v) == 1) { p += 2; if (v) d[o++] = (char)v; } else d[o++] = *p == '+' ? ' ' : *p; } d[o] = 0; return; }
}
size_t web_json(char *d, size_t n, const char *s) { size_t o = 0; if (n > 1) d[o++] = '"'; for (; *s && o + 8 < n; s++) { uint8_t c = (uint8_t)*s; if (c == '"' || c == '\\') { d[o++] = '\\'; d[o++] = (char)c; } else if (c < 32) o += (size_t)snprintf(d + o, n - o, "\\u%04x", c); else d[o++] = (char)c; } d[o++] = '"'; d[o] = 0; return o; }
static void manda(int c, const char *tipo, const void *d, size_t n) { char h[260]; int t = snprintf(h, sizeof h, "HTTP/1.1 200 OK\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n", tipo, n); const char *p = h; size_t q = (size_t)t; for (int k = 0; k < 2; k++) { while (q) { ssize_t w = send(c, p, q, MSG_NOSIGNAL); if (w <= 0) return; p += w; q -= (size_t)w; } p = d; q = n; } }
/* pedidos do controle: o fio da tela atende, porque as listas sao dele */
static pthread_mutex_t mp = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t cp = PTHREAD_COND_INITIALIZER; static PedidoWeb ped; static int ped_e; static char ped_r[60000];   /* 1 pedido, 2 sendo atendido, 3 pronto */
int web_pedido(PedidoWeb *p) { if (!atomic_load(&no_ar)) return 0; int r = 0; pthread_mutex_lock(&mp); if (ped_e == 1) { *p = ped; ped_e = 2; r = 1; } pthread_mutex_unlock(&mp); return r; }
void web_resposta(const char *j) { pthread_mutex_lock(&mp); if (ped_e == 2) { COPIA(ped_r, j); ped_e = 3; pthread_cond_broadcast(&cp); } pthread_mutex_unlock(&mp); }
static void erro(int c, const char *t);
static void controle(int c, const char *corpo) {
    static char r[60000]; r[0] = 0; struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_sec += 3; pthread_mutex_lock(&mp); campo(corpo, "op", ped.op, sizeof ped.op); campo(corpo, "a", ped.a, sizeof ped.a); ped_e = 1;
    while (ped_e != 3 && !pthread_cond_timedwait(&cp, &mp, &t)) { } if (ped_e == 3) COPIA(r, ped_r); ped_e = 0; pthread_mutex_unlock(&mp); if (r[0]) manda(c, "application/json", r, strlen(r)); else erro(c, "A TV está ocupada. Tente de novo.");
}
static void listas(int c) {
    static char d[65536]; size_t o = (size_t)snprintf(d, sizeof d, "{\"listas\":["); pthread_mutex_lock(&mfontes);
    for (int i = 0; i < n_fontes && o < sizeof d - 6000; i++) { const Fonte *f = &fontes[i]; o += (size_t)snprintf(d + o, sizeof d - o, "%s{\"id\":", i ? "," : ""); o += web_json(d + o, sizeof d - o, f->id); o += (size_t)snprintf(d + o, sizeof d - o, ",\"tipo\":\"%s\",\"nome\":", f->tipo == M3U ? "m3u" : "xtream"); o += web_json(d + o, sizeof d - o, f->nome); o += (size_t)snprintf(d + o, sizeof d - o, ",\"usuario\":"); o += web_json(d + o, sizeof d - o, f->usuario); o += (size_t)snprintf(d + o, sizeof d - o, ",\"links\":["); for (int k = 0; k < f->n; k++) { if (k) d[o++] = ','; o += web_json(d + o, sizeof d - o, f->link[k]); } o += (size_t)snprintf(d + o, sizeof d - o, "]}"); }
    pthread_mutex_unlock(&mfontes); o += (size_t)snprintf(d + o, sizeof d - o, "],\"controle\":%s}", ajustes.celular ? "true" : "false"); manda(c, "application/json", d, o);
}
static void erro(int c, const char *t) { char d[300]; size_t o = (size_t)snprintf(d, sizeof d, "{\"erro\":"); o += web_json(d + o, sizeof d - o, T(t)); d[o++] = '}'; manda(c, "application/json", d, o); }
static void atender(int c) {
    static char b[24576]; size_t n = 0, tam = 0; char *corpo = NULL; struct timeval t = { 5, 0 }; setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &t, sizeof t); double ini = agora();
    while (n < sizeof b - 1 && agora() - ini < 10) { ssize_t r = recv(c, b + n, sizeof b - 1 - n, 0); if (r <= 0) break; n += (size_t)r; b[n] = 0; if (!corpo && (corpo = strstr(b, "\r\n\r\n"))) { corpo += 4; const char *l = strcasestr(b, "\r\ncontent-length:"); tam = l && l < corpo ? strtoul(l + 17, NULL, 10) : 0; } if (corpo && (size_t)(b + n - corpo) >= tam) break; }
    if (!corpo || (size_t)(b + n - corpo) < tam) return;
    if (!strncmp(b, "GET / ", 6)) { static char pg[sizeof pagina_html]; memcpy(pg, pagina_html, pagina_html_len); size_t i = 0; while (i + 11 < pagina_html_len && memcmp(pg + i, "IDIOMA='pt'", 11)) i++; if (i + 11 < pagina_html_len) memcpy(pg + i + 8, idioma == EN ? "en" : idioma == RU ? "ru" : "pt", 2); manda(c, "text/html", pg, pagina_html_len); return; }
    if (strncmp(b, "POST /", 6)) { erro(c, "Não existe"); return; }
    char v[64]; campo(corpo, "pin", v, sizeof v);
    if (erros >= 10 && agora() - erro_em > 600) erros = 0;   /* com o controle ligado a tela do QR pode nunca fechar */
    if (erros >= 10) { erro(c, "Muitas tentativas. Feche e abra a tela do QR code na TV."); return; }
    if (strcmp(v, pin)) { erros++; erro_em = agora(); erro(c, "O código não confere com o da TV"); return; }
    char id[32]; campo(corpo, "id", id, sizeof id);
    if (!strncmp(b, "POST /listas ", 13)) listas(c);
    else if (!strncmp(b, "POST /controle ", 15)) controle(c, corpo);
    else if (!strncmp(b, "POST /tirar ", 12)) { pthread_mutex_lock(&mfontes); for (int i = 0; i < n_fontes; i++) if (!strcmp(fontes[i].id, id)) { fonte_tirar(i); break; } pthread_mutex_unlock(&mfontes); atomic_store(&web_mudou, 1); listas(c); }
    else if (!strncmp(b, "POST /salvar ", 13)) {
        static Fonte f; static char l[LINKS * 600]; memset(&f, 0, sizeof f); campo(corpo, "tipo", v, sizeof v); f.tipo = !strcmp(v, "m3u") ? M3U : XTREAM; campo(corpo, "nome", f.nome, sizeof f.nome); campo(corpo, "usuario", f.usuario, sizeof f.usuario); campo(corpo, "senha", f.senha, sizeof f.senha); campo(corpo, "links", l, sizeof l);
        char *r = l, *s; while ((s = strsep(&r, "\n")) && f.n < LINKS) if (*s) COPIA(f.link[f.n++], s);
        for (char *p = f.nome; *p; p++) if ((uint8_t)*p < 32) *p = ' ';
        for (char *p = f.usuario; *p; p++) if ((uint8_t)*p < 32) *p = ' ';
        for (char *p = f.senha; *p; p++) if ((uint8_t)*p < 32) *p = ' ';
        pthread_mutex_lock(&mfontes); for (int i = 0; *id && i < n_fontes; i++) if (!strcmp(fontes[i].id, id)) { COPIA(f.id, id); COPIA(f.agente, fontes[i].agente); if (!f.senha[0]) COPIA(f.senha, fontes[i].senha); }
        fonte_arrumar(&f); int i = -2; if (f.n && (f.tipo == M3U || (f.usuario[0] && f.senha[0]))) { i = fonte_por(&f); if (i >= 0) { fonte_ativa = i; fontes_gravar(); } } pthread_mutex_unlock(&mfontes);
        if (i == -2) erro(c, !f.n ? "Falta o link" : "Faltam o usuário e a senha"); else if (i < 0) erro(c, "Já há 16 listas. Apague uma."); else { atomic_store(&web_mudou, 2); registro("lista salva pelo celular: %s, %d links", f.nome, f.n); listas(c); }
    } else erro(c, "Não existe");
}
static void *servir(void *x) { while (atomic_load(&no_ar)) { int c = accept(ouvindo, NULL, NULL); if (c < 0) { usleep(50000); continue; } if (atomic_load(&no_ar)) atender(c); close(c); } return x; }
static int meu_ip(char *d, size_t n) { int s = socket(AF_INET, SOCK_DGRAM, 0); struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(53) }; socklen_t t = sizeof a; a.sin_addr.s_addr = inet_addr("8.8.8.8"); int ok = s >= 0 && !connect(s, (struct sockaddr *)&a, sizeof a) && !getsockname(s, (struct sockaddr *)&a, &t) && a.sin_addr.s_addr && inet_ntop(AF_INET, &a.sin_addr, d, (socklen_t)n); if (s >= 0) close(s); return ok; }
int web_abrir(char *end, size_t n, char *codigo) {
    char ip[64]; if (!meu_ip(ip, sizeof ip)) return -1;
    if (ouvindo >= 0) { snprintf(end, n, "http://%s:%d", ip, PORTA); strcpy(codigo, pin); erros = 0; return 0; }
#ifdef TESTE
    if (getenv("LMKGTV_PIN")) { FILE *t = fopen(getenv("LMKGTV_PIN"), "w"); if (t) fclose(t); }
#endif
    uint32_t r = 0; FILE *f = fopen("/dev/urandom", "rb"); if (!f || fread(&r, 4, 1, f) != 1) r = (uint32_t)(agora() * 1e6) * 2654435761u; if (f) fclose(f); if (ajustes.celular && ajustes.pin[0]) COPIA(pin, ajustes.pin); else { snprintf(pin, sizeof pin, "%04u", r % 10000); COPIA(ajustes.pin, pin); if (ajustes.celular) ajustes_gravar(); } erros = 0;
#ifdef TESTE
    if (getenv("LMKGTV_PIN")) { FILE *t = fopen(getenv("LMKGTV_PIN"), "w"); if (t) { fputs(pin, t); fclose(t); } }
#endif
    int s = socket(AF_INET, SOCK_STREAM, 0), um = 1; struct timeval t = { 1, 0 }; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &um, sizeof um); setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t); struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(PORTA) }; a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 4)) { registro("pagina do celular: %s", strerror(errno)); close(s); return -1; }
    ouvindo = s; atomic_store(&no_ar, 1); if (fio_junto(&fiow, servir, NULL)) { atomic_store(&no_ar, 0); close(s); ouvindo = -1; return -1; } snprintf(end, n, "http://%s:%d", ip, PORTA); strcpy(codigo, pin); return 0;
}
void web_fechar(void) { if (ouvindo < 0 || ajustes.celular) return; atomic_store(&no_ar, 0); shutdown(ouvindo, SHUT_RDWR); pthread_join(fiow, NULL); close(ouvindo); ouvindo = -1; }
