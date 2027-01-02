#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "tv.h"
struct Bloco { Bloco *antes; size_t n, uso; _Alignas(16) char d[]; };
void *arena(Arena *a, size_t n) {
    n = (n + 15) & ~(size_t)15;
    if (!a->b || a->b->n - a->b->uso < n) {
        size_t t = n > 32768 ? n : a->b ? 262144 : 32768; Bloco *b = malloc(sizeof *b + t); if (!b) { registro("sem memoria (%zu)", t); abort(); }
        b->n = t; b->uso = 0; b->antes = a->b; a->b = b; a->uso += t;
    }
    void *p = a->b->d + a->b->uso; a->b->uso += n; memset(p, 0, n); return p;
}
char *arena_txt(Arena *a, const char *s, size_t n) { char *d = arena(a, n + 1); memcpy(d, s, n); return d; }
void arena_solta(Arena *a) { while (a->b) { Bloco *b = a->b->antes; free(a->b); a->b = b; } a->uso = 0; }

char pasta_dados[512], pasta_app[512];
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER; static FILE *arq; static char seg[64][160]; static int nseg;
void segredo(const char *s) {
    if (strlen(s) < 3) return;
    pthread_mutex_lock(&mx); int i = 0; while (i < nseg && strcmp(seg[i], s)) i++;
    if (i == nseg && nseg < 64) snprintf(seg[nseg++], sizeof seg[0], "%s", s);
    pthread_mutex_unlock(&mx);
}
void registro(const char *f, ...) {
    char t[1500]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a);
    pthread_mutex_lock(&mx);
    for (int i = 0; i < nseg; i++) { size_t n = strlen(seg[i]); for (char *p = t; (p = strstr(p, seg[i])); p += 3) { memmove(p + 3, p + n, strlen(p + n) + 1); memcpy(p, "***", 3); } }
    t[strcspn(t, "\n")] = 0; time_t h = time(NULL); struct tm m; localtime_r(&h, &m);
    if (arq) { fprintf(arq, "%02d:%02d:%02d %s\n", m.tm_hour, m.tm_min, m.tm_sec, t); fflush(arq); }
    pthread_mutex_unlock(&mx);
}
static int serve(const char *c) { char t[600]; mkdir(c, 0777); snprintf(t, sizeof t, "%s/.teste", c); int f = open(t, O_WRONLY | O_CREAT, 0666); if (f < 0) return 0; close(f); unlink(t); return 1; }
void pastas(const char *argv0) {
    const char *e = getenv("LMKGTV_DADOS"), *b = argv0 ? strrchr(argv0, '/') : NULL; struct stat s; char t[600];
    if (b && argv0[0] == '/') snprintf(pasta_app, sizeof pasta_app, "%.*s", (int)(b - argv0), argv0); else COPIA(pasta_app, ".");
    static const char *const onde[] = { "/app0", "/data/homebrew/LmkgTV" }; for (int i = 0; i < 3; i++) { snprintf(t, sizeof t, "%s/assets/icones.bin", pasta_app); if (!stat(t, &s) || i == 2) break; COPIA(pasta_app, onde[i]); }
    if ((e = getenv("LMKGTV_APP"))) COPIA(pasta_app, e);
    e = getenv("LMKGTV_DADOS"); COPIA(pasta_dados, e ? e : "/data/lmkg-tv");
    if (!serve(pasta_dados)) { snprintf(pasta_dados, sizeof pasta_dados, "%.480s/dados", pasta_app); if (!serve(pasta_dados)) { COPIA(pasta_dados, "/download0/lmkg-tv"); serve(pasta_dados); } }
    snprintf(t, sizeof t, "%s/cache", pasta_dados); mkdir(t, 0777);
    char v[600]; snprintf(t, sizeof t, "%s/registro.txt", pasta_dados); snprintf(v, sizeof v, "%s/registro-anterior.txt", pasta_dados); rename(t, v); arq = fopen(t, "w");
#ifdef NATIVO
    extern char memoria_txt[]; registro("nativo, memoria: %s", memoria_txt); extern void rede_preparar(void), queda_vigiar(const char *); queda_vigiar(t); { char m[600]; snprintf(m, sizeof m, "%s/abrindo", pasta_dados); FILE *f = fopen(m, "w"); if (f) fclose(f); } rede_preparar();
#endif
    registro("Lmkg TV " VERSAO ", dados em %s, aplicativo em %s", pasta_dados, pasta_app);
}
char *ler_arquivo(const char *c, size_t *n) {
    FILE *f = fopen(c, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long t = ftell(f); rewind(f); char *d = t >= 0 ? malloc((size_t)t + 1) : NULL;
    if (d && fread(d, 1, (size_t)t, f) != (size_t)t) { free(d); d = NULL; }
    fclose(f); if (d) { d[t] = 0; if (n) *n = (size_t)t; } return d;
}
int gravar_arquivo(const char *c, const void *d, size_t n) {
    char t[700]; snprintf(t, sizeof t, "%s.novo", c); FILE *f = fopen(t, "wb"); if (!f) { registro("nao gravei %s: %s", c, strerror(errno)); return -1; }
    int ruim = fwrite(d, 1, n, f) != n; ruim |= fclose(f) != 0; if (!ruim && !rename(t, c)) return 0;
    unlink(t); registro("nao gravei %s: %s", c, strerror(errno)); return -1;
}
uint64_t resumo(const char *s, uint64_t h) { if (!h) h = 0xcbf29ce484222325ull; while (*s) h = (h ^ (uint8_t)*s++) * 0x100000001b3ull; return h; }
double agora(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
int fio_junto(pthread_t *t, void *(*f)(void *), void *x) { pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 1 << 20); int r = pthread_create(t, &a, f, x); pthread_attr_destroy(&a); return r; }
int fio(void *(*f)(void *), void *x) { pthread_t t; int r = fio_junto(&t, f, x); if (!r) pthread_detach(t); return r; }
char *sem_caso(const char *s, char *d, size_t n) {
    static const char lat[] = "aaaaaaaceeeeiiiidnooooo*ouuuuyts"; size_t o = 0;
    while (*s && o + 1 < n) {
        uint8_t c = (uint8_t)*s++;
        if ((c == 0xd0 || c == 0xd1) && (uint8_t)*s >= 0x80 && o + 2 < n) { unsigned u = (c & 0x1fu) << 6 | ((uint8_t)*s++ & 0x3f); if (u >= 0x410 && u < 0x430) u += 32; if (u == 0x401 || u == 0x451) u = 0x435; d[o++] = (char)(0xc0 | u >> 6); d[o++] = (char)(0x80 | (u & 63)); }   /* russo */
        else if (c == 0xc3 && (uint8_t)*s >= 0x80) { uint8_t k = (uint8_t)*s++ & 0x1f; d[o++] = lat[k]; }
        else d[o++] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    d[o] = 0; return d;
}
