/* ps5.c: as bibliotecas (FFmpeg, curl) criam fios sem dizer a pilha, e a do PS5 e pequena demais para decodificar video */
#if defined(__PROSPERO__)
#include <pthread.h>
#include <stddef.h>
void registro(const char *, ...);
int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *x) {
    if (a) return __real_pthread_create(t, a, f, x);
    int r = 0; static int ja;
    for (size_t n = 1 << 20; n >= 128 << 10; n /= 2) { pthread_attr_t b; pthread_attr_init(&b); pthread_attr_setstacksize(&b, n); r = __real_pthread_create(t, &b, f, x); pthread_attr_destroy(&b); if (!r) return 0; if (!ja++) registro("fio com %zu KB de pilha recusado (erro %d)", n >> 10, r); }
    return __real_pthread_create(t, NULL, f, x);
}
#else
typedef int vazio_no_pc;
#endif
