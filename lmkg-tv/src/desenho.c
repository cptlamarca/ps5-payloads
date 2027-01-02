/* desenho.c: tudo pela CPU em 1920x1080: formas, textos com cache, icones e as imagens das capas */
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <math.h>
#include <pthread.h>
#include <unistd.h>
#include "qrcodegen.h"
#include "tv.h"
SDL_Surface *tela; Caixa corte = { 0, 0, 1920, 1080 }; static TTF_Font *fonte[NF], *reserva[NF]; static uint8_t *icones;
#define PX(x, y) ((uint32_t *)(void *)((uint8_t *)tela->pixels + (y) * tela->pitch) + (x))
static inline void ponto(uint32_t *p, uint32_t c, unsigned a) { if (a >= 255) { *p = c | 0xff000000u; return; } uint32_t d = *p, i = 256 - a; a += a >> 7; i = 256 - a; *p = 0xff000000u | ((((c & 0xff00ff) * a + (d & 0xff00ff) * i) >> 8) & 0xff00ff) | ((((c & 0xff00) * a + (d & 0xff00) * i) >> 8) & 0xff00); }
static float lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static int maxi(int a, int b) { return a > b ? a : b; } static int mini(int a, int b) { return a < b ? a : b; }
static float dist(float x, float y, Caixa c, float r) { float dx = fabsf(x - (float)c.x - (float)c.w / 2) - (float)c.w / 2 + r, dy = fabsf(y - (float)c.y - (float)c.h / 2) - (float)c.h / 2 + r; return (dx > 0 && dy > 0 ? sqrtf(dx * dx + dy * dy) : dx > dy ? dx : dy) - r; }
void caixa(int x, int y, int w, int h, int r, uint32_t cor, int alfa) {
    Caixa c = { x, y, w, h }; if (r * 2 > h) r = h / 2; if (r * 2 > w) r = w / 2; int x0 = maxi(x, corte.x), x1 = mini(x + w, corte.x + corte.w), y0 = maxi(y, corte.y), y1 = mini(y + h, corte.y + corte.h);
    for (int j = y0; j < y1; j++) { uint32_t *l = PX(0, j); int canto = j < y + r || j >= y + h - r; for (int i = x0; i < x1; i++) { if (canto && (i < x + r || i >= x + w - r)) { float d = dist((float)i + .5f, (float)j + .5f, c, (float)r); if (d < .5f) ponto(&l[i], cor, (unsigned)((float)alfa * lim(.5f - d, 0, 1))); } else if (alfa >= 255) l[i] = cor; else ponto(&l[i], cor, (unsigned)alfa); } }
}
void contorno(Caixa c, int r, int g, uint32_t cor, int alfa) {
    Caixa f = { c.x - g, c.y - g, c.w + 2 * g, c.h + 2 * g }; int b = g + r;
    for (int j = maxi(f.y, corte.y); j < mini(f.y + f.h, corte.y + corte.h); j++) for (int i = maxi(f.x, corte.x); i < mini(f.x + f.w, corte.x + corte.w); i++) { if (i == f.x + b && j >= f.y + b && j < f.y + f.h - b) i = f.x + f.w - b; if (i == f.x + b && j >= f.y + g + 1 && j < f.y + f.h - g - 1) i = f.x + f.w - b; float d = dist((float)i + .5f, (float)j + .5f, c, (float)r); float a = lim(d + .5f, 0, 1) * lim((float)g - d + .5f, 0, 1); if (a > 0) ponto(PX(i, j), cor, (unsigned)((float)alfa * a)); }
}
void brilho(Caixa c, int r, uint32_t cor) {
    const int g = 26; for (int j = maxi(c.y - g, corte.y); j < mini(c.y + c.h + g, corte.y + corte.h); j++) for (int i = maxi(c.x - g, corte.x); i < mini(c.x + c.w + g, corte.x + corte.w); i++) { if (j > c.y + 2 && j < c.y + c.h - 2 && i == c.x + 2) i = c.x + c.w - 2; float d = dist((float)i + .5f, (float)j + .5f, c, (float)r); if (d > 0 && d < g) { float a = 1 - d / g; ponto(PX(i, j), cor, (unsigned)(150 * a * a)); } }
}
void degrade(int y, int h, int de, int ate) { for (int j = maxi(0, y); j < mini(1080, y + h); j++) { unsigned a = (unsigned)(de + (ate - de) * (j - y) / h); uint32_t *l = PX(0, j); for (int i = 0; i < 1920; i++) ponto(&l[i], COR(8, 6, 12), a); } }
void icone(int i, int x, int y, uint32_t cor, int alfa) { if (!icones) return; const uint8_t *m = icones + i * 2304; for (int b = 0; b < 48; b++) for (int a = 0; a < 48; a++) { unsigned v = m[b * 48 + a]; int X = x + a, Y = y + b; if (v && X >= corte.x && X < corte.x + corte.w && Y >= corte.y && Y < corte.y + corte.h) ponto(PX(X, Y), cor, v * (unsigned)alfa / 255); } }

