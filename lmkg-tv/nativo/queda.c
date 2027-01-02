/* queda.c: se o aplicativo cair, o registro diz onde. Com o eboot da mesma versao, os enderecos viram nomes de funcoes. */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
extern char _start[]; static char arq[600]; static volatile sig_atomic_t ja;
static char *hex(char *o, uint64_t v) { *o++ = '0'; *o++ = 'x'; int n = 60; while (n && !(v >> n & 15)) n -= 4; for (; n >= 0; n -= 4) *o++ = "0123456789abcdef"[v >> n & 15]; return o; }
static char *por(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
#define CODIGO 0x1d00000u
static char *onde(char *o, const void *u, const void *aqui) {
    const uintptr_t b = (uintptr_t)_start - 0x120; o = por(o, "\ncontexto:"); const uint64_t *c = u; for (int k = 0; k < 48; k++) { *o++ = ' '; o = hex(o, c[k] - b < CODIGO ? c[k] - b : c[k]); if (c[k] - b < CODIGO) *o++ = '*'; }
    o = por(o, "\npilha:"); uint64_t sp = 0; for (int k = 0; k < 48; k++) if (c[k] - (uintptr_t)aqui < 1 << 20 && c[k] > (uintptr_t)aqui && !(c[k] & 7) && c[k] > (uintptr_t)(c + 200) && (!sp || c[k] < sp)) sp = c[k];
    const uint64_t *p = sp ? (const uint64_t *)sp : c; const int lim = (int)((0x4000 - ((uintptr_t)p & 0x3fff)) / 8); /* so ate o fim da pagina: depois dela a pilha pode ter acabado */
    for (int k = 0, n = 0; k < lim && n < 60; k++) if (p[k] - b < CODIGO) { *o++ = ' '; o = hex(o, p[k] - b); n++; }
    *o++ = '\n'; return o;
}
static void grava(const char *t, const char *o) { int f = open(arq, O_WRONLY | O_APPEND | O_CREAT, 0666); if (f >= 0) { ssize_t w = write(f, t, (size_t)(o - t)); (void)w; close(f); } }
static void caiu(int s, siginfo_t *i, void *u) {
    if (ja) _exit(1);
    ja = 1; static char t[6000]; char *o = por(t, "\nCAIU sinal "); o = hex(o, (unsigned)s); o = por(o, " endereco "); o = hex(o, (uintptr_t)i->si_addr); o = por(o, " base "); o = hex(o, (uintptr_t)_start - 0x120);
    o = onde(o, u, &s); grava(t, o); signal(s, SIG_DFL); raise(s);
}
/* o vigia manda este sinal a um fio parado: ele anota onde esta e continua */
static void parado(int s, siginfo_t *i, void *u) { (void)i; int e = errno; static char t[6000]; char *o = por(t, "PARADO aqui:"); o = onde(o, u, &s); grava(t, o); errno = e; }
int queda_onde(pthread_t t) { return pthread_kill(t, SIGUSR1); }
void queda_vigiar(const char *a) { strncpy(arq, a, sizeof arq - 1); struct sigaction s; memset(&s, 0, sizeof s); s.sa_sigaction = caiu; s.sa_flags = SA_SIGINFO; static const int q[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGSYS, SIGTRAP }; for (unsigned k = 0; k < sizeof q / sizeof *q; k++) sigaction(q[k], &s, NULL); s.sa_sigaction = parado; s.sa_flags = SA_SIGINFO | SA_RESTART; sigaction(SIGUSR1, &s, NULL); }
