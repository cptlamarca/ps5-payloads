/* endereco.c: getaddrinfo com limite de tempo. A da biblioteca do SDK chama o resolvedor do PS5 sem limite nenhum: se ele nao responde, quem
 * chamou fica preso para sempre, e o curl junto. Aqui o sistema tem 1,5 s de vantagem; depois tambem se pergunta a servidores publicos. */
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
void registro(const char *, ...); double agora(void); int fio(void *(*)(void *), void *);
#ifndef PORTA_DNS
#define PORTA_DNS 53
#endif
#define MAXIP 4
typedef struct { char nome[256]; uint32_t ip; int erro; atomic_int pronto, donos; } Pedido;
typedef struct { char nome[256]; uint32_t ip[MAXIP]; int n; double ate; } Guardado;
static Guardado gd[32]; static pthread_mutex_t mg = PTHREAD_MUTEX_INITIALIZER; static atomic_int presos;
#ifdef DNS_TESTE
static int sistema(const char *n, uint32_t *ip) { (void)ip; if (strstr(n, "preso")) sleep(1000); return -1; }
#else
int sceNetPoolCreate(const char *, int, int); int sceNetPoolDestroy(int); int sceNetResolverCreate(const char *, int, int); int sceNetResolverDestroy(int);
int sceNetResolverStartNtoa(int, const char *, void *, int, int, int);
static int sistema(const char *n, uint32_t *ip) {
    int p = sceNetPoolCreate("lmkg-dns", 16384, 0), r = p < 0 ? p : sceNetResolverCreate("lmkg-dns", p, 0), e = r; if (r >= 0) { e = sceNetResolverStartNtoa(r, n, ip, 2000000, 1, 0); sceNetResolverDestroy(r); }
    if (p >= 0) sceNetPoolDestroy(p);
    return e < 0 ? e : 0;
}
#endif
static void larga(Pedido *p) { if (atomic_fetch_sub(&p->donos, 1) == 1) free(p); }
static void *pergunta(void *x) { Pedido *p = x; uint32_t ip = 0; int e = sistema(p->nome, &ip); p->ip = ip; p->erro = e ? e : ip ? 0 : -1; atomic_store(&p->pronto, 1); atomic_fetch_sub(&presos, 1); larga(p); return NULL; }

