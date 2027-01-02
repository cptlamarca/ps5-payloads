/* instalador.c: poe o Lmkg TV em /data/homebrew/PPSA97801 com as permissoes certas (uma copia por FTP tira a de execucao do eboot.bin). */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>
#ifndef RAIZ
#define RAIZ ""
#endif
#define DEST RAIZ "/data/homebrew/PPSA97801"
__asm__(".section .rodata\n.balign 16\n.globl pacote\npacote: .incbin \"" PACOTE "\"\n.globl pacote_fim\npacote_fim: .byte 0\n.previous\n");
extern const uint8_t pacote[], pacote_fim[];
typedef struct { char unused[45]; char message[3075]; } Notify;
#ifdef TESTE
static int sceKernelSendNotificationRequest(int a, Notify *n, size_t t, int b) { (void)a; (void)t; (void)b; return printf("AVISO %s\n", n->message); }
#else
int sceKernelSendNotificationRequest(int, Notify *, size_t, int);
#endif
static FILE *rel;
static void linha(const char *f, ...) { if (!rel) return; va_list a; va_start(a, f); vfprintf(rel, f, a); va_end(a); fputc('\n', rel); fflush(rel); }
static int fim(int r, const char *t) { static Notify n; linha("%s", t); snprintf(n.message, sizeof n.message, "Lmkg TV: %s", t); sceKernelSendNotificationRequest(0, &n, sizeof n, 0); if (rel) fclose(rel); return r; }
static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
int main(void) {
    struct stat s; static uint8_t b[1 << 18]; char c[600], n[620], e[300]; rel = fopen(RAIZ "/data/lmkg-tv-instalador.txt", "w");
    if (!stat(DEST "/eboot.bin", &s)) linha("antes: eboot.bin %lld bytes, permissao %o", (long long)s.st_size, (unsigned)s.st_mode & 0777); else linha("antes: nao havia eboot.bin");
    mkdir(RAIZ "/data/homebrew", 0777); static const char *const p[] = { DEST, DEST "/sce_sys", DEST "/sce_module", DEST "/assets" };
    for (int i = 0; i < 4; i++) { if (mkdir(p[i], 0777) && errno != EEXIST) { snprintf(e, sizeof e, "nao criei a pasta %s: %s", p[i], strerror(errno)); return fim(1, e); } chmod(p[i], 0777); }
    /* cada arquivo: tamanho do nome, permissao, tamanho, comprimido, crc, nome, dados */
    for (const uint8_t *q = pacote; q < pacote_fim;) {
        uint32_t tn = u32(q), modo = u32(q + 4), t = u32(q + 8), tc = u32(q + 12), crc = u32(q + 16), k = 0; q += 20; snprintf(c, sizeof c, DEST "/%.*s", (int)tn, (const char *)q); q += tn; snprintf(n, sizeof n, "%s.novo", c);
        int f = open(n, O_WRONLY | O_CREAT | O_TRUNC, 0666), r = f < 0 ? -1 : Z_OK; z_stream z; memset(&z, 0, sizeof z); uLong v = crc32(0, NULL, 0); if (f >= 0) { inflateInit(&z); z.next_in = (Bytef *)(uintptr_t)q; z.avail_in = tc; }
        while (f >= 0 && r == Z_OK) { z.next_out = b; z.avail_out = sizeof b; r = inflate(&z, Z_NO_FLUSH); size_t m = sizeof b - z.avail_out; v = crc32(v, b, (uInt)m); k += (uint32_t)m; for (size_t o = 0; o < m;) { ssize_t w = write(f, b + o, m - o); if (w <= 0) { r = Z_ERRNO; break; } o += (size_t)w; } }
        int erro = errno; if (f >= 0) { inflateEnd(&z); if (fsync(f) && r == Z_STREAM_END) { r = Z_ERRNO; erro = errno; } if (close(f) && r == Z_STREAM_END) { r = Z_ERRNO; erro = errno; } }
        if (r != Z_STREAM_END || k != t || v != crc || chmod(n, modo) || rename(n, c)) { unlink(n); snprintf(e, sizeof e, "falhou em %s: %s", c, r == Z_STREAM_END ? "nao consegui trocar o arquivo; feche o Lmkg TV" : strerror(erro)); return fim(1, e); }
        stat(c, &s); linha("%s: %lld bytes, permissao %o", c, (long long)s.st_size, (unsigned)s.st_mode & 0777); q += tc;
    }
    return fim(0, "instalado. Carregue o ShadowMountPlus e abra o Lmkg TV.");
}
