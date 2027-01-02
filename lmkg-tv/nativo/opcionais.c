/* opcionais.c: funcoes que so um payload tem. As bibliotecas as chamam quando existem; num titulo, a resposta e sempre "nao ha". */
#include <stddef.h>
#include <stdint.h>
int __dladdr(const void *a, void *i) { (void)a; (void)i; return 0; }
void *__dlopen(const char *c, int m) { (void)c; (void)m; return NULL; }
void *__dlsym(void *h, const char *n) { (void)h; (void)n; return NULL; }
int __dlclose(void *h) { (void)h; return -1; }
char *__dlerror(void) { static char e[] = "nao ha modulos"; return e; }
int kernel_mprotect(int p, intptr_t e, size_t n, int m) { (void)p; (void)e; (void)n; (void)m; return -1; }
unsigned long long ZSTD_trace_decompress_begin(const void *d) { (void)d; return 0; }
void ZSTD_trace_decompress_end(unsigned long long c, const void *t) { (void)c; (void)t; }
/* As versoes da biblioteca do SDK destas funcoes usam a instrucao syscall, e o PS5 encerra um titulo que faz isso fora da libkernel. */
#include <errno.h>
#include <sys/types.h>
int sceKernelMmap(void *, size_t, int, int, int, int64_t, void **); int sceKernelMprotect(const void *, size_t, int);
void *mmap(void *a, size_t n, int p, int f, int d, off_t o) { void *r = NULL; if (sceKernelMmap(a, n, p, f, d, o, &r)) { errno = ENOMEM; return (void *)-1; } return r; }
int mprotect(const void *a, size_t n, int p) { if (!sceKernelMprotect(a, n, p)) return 0; errno = EACCES; return -1; }
int link(const char *a, const char *b) { (void)a; (void)b; errno = EPERM; return -1; }
int symlink(const char *a, const char *b) { (void)a; (void)b; errno = EPERM; return -1; }
ssize_t readlink(const char *a, char *b, size_t n) { (void)a; (void)b; (void)n; errno = EINVAL; return -1; }
int fstatfs(int d, void *b) { (void)d; (void)b; errno = ENOSYS; return -1; }
int syscall(int n, ...) { (void)n; errno = ENOSYS; return -1; }
/* O SDL abre o teclado e o teclado virtual do sistema; o aplicativo tem o seu. Sem eles, duas bibliotecas a menos para o titulo carregar. */
int sceKeyboardInit(void) { return -1; }
int sceKeyboardOpen(int a, int b, int c, void *d) { (void)a; (void)b; (void)c; (void)d; return -1; }
int sceKeyboardReadState(int a, void *b) { (void)a; (void)b; return -1; }
int sceKeyboardClose(int a) { (void)a; return 0; }
int sceImeDialogInit(const void *a, void *b) { (void)a; (void)b; return -1; }
int sceImeDialogGetResult(void *a) { (void)a; return -1; }
int sceImeDialogTerm(void) { return 0; }
int sceImeDialogGetStatus(void) { return 0; }
