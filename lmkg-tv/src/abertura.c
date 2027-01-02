/* abertura.c: reconhece a abertura e os creditos de uma serie pelo som. Nos creditos o tempo e contado a partir do fim do episodio.
 * A cada 32 ms, 32 bits dizem como a energia se reparte entre 33 faixas de 300 a 2000 Hz. A mesma musica da quase os mesmos bits em qualquer
 * episodio, mesmo com outra compressao. O que se repete entre dois episodios, por 12 s a 150 s, e a abertura; a partir dai ela vira modelo. */
#include <math.h>
#include <sys/stat.h>
#include "tv.h"
#define PASSO .032
#define MAXC 28125                  /* 15 minutos */
#define MAXM 4700                   /* 150 s */
#define NMOD 4
#define JAN 4096
#define SALTO 256                   /* a 8 kHz */
#define BL 32                       /* o bloco comparado: 32 medidas, 4 passos entre elas: 4 s */
struct Abertura {
    pthread_mutex_t m; char arq[640]; uint64_t ep, ant_ep; uint32_t *c, *ant, *mod[NMOD]; int nm[NMOD], nmod, cab;
    float som[JAN]; int ns, falta, na; float ac; double t_fim; float e0[4][33]; int ne; int achou; double ini, fim; int corre, desvio, r_ini, r_ult, erros, final; double resto;   /* resto: quanto antes do fim os creditos comecam, se o usuario marcou */
};
static float cosseno[JAN / 2], seno[JAN / 2], janela[JAN]; static int faixa[34]; static pthread_once_t uma = PTHREAD_ONCE_INIT;
static void tabelas(void) { const double P = 3.14159265358979323846; for (int i = 0; i < JAN / 2; i++) { cosseno[i] = (float)cos(2 * P * i / JAN); seno[i] = (float)-sin(2 * P * i / JAN); } for (int i = 0; i < JAN; i++) janela[i] = (float)(.5 - .5 * cos(2 * P * i / JAN)); for (int i = 0; i < 34; i++) faixa[i] = (int)(300 * pow(2000. / 300, i / 33.) * JAN / 8000); }
static void fft(float *r, float *im) {
    for (int i = 1, j = 0; i < JAN; i++) { int b = JAN >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { float t = r[i]; r[i] = r[j]; r[j] = t; } }
    memset(im, 0, JAN * sizeof *im);
    for (int l = 2; l <= JAN; l <<= 1) { int h = l / 2, p = JAN / l; for (int i = 0; i < JAN; i += l) for (int k = 0; k < h; k++) { float c = cosseno[k * p], s = seno[k * p], a = r[i + k + h] * c - im[i + k + h] * s, b = r[i + k + h] * s + im[i + k + h] * c; r[i + k + h] = r[i + k] - a; im[i + k + h] = im[i + k] - b; r[i + k] += a; im[i + k] += b; } }
}
/* fracao de bits diferentes entre a[i-..i] e b[j-..j]; 1 se falta som em algum */
static float difere(const uint32_t *a, int i, const uint32_t *b, int j, int nb, int n, int passo) {
    if (i - (n - 1) * passo < 0 || j - (n - 1) * passo < 0 || j >= nb) return 1;
    int e = 0, v = 0; for (int k = 0; k < n; k++) { uint32_t x = a[i - k * passo], y = b[j - k * passo]; if (x && y) { e += __builtin_popcount(x ^ y); v++; } if (k == 7 && e > 110) return 1; } return v < n * 7 / 8 ? 1 : (float)e / (float)(v * 32);
}
static int melhor(const Abertura *a, int i, const uint32_t *b, int nb, float *q) { int m = -1; *q = 1; for (int j = (BL - 1) * 4; j < nb; j++) { float d = difere(a->c, i, b, j, nb, BL, 4); if (d < *q) { *q = d; m = j; } } return m; }
static void modelo(Abertura *a, int de, int ate) {
    int n = ate - de + 1; if (n > MAXM) { de = ate - MAXM + 1; n = MAXM; } if (n < 1) return;
    if (a->nmod == NMOD) free(a->mod[NMOD - 1]); else a->nmod++;
    memmove(a->mod + 1, a->mod, (NMOD - 1) * sizeof *a->mod); memmove(a->nm + 1, a->nm, (NMOD - 1) * sizeof *a->nm); a->mod[0] = malloc((size_t)n * 4); memcpy(a->mod[0], a->c + de, (size_t)n * 4); a->nm[0] = n;
}
static void fecha(Abertura *a) {   /* acabou o trecho igual ao do outro episodio */
    int z = a->r_ult, i = a->r_ini; while (z > i && difere(a->c, z, a->ant, z + a->desvio, MAXC, BL, 1) > .33f) z--;
    a->corre = 0; double d = (z - i) * PASSO; if (d >= 12 && d <= (a->final ? 420 : 150)) { modelo(a, i, z - i >= MAXM ? i + MAXM - 1 : z); a->achou = 1; a->ini = i * PASSO; a->fim = z * PASSO; registro("%s: %.0f s a %.0f s", a->final ? "creditos aprendidos, no trecho final" : "abertura aprendida", a->ini, a->fim); } else registro("trecho repetido de %.0f s: nao conta", d);
}
static void procurar(Abertura *a) {   /* com a->m, a cada 1/4 de segundo */
    int h = a->cab; float q;
    if (!a->achou) {
        float mq = .30f; for (int k = 0; k < a->nmod; k++) { int j = melhor(a, h, a->mod[k], a->nm[k], &q); if (j < 0 || q >= mq) continue; double resta = (a->nm[k] - 1 - j) * PASSO; if (resta < 4) continue; mq = q; a->achou = 1; a->ini = (h - (BL - 1) * 4) * PASSO; a->fim = h * PASSO + resta; }
        if (a->achou) { registro("%s: ate %.0f s (diferenca %.2f)", a->final ? "creditos reconhecidos, no trecho final" : "abertura reconhecida", a->fim, mq); a->corre = 0; return; }
    }
    if (a->achou || !a->ant_ep || a->ant_ep == a->ep) return;
    if (a->corre) {
        if (difere(a->c, h, a->ant, h + a->desvio, MAXC, BL, 4) < .36f) { a->r_ult = h; a->erros = 0; } else if (++a->erros >= 12) fecha(a);
        return;
    }
    int j = melhor(a, h, a->ant, MAXC, &q); if (j < 0 || q >= .30f) return;
    a->corre = 1; a->erros = 0; a->desvio = j - h; a->r_ult = h; int i = h - (BL - 1) * 4; while (i > BL && difere(a->c, i, a->ant, i + a->desvio, MAXC, BL, 1) < .33f) i--; a->r_ini = i;
}
static void medir(Abertura *a) {
    float r[JAN], im[JAN]; float e[33], tot = 0; for (int i = 0; i < JAN; i++) { r[i] = a->som[i] * janela[i]; tot += a->som[i] * a->som[i]; } fft(r, im);
    for (int b = 0; b < 33; b++) { e[b] = 0; for (int i = faixa[b]; i < faixa[b + 1]; i++) e[b] += r[i] * r[i] + im[i] * im[i]; }
    const float *v = a->e0[a->ne & 3]; uint32_t c = 0; if (a->ne >= 4) for (int b = 0; b < 32; b++) if (e[b] - e[b + 1] - (v[b] - v[b + 1]) > 0) c |= 1u << b;
    int mudo = tot / JAN < 900 || a->ne < 4; memcpy(a->e0[a->ne & 3], e, sizeof e); a->ne++;
    int i = (int)((a->t_fim - JAN / 2 / 8000.) / PASSO + .5); if (i < 0 || i >= MAXC) return;
    a->c[i] = mudo ? 0 : c ? c : 1; if (i == a->cab + 2) a->c[i - 1] = a->c[i]; a->cab = i; if (!(i & 7) && !mudo) procurar(a);
}
void ab_som(Abertura *a, const int16_t *s, int n, double t) {
    if (!a || t > MAXC * PASSO) return;
    pthread_mutex_lock(&a->m); if (fabs(t - a->t_fim) > .08) { a->ns = a->na = 0; a->ac = 0; a->ne = 0; a->falta = JAN; a->t_fim = t; if (a->corre) { if (a->final) fecha(a); a->corre = 0; } }
    for (int i = 0; i < n; i++) {
        a->ac += (float)(s[2 * i] + s[2 * i + 1]) * .5f; if (++a->na < 6) continue;
        if (a->ns == JAN) { memmove(a->som, a->som + SALTO, (JAN - SALTO) * sizeof *a->som); a->ns -= SALTO; }
        a->som[a->ns++] = a->ac / 6; a->ac = 0; a->na = 0; a->t_fim += 6 / 48000.; if (a->ns == JAN) medir(a);
    }
    a->t_fim += (t + n / 48000. - a->t_fim) * .1; pthread_mutex_unlock(&a->m);
}
int ab_trecho(Abertura *a, double *ini, double *fim) { if (!a) return 0; pthread_mutex_lock(&a->m); int r = a->achou; *ini = a->ini; *fim = a->fim; pthread_mutex_unlock(&a->m); return r; }
int ab_marcar(Abertura *a, double t) {   /* o modelo leva os ultimos 100 s: o que nao for a abertura nao vai se repetir, e nao atrapalha */
    if (!a) return -1;
    pthread_mutex_lock(&a->m); int z = (int)(t / PASSO), i = z - 3125, ha = 0; if (i < 0) i = 0; if (z >= MAXC) z = -1; for (int k = i; k <= z; k++) ha += a->c[k] != 0; int ok = z >= 0 && ha > 250; if (ok) { modelo(a, i, z); a->achou = 1; a->ini = a->fim = t; registro("abertura marcada: acaba em %.0f s", t); } pthread_mutex_unlock(&a->m); return ok ? 0 : -1;
}
#define MARCA 0x31304241u
void ab_resto(Abertura *a, double r) { if (!a) return; pthread_mutex_lock(&a->m); a->resto = r; pthread_mutex_unlock(&a->m); }
double ab_resto_de(Abertura *a) { if (!a) return 0; pthread_mutex_lock(&a->m); double r = a->resto; pthread_mutex_unlock(&a->m); return r; }
Abertura *ab_abrir(uint64_t serie, uint64_t ep, int final) {
    pthread_once(&uma, tabelas); Abertura *a = calloc(1, sizeof *a); a->c = calloc(MAXC, 4); a->ant = calloc(MAXC, 4); a->ep = ep; a->final = final; a->t_fim = -100; a->cab = -10; pthread_mutex_init(&a->m, NULL);
    char p[600]; snprintf(p, sizeof p, "%s/aberturas", pasta_dados); mkdir(p, 0777); snprintf(a->arq, sizeof a->arq, "%s/%016llx%s.bin", p, (unsigned long long)serie, final ? "-fim" : "");
    size_t n = 0; uint8_t *d = (uint8_t *)ler_arquivo(a->arq, &n); uint32_t h[8]; if (d && n >= sizeof h && (memcpy(h, d, sizeof h), h[0] == MARCA && h[1] <= NMOD && h[2] <= MAXC)) {
        a->resto = h[3] / 10.; size_t o = sizeof h; for (uint32_t k = 0; k < h[1]; k++) { uint32_t q = h[4 + k]; if (q > MAXM || o + q * 4 > n) break; a->mod[k] = malloc(q * 4 + 4); memcpy(a->mod[k], d + o, q * 4); a->nm[k] = (int)q; a->nmod++; o += q * 4; }
        if (o + 8 + (size_t)h[2] * 4 <= n) { memcpy(&a->ant_ep, d + o, 8); memcpy(a->ant, d + o + 8, (size_t)h[2] * 4); }
    }
    free(d); return a;
}
void ab_guardar(Abertura *a) {
    if (!a) return;
    pthread_mutex_lock(&a->m); if (a->corre && a->final) fecha(a);
    int v = 0, va = 0, nc = 0; for (int i = 0; i < MAXC; i++) { if (a->c[i]) { v++; nc = i + 1; } va += a->ant[i] != 0; }
    int na = 0; for (int i = 0; i < MAXC; i++) if (a->ant[i]) na = i + 1;
    int troca = v > 1900 && (a->final ? nc > na - 940 : a->ant_ep != a->ep || v > va);   /* dos creditos, vale quem ouviu ate mais perto do fim */
    const uint32_t *c = troca ? a->c : a->ant; if (!troca) { nc = 0; for (int i = 0; i < MAXC; i++) if (c[i]) nc = i + 1; }
    if (troca || a->nmod || a->resto > 0) {
        uint32_t h[8] = { MARCA, (uint32_t)a->nmod, (uint32_t)nc, (uint32_t)(a->resto * 10) }; size_t n = sizeof h + 8 + (size_t)nc * 4, o = sizeof h; for (int k = 0; k < a->nmod; k++) { h[4 + k] = (uint32_t)a->nm[k]; n += (size_t)a->nm[k] * 4; }
        uint8_t *d = malloc(n); if (d) { memcpy(d, h, sizeof h); for (int k = 0; k < a->nmod; k++) { memcpy(d + o, a->mod[k], (size_t)a->nm[k] * 4); o += (size_t)a->nm[k] * 4; } memcpy(d + o, troca ? &a->ep : &a->ant_ep, 8); memcpy(d + o + 8, c, (size_t)nc * 4); gravar_arquivo(a->arq, d, n); free(d); }
    }
    pthread_mutex_unlock(&a->m);
}
void ab_solta(Abertura *a) { if (!a) return; for (int k = 0; k < a->nmod; k++) free(a->mod[k]); free(a->c); free(a->ant); pthread_mutex_destroy(&a->m); free(a); }
