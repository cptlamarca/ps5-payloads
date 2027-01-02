/* memoria.c: o malloc do aplicativo nativo. A biblioteca do sistema da pouca memoria a um titulo; aqui as listas, o video e as capas usam
 * memoria direta, repartida pelo dlmalloc (dominio publico). Um ponteiro que veio da biblioteca do sistema (strdup, asprintf) volta para ela. */
#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
char memoria_txt[200] = "nenhum pedido";
#ifdef MEMORIA_TESTE
#include <sys/mman.h>
static int reservar(void **p, size_t n) { *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); return *p == MAP_FAILED; }
#else
#include <stdio.h>
int sceKernelAllocateDirectMemory(int64_t, int64_t, size_t, size_t, int, int64_t *);
int sceKernelAllocateMainDirectMemory(size_t, size_t, int, int64_t *);
int sceKernelReleaseDirectMemory(int64_t, size_t);
int sceKernelMapDirectMemory(void **, size_t, int, int, int64_t, size_t);
size_t sceKernelGetDirectMemorySize(void);
/* 12: memoria comum da CPU. O lugar: onde o sistema quiser ou de 0x10_0000_0000 em diante. Protecao 0x33: CPU e GPU, como o SDL pede */
static int reservar(void **p, size_t n) {
    static const uintptr_t onde[] = { 0x1000000000ull, 0, 0x2000000000ull, 0x400000000ull }; static const int prot[] = { 3, 0x33 }, tipo[] = { 12, 0, 11 }; int a = 0, m = 0;
    for (int k = 0; k < 6; k++) {
        int64_t f = 0; a = k < 3 ? sceKernelAllocateDirectMemory(0, (int64_t)sceKernelGetDirectMemorySize(), n, 2 << 20, tipo[k], &f) : sceKernelAllocateMainDirectMemory(n, 2 << 20, tipo[k - 3], &f); if (a) continue;
        for (int i = 0; i < 4; i++) for (int j = 0; j < 2; j++) { *p = (void *)onde[i]; m = sceKernelMapDirectMemory(p, n, prot[j], 0, f, 2 << 20); if (!m && *p) { snprintf(memoria_txt, sizeof memoria_txt, "%zu MB em %p (forma %d, lugar %d, protecao %x), de %zu MB", n >> 20, *p, k, i, prot[j], sceKernelGetDirectMemorySize() >> 20); return 0; } }
        sceKernelReleaseDirectMemory(f, n);
    }
    snprintf(memoria_txt, sizeof memoria_txt, "nada: reservar %x, mapear %x, de %zu MB", (unsigned)a, (unsigned)m, sceKernelGetDirectMemorySize() >> 20); return -1;
}
#endif
void *create_mspace_with_base(void *, size_t, int); void *mspace_malloc(void *, size_t); void *mspace_realloc(void *, void *, size_t); void *mspace_memalign(void *, size_t, size_t); void mspace_free(void *, void *);
void *__real_malloc(size_t); void *__real_realloc(void *, size_t); void __real_free(void *); int __real_posix_memalign(void **, size_t, size_t);
static void *ms; static uint8_t *ini, *fim; static pthread_once_t uma = PTHREAD_ONCE_INIT; static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER; int memoria_mb;
#include <fcntl.h>
#include <unistd.h>
static void abrir(void) {
#ifndef MEMORIA_TESTE
    /* a abertura anterior caiu antes de chegar a tela: desta vez, so a memoria da biblioteca do sistema */
    if (!access("/data/lmkg-tv/abrindo", F_OK) || !access("/app0/dados/abrindo", F_OK)) { snprintf(memoria_txt, sizeof memoria_txt, "modo seguro, a abertura anterior caiu"); return; }
    { int f = open("/data/lmkg-tv/abrindo", O_WRONLY | O_CREAT, 0666); if (f >= 0) close(f); } /* antes de mexer na memoria: assim uma queda aqui tambem conta */
    /* o video precisa de 64 MB depois: ficam guardados enquanto a nossa parte e pedida */
    int64_t v = 0; size_t vn = 128 << 20; int tem = !sceKernelAllocateMainDirectMemory(vn, 0x20000, 3, &v);
#endif
    for (size_t n = (size_t)1024 << 20; n >= (size_t)128 << 20; n /= 2) { void *p; if (reservar(&p, n)) continue; ini = p; fim = ini + n; ms = create_mspace_with_base(p, n, 0); memoria_mb = (int)(n >> 20); break; }
#ifndef MEMORIA_TESTE
    if (tem) sceKernelReleaseDirectMemory(v, vn);
#endif
}
static int meu(const void *p) { return (const uint8_t *)p >= ini && (const uint8_t *)p < fim; }
#define COM(x) do { pthread_mutex_lock(&mx); x; pthread_mutex_unlock(&mx); } while (0)
void *__wrap_malloc(size_t n) { void *p = NULL; pthread_once(&uma, abrir); if (ms) COM(p = mspace_malloc(ms, n ? n : 1)); return p ? p : __real_malloc(n); }
void __wrap_free(void *p) { if (!p) return; int e = errno; if (meu(p)) COM(mspace_free(ms, p)); else __real_free(p); errno = e; }
void *__wrap_calloc(size_t a, size_t b) { if (b && a > SIZE_MAX / b) { errno = ENOMEM; return NULL; } void *p = __wrap_malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void *__wrap_realloc(void *p, size_t n) { void *q = NULL; if (!p) return __wrap_malloc(n); if (!n) { __wrap_free(p); return NULL; } if (!meu(p)) return __real_realloc(p, n); COM(q = mspace_realloc(ms, p, n)); if (!q) errno = ENOMEM; return q; }
int __wrap_posix_memalign(void **d, size_t a, size_t n) { void *p = NULL; pthread_once(&uma, abrir); if (a < sizeof(void *) || (a & (a - 1))) return EINVAL; if (ms) COM(p = mspace_memalign(ms, a, n ? n : 1)); if (!p) return __real_posix_memalign(d, a, n); *d = p; return 0; }
void *__wrap_aligned_alloc(size_t a, size_t n) { void *p = NULL; return __wrap_posix_memalign(&p, a < sizeof(void *) ? sizeof(void *) : a, n) ? NULL : p; }