/* ======================================= textos */
typedef struct { uint64_t k; uint8_t *m; int w, h, av; unsigned uso; } Txt;
#define NTXT 2048
static Txt cache[NTXT]; static unsigned vez;
static unsigned um(const char **s) { const uint8_t *p = (const uint8_t *)*s; unsigned c = *p++; if (c >= 0xc0) { int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : 1; c &= 0x3fu >> n; while (n-- && (*p & 0xc0) == 0x80) c = c << 6 | (*p++ & 0x3f); } else if (c >= 0x80) c = 0xfffd; *s = (const char *)p; return c; }
static Txt *pegar(int f, const char *s) {
    uint64_t k = resumo(s, 0xcbf29ce484222325ull + (uint64_t)f * 1099511628211ull); unsigned h = (unsigned)(k >> 7) % NTXT, pior = h; if (!k) k = 1;
    for (unsigned i = 0; i < 8; i++) { Txt *t = &cache[(h + i) % NTXT]; if (t->k == k) { t->uso = ++vez; return t; } if (t->uso < cache[pior].uso) pior = (h + i) % NTXT; }
    Txt *t = &cache[pior]; free(t->m); memset(t, 0, sizeof *t); t->k = k; t->uso = ++vez; t->h = TTF_FontHeight(fonte[f]);
    /* letras que a Inter nao tem vem da outra fonte; o que nenhuma tem (emojis) some */
    char b[1200]; size_t o = 0; int outra = 0; const char *p = s;
    while (*p && o < sizeof b - 5) { const char *q = p; unsigned c = um(&p); int a = TTF_GlyphIsProvided32(fonte[f], c) || c == ' '; if (!a) { if (c == 0xfffd || c < 32 || !TTF_GlyphIsProvided32(reserva[f], c)) continue; outra = 1; } memcpy(b + o, q, (size_t)(p - q)); o += (size_t)(p - q); }
    b[o] = 0; if (!o) return t;
    SDL_Surface *r = TTF_RenderUTF8_Blended(outra ? reserva[f] : fonte[f], b, (SDL_Color){ 255, 255, 255, 255 }); if (!r) return t;
    t->w = t->av = r->w; t->h = r->h; t->m = malloc((size_t)(r->w * r->h)); SDL_LockSurface(r); for (int y = 0; y < r->h; y++) { const uint32_t *l = (const uint32_t *)(const void *)((uint8_t *)r->pixels + y * r->pitch); for (int x = 0; x < r->w; x++) t->m[y * r->w + x] = (uint8_t)(l[x] >> 24); } SDL_UnlockSurface(r); SDL_FreeSurface(r); return t;
}
int largura(int f, const char *s) { s = T_montado(s); return *s ? pegar(f, s)->w : 0; }
int altura(int f) { return TTF_FontHeight(fonte[f]); }
static int pinta(int f, int x, int y, uint32_t cor, const char *s) {
    if (!*s) return 0;
    const Txt *t = pegar(f, s); if (!t->m) return 0;
    int x0 = maxi(x, corte.x), x1 = mini(x + t->w, corte.x + corte.w); for (int j = maxi(y, corte.y); j < mini(y + t->h, corte.y + corte.h); j++) { uint32_t *l = PX(0, j); const uint8_t *m = t->m + (j - y) * t->w - x; for (int i = x0; i < x1; i++) if (m[i]) ponto(&l[i], cor, m[i]); } return t->w;
}
void texto_contorno(int f, int cx, int y, const char *s) {
    int x = cx - largura(f, s) / 2, g = f >= LG2 ? 3 : 2; for (int j = -g; j <= g; j += g) for (int i = -g; i <= g; i += g) if (i || j) pinta(f, x + i, y + j, 0xff000000u, s);
    pinta(f, x + g, y + g + 2, 0xff000000u, s); pinta(f, x, y, 0xffffffffu, s);
}
void figura(const uint32_t *px, int w, int h, Caixa c) {
    if (c.w < 1 || c.h < 1) return;
    for (int y = maxi(c.y, 0); y < mini(c.y + c.h, 1080); y++) { const uint32_t *o = px + (size_t)((long long)(y - c.y) * h / c.h) * (size_t)w; uint32_t *l = PX(0, y); for (int x = maxi(c.x, 0); x < mini(c.x + c.w, 1920); x++) { uint32_t v = o[(long long)(x - c.x) * w / c.w]; if (v >> 24) ponto(&l[x], v, v >> 24); } }
}
static void cortar(int f, int max, const char *s, char *d, size_t nd) {
    snprintf(d, nd, "%s", s); int w = *d ? pegar(f, d)->w : 0; if (w <= max) return;
    size_t n = strlen(d); n = n * (size_t)maxi(max, 1) / (size_t)w + 2; if (n > strlen(s)) n = strlen(s);
    for (;;) { while (n && ((uint8_t)s[n] & 0xc0) == 0x80) n--; size_t k = n; while (k && s[k - 1] == ' ') k--; snprintf(d, nd, "%.*s...", (int)k, s); int q = 0; TTF_SizeUTF8(fonte[f], d, &q, NULL); if (q <= max || !n) return; n--; }
}
int texto(int f, int x, int y, int max, uint32_t cor, const char *s) {
    s = T_montado(s);
    if (max <= 0) return pinta(f, x, y, cor, s);
    static struct { uint64_t k; char t[260]; } c[512]; uint64_t k = resumo(s, (uint64_t)max * 31 + (uint64_t)f + 7); unsigned h = (unsigned)k & 511; if (c[h].k != k) { cortar(f, max, s, c[h].t, sizeof c[h].t); c[h].k = k; } return pinta(f, x, y, cor, c[h].t);
}
int texto_dir(int f, int x, int y, uint32_t cor, const char *s) { s = T_montado(s); int w = largura(f, s); pinta(f, x - w, y, cor, s); return w; }
int paragrafo(int f, int x, int y, int max, int linhas, uint32_t cor, const char *s) {
    int a = altura(f) + 4; s = T_montado(s); while (*s && linhas--) {
        while (*s == ' ') s++;
        char b[600]; size_t n = 0, bom = 0; int q;
        for (;;) { size_t k = n + strcspn(s + n, " \n"); if (k >= sizeof b - 4) break; snprintf(b, sizeof b, "%.*s", (int)k, s); TTF_SizeUTF8(fonte[f], b, &q, NULL); if (q > max && bom) break; bom = k; if (!s[k] || s[k] == '\n') break; n = k + 1; }
        if (!bom) bom = strlen(s) < sizeof b - 4 ? strcspn(s, " \n") : sizeof b - 4;
        if (!linhas && s[bom] && s[bom] != '\n') { texto(f, x, y, max, cor, s); return y + a; }
        snprintf(b, sizeof b, "%.*s", (int)bom, s); texto(f, x, y, max, cor, b); y += a; s += bom; if (*s) s++;
    } return y;
}
static void risco(float x0, float y0, float x1, float y1, float g, uint32_t c) { float vx = x1 - x0, vy = y1 - y0, q = vx * vx + vy * vy, e = g; for (int j = (int)(fminf(y0, y1) - e); j <= (int)(fmaxf(y0, y1) + e); j++) for (int i = (int)(fminf(x0, x1) - e); i <= (int)(fmaxf(x0, x1) + e); i++) { float px = (float)i + .5f - x0, py = (float)j + .5f - y0, t = lim((px * vx + py * vy) / q, 0, 1), dx = px - t * vx, dy = py - t * vy; if (i >= 0 && j >= 0 && i < 1920 && j < 1080) ponto(PX(i, j), c, (unsigned)(255 * lim(g / 2 - sqrtf(dx * dx + dy * dy) + .5f, 0, 1))); } }
int botao(int x, int y, int b, const char *s) {
    static const char *const nome[] = { [B_L1R1] = "L1 R1", [B_L2R2] = "L2 R2", [B_OPT] = "OPTIONS", [B_CIMABAIXO] = "", [B_LADOS] = "" }; const uint32_t t = COR(30, 24, 40); float c = (float)x + 17, d = (float)y + 17; int w = 34;
    if (b <= B_T) { caixa(x, y, 34, 34, 17, BRANCO, 230); if (b == B_X) { risco(c - 7, d - 7, c + 7, d + 7, 3, t); risco(c - 7, d + 7, c + 7, d - 7, 3, t); } else if (b == B_Q) { risco(c - 7, d - 7, c + 7, d - 7, 3, t); risco(c + 7, d - 7, c + 7, d + 7, 3, t); risco(c + 7, d + 7, c - 7, d + 7, 3, t); risco(c - 7, d + 7, c - 7, d - 7, 3, t); } else if (b == B_T) { risco(c, d - 8, c + 8, d + 6, 3, t); risco(c + 8, d + 6, c - 8, d + 6, 3, t); risco(c - 8, d + 6, c, d - 8, 3, t); } else { caixa(x + 8, y + 8, 18, 18, 9, t, 255); caixa(x + 11, y + 11, 12, 12, 6, BRANCO, 255); } }
    else if (b >= B_CIMABAIXO) { caixa(x, y, 34, 34, 8, BRANCO, 230); if (b == B_LADOS) { risco(c - 9, d, c - 4, d - 5, 3, t); risco(c - 9, d, c - 4, d + 5, 3, t); risco(c + 9, d, c + 4, d - 5, 3, t); risco(c + 9, d, c + 4, d + 5, 3, t); } else { risco(c, d - 9, c - 5, d - 4, 3, t); risco(c, d - 9, c + 5, d - 4, 3, t); risco(c, d + 9, c - 5, d + 4, 3, t); risco(c, d + 9, c + 5, d + 4, 3, t); } }
    else { w = largura(PEQ, nome[b]) + 22; caixa(x, y, w, 34, 8, BRANCO, 230); texto(PEQ, x + 11, y + 3, 0, t, nome[b]); }
    return x + w + 12 + texto(ROT, x + w + 12, y + 2, 0, CINZA, s) + 36;
}
void girando(int cx, int cy, int r) { float a = (float)(agora() * 5); for (int i = 0; i < 12; i++) { float t = a - (float)i * .42f; int g = maxi(3, r / 5); caixa(cx + (int)((float)r * cosf(t)) - g / 2, cy + (int)((float)r * sinf(t)) - g / 2, g, g, g / 2, REALCE, 255 - i * 20); } }
void qr(const char *s, int x, int y, int lado) {
    static uint8_t t[qrcodegen_BUFFER_LEN_MAX], q[qrcodegen_BUFFER_LEN_MAX]; if (!qrcodegen_encodeText(s, t, q, qrcodegen_Ecc_MEDIUM, 1, 10, qrcodegen_Mask_AUTO, true)) return;
    int n = qrcodegen_getSize(q), m = lado / (n + 8), o = (lado - m * n) / 2; caixa(x, y, lado, lado, 20, 0xffffffffu, 255); for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) if (qrcodegen_getModule(q, i, j)) caixa(x + o + i * m, y + o + j * m, m, m, 0, 0xff000000u, 255);
}
int desenho_abrir(void) {
    static const struct { const char *a; int t; } q[NF] = { { "Inter-Regular.otf", 22 }, { "Inter-SemiBold.otf", 23 }, { "Inter-Regular.otf", 28 }, { "Inter-SemiBold.otf", 32 }, { "Inter-ExtraBold.otf", 44 }, { "Inter-ExtraBold.otf", 76 }, { "Inter-SemiBold.otf", 38 }, { "Inter-SemiBold.otf", 48 }, { "Inter-SemiBold.otf", 60 }, { "Inter-SemiBold.otf", 74 } }; char c[700]; if (TTF_Init()) return -1;
    for (int i = 0; i < NF; i++) { snprintf(c, sizeof c, "%s/assets/%s", pasta_app, q[i].a); fonte[i] = TTF_OpenFont(c, q[i].t); snprintf(c, sizeof c, "%s/assets/DejaVuSans.ttf", pasta_app); reserva[i] = TTF_OpenFont(c, q[i].t); if (!fonte[i] || !reserva[i]) { registro("fontes: %s", TTF_GetError()); return -1; } }
    size_t n = 0; snprintf(c, sizeof c, "%s/assets/icones.bin", pasta_app); icones = (uint8_t *)ler_arquivo(c, &n); if (n < NI * 2304u) { free(icones); icones = NULL; } IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG | IMG_INIT_WEBP); return 0;
}