static int montar_dns(const char *n, uint16_t id, uint8_t *d) {
    memset(d, 0, 12); d[0] = (uint8_t)(id >> 8); d[1] = (uint8_t)id; d[2] = 1; d[5] = 1; int o = 12;
    while (*n) { const char *f = strchr(n, '.'); size_t t = f ? (size_t)(f - n) : strlen(n); if (!t || t > 63 || o + (int)t + 6 > 300) return -1; d[o++] = (uint8_t)t; memcpy(d + o, n, t); o += (int)t; n += t; if (*n) n++; }
    d[o++] = 0; d[o++] = 0; d[o++] = 1; d[o++] = 0; d[o++] = 1; return o;
}
static int pula(const uint8_t *d, int n, int o) { while (o < n) { if (!d[o]) return o + 1; if ((d[o] & 0xc0) == 0xc0) return o + 2; o += d[o] + 1; } return n + 1; }
/* quantos enderecos vieram; -1: resposta que nao serve; -2: o nome nao existe */
static int ler_dns(const uint8_t *q, int nq, const uint8_t *d, int n, uint32_t *ip) {
    if (n < nq || memcmp(d, q, 2) || !(d[2] & 0x80)) return -1;
    for (int i = 12; i < nq; i++) if (tolower(d[i]) != tolower(q[i])) return -1;
    if ((d[3] & 15) == 3) return -2;
    if (d[3] & 15) return -1;
    int o = nq, k = 0; for (int a = d[6] << 8 | d[7]; a > 0 && o < n; a--) { o = pula(d, n, o); if (o + 10 > n) break; int t = d[o] << 8 | d[o + 1], z = d[o + 8] << 8 | d[o + 9]; o += 10; if (o + z > n) break; if (t == 1 && z == 4 && k < MAXIP) memcpy(&ip[k++], d + o, 4); o += z; }
    return k ? k : -2;
}
static int buscar(const char *nome, uint32_t *ip) {
#ifdef DNS_TESTE
    static const char *const sv[] = { "127.0.0.1" };
#else
    static const char *const sv[] = { "1.1.1.1", "8.8.8.8", "9.9.9.9" };
#endif
    const int ns = (int)(sizeof sv / sizeof *sv); double t0 = agora(), envio = 0; int n = 0, s = -1, nq = 0, inexiste = 0; uint8_t q[320], d[1500]; Pedido *p = NULL;
    if (atomic_load(&presos) < 6 && (p = calloc(1, sizeof *p))) { snprintf(p->nome, sizeof p->nome, "%s", nome); atomic_store(&p->donos, 2); atomic_fetch_add(&presos, 1); if (fio(pergunta, p)) { atomic_fetch_sub(&presos, 1); free(p); p = NULL; } }
    int sis = p != NULL, err = 0; while (agora() - t0 < 6) {
        if (sis && atomic_load(&p->pronto)) { sis = 0; if (!p->erro) { ip[0] = p->ip; n = 1; break; } err = p->erro; }
        if (sis && agora() - t0 < 1.5) { usleep(10000); continue; }
        if (s < 0) {
            struct timespec c; clock_gettime(CLOCK_REALTIME, &c); nq = montar_dns(nome, (uint16_t)((uint64_t)c.tv_nsec >> 4 ^ (uintptr_t)&c >> 5), q); if (nq < 0) break;
            registro("endereco: o PS5 %s (%x), perguntando a servidores publicos", sis ? "nao respondeu a tempo" : "nao achou", (unsigned)err); s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) { registro("endereco: socket, erro %d", errno); break; }
        }
        if (agora() - envio > 1) { envio = agora(); for (int i = 0; i < ns; i++) { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(PORTA_DNS); inet_pton(AF_INET, sv[i], &a.sin_addr); sendto(s, q, (size_t)nq, 0, (struct sockaddr *)&a, sizeof a); } }
        struct pollfd f = { s, POLLIN, 0 }; if (poll(&f, 1, 100) < 1) continue;
        struct sockaddr_in de; socklen_t z = sizeof de; ssize_t r = recvfrom(s, d, sizeof d, MSG_DONTWAIT, (struct sockaddr *)&de, &z); if (r < 1) continue;
        int certo = 0; for (int i = 0; i < ns; i++) { struct in_addr a; inet_pton(AF_INET, sv[i], &a); certo |= a.s_addr == de.sin_addr.s_addr && de.sin_port == htons(PORTA_DNS); } if (!certo) continue;
        int k = ler_dns(q, nq, d, (int)r, ip); if (k > 0) { n = k; break; } if (k == -2 && ++inexiste >= (ns + 1) / 2) break;
    }
    if (s >= 0) close(s);
    if (p) larga(p);
    if (n) { char t[20]; struct in_addr a = { ip[0] }; registro("endereco de %s: %s (%.0f ms%s)", nome, inet_ntop(AF_INET, &a, t, sizeof t), (agora() - t0) * 1000, s >= 0 ? ", servidor publico" : ""); } else registro("endereco de %s: nao achei (%.0f ms)", nome, (agora() - t0) * 1000);
    return n;
}
int __wrap_getaddrinfo(const char *nome, const char *serv, const struct addrinfo *h, struct addrinfo **res) {
    uint32_t ip[MAXIP] = { 0 }; int n = 1, porta = serv ? atoi(serv) : 0, tipo = h && h->ai_socktype ? h->ai_socktype : SOCK_STREAM; struct in_addr a; *res = NULL;
    if ((!nome && !serv) || porta < 0 || porta > 65535) return EAI_NONAME;
    if (h && h->ai_family != AF_UNSPEC && h->ai_family != AF_INET) return EAI_FAMILY;
    if (!nome) ip[0] = htonl(h && h->ai_flags & AI_PASSIVE ? INADDR_ANY : INADDR_LOOPBACK);
    else if (inet_pton(AF_INET, nome, &a) == 1) ip[0] = a.s_addr;
    else if (!strcasecmp(nome, "localhost")) ip[0] = htonl(INADDR_LOOPBACK);
    else if ((h && h->ai_flags & AI_NUMERICHOST) || !*nome || strchr(nome, ':') || strlen(nome) > 250) return EAI_NONAME;
    else {
        n = 0; double t = agora(); pthread_mutex_lock(&mg); for (int i = 0; i < 32; i++) if (gd[i].n && gd[i].ate > t && !strcasecmp(gd[i].nome, nome)) { n = gd[i].n; memcpy(ip, gd[i].ip, sizeof ip); break; } pthread_mutex_unlock(&mg);
        if (!n) { n = buscar(nome, ip); if (!n) return EAI_NONAME; pthread_mutex_lock(&mg); int v = 0; for (int i = 0; i < 32; i++) { if (!strcasecmp(gd[i].nome, nome)) { v = i; break; } if (gd[i].ate < gd[v].ate) v = i; } snprintf(gd[v].nome, sizeof gd[v].nome, "%s", nome); memcpy(gd[v].ip, ip, sizeof ip); gd[v].n = n; gd[v].ate = agora() + 600; pthread_mutex_unlock(&mg); }
    }
    for (int i = n - 1; i >= 0; i--) {   /* soltos pela freeaddrinfo da biblioteca: dois blocos por endereco */
        struct addrinfo *r = calloc(1, sizeof *r); struct sockaddr_in *s = calloc(1, sizeof *s); if (!r || !s) { free(r); free(s); if (*res) break; return EAI_MEMORY; }
        s->sin_family = AF_INET; s->sin_port = htons((uint16_t)porta); s->sin_addr.s_addr = ip[i]; r->ai_family = AF_INET; r->ai_socktype = tipo; r->ai_protocol = h && h->ai_protocol ? h->ai_protocol : tipo == SOCK_DGRAM ? IPPROTO_UDP : IPPROTO_TCP; r->ai_addrlen = sizeof *s; r->ai_addr = (struct sockaddr *)s; r->ai_next = *res; *res = r;
    }
    return 0;
}
