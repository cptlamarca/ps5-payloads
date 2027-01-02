/* rede.c: o PS5 nega a um aplicativo nativo alguns recursos que o curl e o FFmpeg supoem ter. Cada um tem aqui um caminho alternativo; o
 * primeiro uso de cada alternativa vai para o registro. */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
void registro(const char *, ...);
int __real_pipe(int[2]); int __real_fcntl(int, int, ...); int __real_socket(int, int, int); int __real_socketpair(int, int, int, int[2]);
#ifndef SO_NBIO
#define SO_NBIO 0x1200
#endif
static void dizer(int *ja, const char *f, int e) { if (!__atomic_exchange_n(ja, 1, __ATOMIC_RELAXED)) registro("rede: %s (erro %d), usando a alternativa", f, e); }
int __wrap_fcntl(int d, int c, ...) {
    static int a, b; va_list v; va_start(v, c); long x = va_arg(v, long); va_end(v); int r = __real_fcntl(d, c, x); if (r != -1) return r;
    if (c == F_SETFD) { dizer(&a, "fcntl F_SETFD negado", errno); return 0; }        /* so importa a quem abre outros programas */
    if (c == F_GETFD) return 0;
    if (c == F_GETFL) { dizer(&b, "fcntl F_GETFL negado", errno); return O_RDWR; }
    if (c == F_SETFL) { int n = (x & O_NONBLOCK) != 0; static int k; dizer(&k, "fcntl F_SETFL negado", errno); if (!setsockopt(d, SOL_SOCKET, SO_NBIO, &n, sizeof n)) return 0; errno = EINVAL; }
    return -1;
}
int __wrap_socket(int d, int t, int p) {
    int r = __real_socket(d, t, p), e = errno; static int a; if (r >= 0 || !(t & (SOCK_CLOEXEC | SOCK_NONBLOCK))) return r;
    r = __real_socket(d, t & ~(SOCK_CLOEXEC | SOCK_NONBLOCK), p); if (r < 0) return r;
    dizer(&a, "socket com CLOEXEC/NONBLOCK negado", e); if (t & SOCK_NONBLOCK) __wrap_fcntl(r, F_SETFL, (long)(O_RDWR | O_NONBLOCK)); return r;
}
/* duas pontas ligadas por 127.0.0.1 */
static int par_tcp(int f[2]) {
    int s = __wrap_socket(AF_INET, SOCK_STREAM, 0), c = -1, a = -1; struct sockaddr_in e, q; socklen_t n = sizeof e; memset(&e, 0, sizeof e); e.sin_family = AF_INET; e.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (s >= 0 && !bind(s, (struct sockaddr *)&e, sizeof e) && !listen(s, 1) && !getsockname(s, (struct sockaddr *)&e, &n) && (c = __wrap_socket(AF_INET, SOCK_STREAM, 0)) >= 0 && !connect(c, (struct sockaddr *)&e, sizeof e)) {
        struct sockaddr_in eu; socklen_t m = sizeof eu; getsockname(c, (struct sockaddr *)&eu, &m); n = sizeof q; a = accept(s, (struct sockaddr *)&q, &n); if (a >= 0 && q.sin_port != eu.sin_port) { close(a); a = -1; }
    }
    int err = errno; if (s >= 0) close(s);
    if (a < 0) { if (c >= 0) close(c); errno = err ? err : EIO; return -1; }
    f[0] = a; f[1] = c; return 0;
}
int __wrap_socketpair(int d, int t, int p, int f[2]) { static int a; if (!__real_socketpair(d, t & ~(SOCK_CLOEXEC | SOCK_NONBLOCK), p, f)) goto ok; dizer(&a, "socketpair negado", errno); if (par_tcp(f)) return -1; ok: if (t & SOCK_NONBLOCK) for (int i = 0; i < 2; i++) __wrap_fcntl(f[i], F_SETFL, (long)(O_RDWR | O_NONBLOCK)); return 0; }
int __wrap_pipe(int f[2]) { static int a, b; if (!__real_pipe(f)) return 0; dizer(&a, "pipe negado", errno); if (!__real_socketpair(AF_UNIX, SOCK_STREAM, 0, f)) return 0; dizer(&b, "socketpair negado", errno); return par_tcp(f); }
int __wrap_pipe2(int f[2], int m) { if (__wrap_pipe(f)) return -1; if (m & O_NONBLOCK) for (int i = 0; i < 2; i++) if (__wrap_fcntl(f[i], F_SETFL, (long)(O_RDWR | O_NONBLOCK))) { int e = errno; close(f[0]); close(f[1]); errno = e; return -1; } return 0; }
#ifndef MEMORIA_TESTE
int sceNetInit(void);
void rede_preparar(void) {
    int ni = sceNetInit(); registro("teste: sceNetInit %x", (unsigned)ni);
    int f[2], p = __real_pipe(f), e = errno; if (!p) { int q = __real_fcntl(f[0], F_SETFD, (long)FD_CLOEXEC), eq = errno; registro("teste: pipe ok, F_SETFD %d/%d", q, q ? eq : 0); close(f[0]); close(f[1]); } else registro("teste: pipe %d/%d", p, e);
    int s = __real_socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0), es = errno; registro("teste: socket CLOEXEC %s/%d", s >= 0 ? "ok" : "negado", s >= 0 ? 0 : es); if (s >= 0) close(s);
}
#endif