/* ======================================= imagens: 4 fios baixam, o que se pediu por ultimo vem primeiro */
typedef struct { uint64_t k; char url[500]; int modo, w, h, e; uint32_t *px; double visto; double chegou; } Img;   /* e: 1 pedida, 2 baixando, 3 pronta, 4 nao deu */
#define NIMG 420
static Img im[NIMG]; static pthread_mutex_t mi = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t ci = PTHREAD_COND_INITIALIZER; static int fios; atomic_int imagens_novas; static atomic_int parado;
static uint32_t *ajustar(const SDL_Surface *s, int modo, int w, int h) {
    uint32_t *d = calloc((size_t)(w * h), 4); if (!d) return NULL;
    float ex = (float)s->w / (float)w, ey = (float)s->h / (float)h, e = modo == CANAL ? fmaxf(ex, ey) : fminf(ex, ey); if (modo == CANAL && e < .5f) e = .5f;
    float ox = ((float)s->w - (float)w * e) / 2, oy = modo == PANO ? ((float)s->h - (float)h * e) * .25f : ((float)s->h - (float)h * e) / 2; const Caixa c = { 0, 0, w, h };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float fx = ox + (float)x * e, fy = oy + (float)y * e, r = 0, g = 0, b = 0, a = 0, t = 0;
        if (fx > -e && fy > -e && fx < (float)s->w && fy < (float)s->h) {
            float n = fmaxf(e, 1), x0 = fx + e / 2 - n / 2, y0 = fy + e / 2 - n / 2;
            for (int j = (int)floorf(y0); (float)j < y0 + n; j++) for (int i = (int)floorf(x0); (float)i < x0 + n; i++) { float p = (fminf((float)i + 1, x0 + n) - fmaxf((float)i, x0)) * (fminf((float)j + 1, y0 + n) - fmaxf((float)j, y0)); if (p <= 0) continue; t += p; int X = i, Y = j; if (modo == CANAL) { if (X < 0 || Y < 0 || X >= s->w || Y >= s->h) continue; } else { X = mini(maxi(X, 0), s->w - 1); Y = mini(maxi(Y, 0), s->h - 1); } uint32_t v = *((const uint32_t *)(const void *)((const uint8_t *)s->pixels + Y * s->pitch) + X); float q = p * (float)(v >> 24); r += q * (float)(v & 255); g += q * (float)(v >> 8 & 255); b += q * (float)(v >> 16 & 255); a += q; }
        }
        float op = t > 0 ? a / t : 0; if (a > 0) { r /= a; g /= a; b /= a; }
        if (modo == CAPA) { op *= lim(.5f - dist((float)x + .5f, (float)y + .5f, c, 16), 0, 1); }
        if (modo == PANO) { float u = (float)x / (float)w, v = (float)y / (float)h; u = lim(u / .62f, 0, 1); v = lim((1 - v) / .6f, 0, 1); op *= u * u * (3 - 2 * u) * v * v * (3 - 2 * v); }
        d[y * w + x] = (uint32_t)(op + .5f) << 24 | (uint32_t)(b + .5f) << 16 | (uint32_t)(g + .5f) << 8 | (uint32_t)(r + .5f);
    }
    return d;
}
static void *fio_imagem(void *x) {
    for (;;) {
        pthread_mutex_lock(&mi); Img *m = NULL; double t = agora(); for (int i = 0; i < NIMG; i++) if (im[i].e == 1) { if (t - im[i].visto > 1.5) { im[i].e = 0; im[i].k = 0; } else if (!m || im[i].visto > m->visto || (im[i].visto == m->visto && im[i].modo == PANO)) m = &im[i]; }
        if (!m) { pthread_cond_wait(&ci, &mi); pthread_mutex_unlock(&mi); continue; }
        m->e = 2; char u[500]; COPIA(u, m->url); int modo = m->modo, w = m->w, h = m->h; pthread_mutex_unlock(&mi);
        /* capas do TMDB: o tamanho menor basta */
        char *g = strstr(u, "image.tmdb.org/t/p/"); if (g && modo != PANO) { char *b = strchr(g + 19, '/'); if (b) { char f[300]; COPIA(f, b); snprintf(g + 19, sizeof u - (size_t)(g + 19 - u), "w300%s", f); } } else if (g) { char *b = strchr(g + 19, '/'); if (b) { char f[300]; COPIA(f, b); snprintf(g + 19, sizeof u - (size_t)(g + 19 - u), "w1280%s", f); } }
        Resposta v; uint32_t *px = NULL; if (!baixar(u, NULL, 20, 12 << 20, &v, &parado)) { SDL_Surface *s = IMG_Load_RW(SDL_RWFromConstMem(v.d, (int)v.n), 1); if (s && s->w > 0 && s->h > 0 && s->w <= 8000 && s->h <= 8000) { SDL_Surface *c = SDL_ConvertSurfaceFormat(s, SDL_PIXELFORMAT_ABGR8888, 0); if (c) { px = ajustar(c, modo, w, h); SDL_FreeSurface(c); } } SDL_FreeSurface(s); } free(v.d);
        pthread_mutex_lock(&mi); m->px = px; m->e = px ? 3 : 4; m->chegou = agora(); pthread_mutex_unlock(&mi); atomic_fetch_add(&imagens_novas, 1);
    } return x;
}
int imagem(const char *url, int modo, Caixa c, int alfa) {
    if (!url || !*url || strlen(url) >= 500) return 0;
    uint64_t k = resumo(url, (uint64_t)(modo * 7919 + c.w * 31 + c.h) + 99); double t = agora(); int achou = -1, velho = -1; pthread_mutex_lock(&mi); if (!fios) { fios = 1; for (int i = 0; i < 4; i++) fio(fio_imagem, NULL); }
    for (int i = 0; i < NIMG; i++) { if (im[i].k == k) { achou = i; break; } if (im[i].e != 2 && (velho < 0 || im[i].visto < im[velho].visto)) velho = i; }
    if (achou < 0) { if (velho >= 0) { Img *m = &im[velho]; free(m->px); memset(m, 0, sizeof *m); m->k = k; COPIA(m->url, url); m->modo = modo; m->w = c.w; m->h = c.h; m->e = 1; m->visto = modo == PANO ? t + .4 : t; pthread_cond_signal(&ci); } pthread_mutex_unlock(&mi); return 0; }
    Img *m = &im[achou]; m->visto = modo == PANO ? t + .4 : t; if (m->e == 1) pthread_cond_signal(&ci); const uint32_t *p = m->e == 3 ? m->px : NULL; float ap = (float)lim((float)(t - m->chegou) / .25f, 0, 1); int r = m->e == 4 ? -1 : 0; pthread_mutex_unlock(&mi); if (!p) return r;
    /* so este fio solta imagens: p continua valendo */
    unsigned al = (unsigned)((float)alfa * ap); if (ap < 1) atomic_fetch_add(&imagens_novas, 1);
    int x0 = maxi(c.x, corte.x), x1 = mini(c.x + c.w, corte.x + corte.w); for (int j = maxi(c.y, corte.y); j < mini(c.y + c.h, corte.y + corte.h); j++) { uint32_t *l = PX(0, j); const uint32_t *o = p + (j - c.y) * c.w - c.x; if (al >= 255) { for (int i = x0; i < x1; i++) { uint32_t v = o[i], a = v >> 24; if (a == 255) l[i] = v; else if (a) ponto(&l[i], v, a); } } else for (int i = x0; i < x1; i++) { uint32_t v = o[i], a = (v >> 24) * al / 255; if (a) ponto(&l[i], v, a); } }
    return 1;
}
void imagens_esquecer(void) { pthread_mutex_lock(&mi); for (int i = 0; i < NIMG; i++) if (im[i].e == 4 || im[i].e == 1) { im[i].k = 0; im[i].e = 0; } pthread_mutex_unlock(&mi); }
