/* player.c: FFmpeg por software. Um fio le a rede, um decodifica o video e outro o audio; o fio da tela so copia o quadro da vez. */
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libavutil/time.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
#include <pthread.h>
#include <unistd.h>
#include "tv.h"
#define TAXA 48000
#define ANEL (TAXA * 2)          /* 2 s de audio */
#define QUADROS 6
#include <math.h>
#define SEM (-1e18)
typedef struct No { AVPacket *p; struct No *prox; double t; } No;
/* a: o mais antigo guardado; c: o proximo a decodificar. O que ficou antes de c ja passou, e continua aqui para voltar sem pedir ao servidor */
typedef struct { No *a, *z, *c; int n; int64_t bytes, atras; double dur; } Fila;
typedef struct { AVFrame *f; double pts, dur; int serie; } Quadro;
/* uma legenda: texto, ou figuras (DVD, Blu-ray, TV digital) numa tela de cw x ch */
typedef struct { double ini, fim; char *txt; int nr, cw, ch; struct { Caixa c; uint32_t *px; } r[4]; } Leg;
#define NLEG 1200
struct Player {
    char end[LINKS * 2][1200]; int serv[LINKS * 2], n_end, i_end, n_serv, vivo; char agente[160]; double inicio;
    pthread_t leitor, tv, ta; pthread_mutex_t m; pthread_cond_t c; atomic_int sair; double prazo;
    AVFormatContext *fmt; int sv, sa, serie, acabou, estado, pausado, abriu; AVCodecParameters *pv, *pa; AVRational bv, ba, rv; int muda; double base;
    Fila v, a; Quadro q[QUADROS]; int qi, qn;
    int16_t *som; int si, sn, tem_som; double som_fim; int som_serie;                 /* o anel e o tempo do fim dele */
    double rel, rel_em; int rel_ok;                                                   /* relogio: tempo do filme e quando foi lido */
    double pula; int pula_sim; int faixa, faixas, faixas_i[16];
    AVFrame *ult; struct SwsContext *sws; int sw, sh, sf, dw, dh, dx, dy, cs; AVFrame *saida; double fps;
    char msg[200], codec[40]; double seco_em, durac, pulo_em; int pulo_mem;
    double vc; long vc_n, ult_n; double ult_pts, passo, e_desde, t_pinta; int n_pinta, e_certos, e_fora, e_pulados, nivel_q; uint8_t *nitido; size_t nitido_cap;   /* ritmo: relogio preso a tela */
    int leg, legs, legs_i[32], leg_muda; char leg_nome[32][80], leg_lingua[32][8]; Leg lg[NLEG]; int nlg; double atraso; AVCodecContext *cleg; int dono_leg;
    char som_nome[16][80]; Abertura *ab, *abf; double cap_ini, cap_fim, cap_final, desde;   /* desde: depois de um pulo, o que vem antes disto e so para decodificar */
};
static SDL_AudioDeviceID som; static Player *_Atomic tocando_; static pthread_mutex_t msom = PTHREAD_MUTEX_INITIALIZER;

/* ======================================= relogio (com p->m) */
static double relogio(const Player *p) { return !p->rel_ok ? SEM : p->estado == TOCANDO ? p->rel + agora() - p->rel_em : p->rel; }
static void acertar(Player *p, double t) { p->rel = t; p->rel_em = agora(); p->rel_ok = 1; }
static void mudar(Player *p, int e) { if (p->estado == e) return; p->ult_n = 0; p->vc_n = 0; if (p->rel_ok) { p->rel = relogio(p); p->rel_em = agora(); } p->estado = e; }

/* ======================================= a tela: quando ela atualiza (so o fio da tela usa) */
static double tela_T = 1 / 59.94, tela_ult; static long tela_n;
/* a imagem acabou de aparecer: o momento e o de uma atualizacao */
void tela_virou(void) {
    double t = agora(), d = t - tela_ult; long n = lround(d / tela_T); if (tela_ult <= 0 || d > .2) { tela_ult = t; tela_n += n > 0 && n < 100000 ? n : 1; return; }
    if (!n) { tela_espera(); return; }   /* sem espera da placa (no PC) */
    double m = d / (double)n; if (n <= 3 && fabs(m - tela_T) < .0012) tela_T += (m - tela_T) * .004; if (tela_T < 1 / 60.3) tela_T = 1 / 60.3; if (tela_T > 1 / 59.6) tela_T = 1 / 59.6;
    double prev = tela_ult + (double)n * tela_T; tela_ult = prev + (t - prev) * .15; tela_n += n;
}
/* nada mudou: dorme ate a proxima atualizacao */
void tela_espera(void) {
    double t = agora(), q = tela_ult + tela_T; if (tela_ult <= 0 || t - tela_ult > .2) { usleep(3000); tela_ult = agora(); tela_n++; return; }
    if (q > t) usleep((useconds_t)((q - t) * 1e6)); long n = 1; while (tela_ult + (double)(n + 1) * tela_T < agora()) n++; tela_ult += (double)n * tela_T; tela_n += n;
}

static void toca_som(void *x, Uint8 *d, int n) {
    (void)x; memset(d, 0, (size_t)n); pthread_mutex_lock(&msom); Player *p = atomic_load(&tocando_);
    if (p) {
        pthread_mutex_lock(&p->m);
        if (p->estado == TOCANDO && p->sn) {
            int q = n / 4, t = q < p->sn ? q : p->sn; int16_t *o = (int16_t *)(void *)d; double ini = p->som_fim - (double)p->sn / TAXA;
            for (int k = 0; k < t; k++) { o[2 * k] = p->som[2 * p->si]; o[2 * k + 1] = p->som[2 * p->si + 1]; if (++p->si == ANEL) p->si = 0; }
            p->sn -= t; double alvo = ini - 2.0 * n / 4 / TAXA, r = relogio(p);   /* o que sai agora foi entregue dois blocos antes */
            if (r == SEM || r - alvo > .08 || alvo - r > .08) acertar(p, alvo); else acertar(p, r + (alvo - r) * .1);
            pthread_cond_broadcast(&p->c);
        }
        pthread_mutex_unlock(&p->m);
    }
    pthread_mutex_unlock(&msom);
}
int player_audio(void) { SDL_AudioSpec q = { .freq = TAXA, .format = AUDIO_S16SYS, .channels = 2, .samples = 1024, .callback = toca_som }, t; som = SDL_OpenAudioDevice(NULL, 0, &q, &t, 0); if (!som) { registro("audio: %s", SDL_GetError()); return -1; } SDL_PauseAudioDevice(som, 0); return 0; }

/* ======================================= filas (com p->m) */
static double dur_de(const AVPacket *k, AVRational b) { return k->duration > 0 ? (double)k->duration * av_q2d(b) : .02; }
static void poe(Fila *f, AVPacket *k, AVRational b) { No *n = malloc(sizeof *n); int64_t t = k->pts != AV_NOPTS_VALUE ? k->pts : k->dts; *n = (No){ k, NULL, t == AV_NOPTS_VALUE ? SEM : (double)t * av_q2d(b) }; if (f->z) f->z->prox = n; else f->a = n; f->z = n; if (!f->c) f->c = n; f->n++; f->bytes += k->size; f->dur += dur_de(k, b); }
static void apara(Fila *f, int64_t max) { while (f->a && f->a != f->c && f->atras > max) { No *n = f->a; f->a = n->prox; if (!f->a) f->z = NULL; f->atras -= n->p->size; av_packet_free(&n->p); free(n); } }
static AVPacket *tira(Fila *f, int64_t guarda, AVRational b) { No *n = f->c; if (!n) return NULL; AVPacket *k = av_packet_clone(n->p); if (!k) return NULL; f->c = n->prox; f->n--; f->bytes -= k->size; f->atras += k->size; f->dur -= dur_de(k, b); if (!f->n) f->dur = 0; apara(f, guarda); return k; }
static void esvazia(Fila *f) { No *n = f->a; while (n) { No *x = n->prox; av_packet_free(&n->p); free(n); n = x; } memset(f, 0, sizeof *f); }
static void cursor(Fila *f, No *c, AVRational b) { f->c = c; f->n = 0; f->bytes = f->atras = 0; f->dur = 0; int antes = 1; for (No *n = f->a; n; n = n->prox) { if (n == c) antes = 0; if (antes) f->atras += n->p->size; else { f->n++; f->bytes += n->p->size; f->dur += dur_de(n->p, b); } } }
/* quanto guardar, pela memoria que o aplicativo conseguiu: para tras e para a frente */
static int64_t memoria(int frente) {
#ifdef NATIVO
    extern int memoria_mb; int64_t m = memoria_mb >= 1024 ? 560 : memoria_mb >= 512 ? 260 : memoria_mb >= 256 ? 120 : 0;
#else
    int64_t m = 560;
#endif
    m <<= 20; return frente ? m / 2 > (96 << 20) ? m / 2 : 96 << 20 : m * 2 / 5;
}
static void espera(Player *p, int ms) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); t.tv_nsec += ms * 1000000L; if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; } pthread_cond_timedwait(&p->c, &p->m, &t); }
static void leg_solta(Leg *l) { free(l->txt); for (int i = 0; i < l->nr; i++) free(l->r[i].px); memset(l, 0, sizeof *l); }
static void legs_limpa(Player *p) { for (int i = 0; i < p->nlg; i++) leg_solta(&p->lg[i]); p->nlg = 0; }
static void limpar(Player *p) { legs_limpa(p); esvazia(&p->v); esvazia(&p->a); for (; p->qn; p->qn--) { av_frame_free(&p->q[p->qi].f); p->qi = (p->qi + 1) % QUADROS; } p->sn = 0; p->serie++; p->rel_ok = 0; p->acabou = 0; pthread_cond_broadcast(&p->c); }
static const double alvo_buf[] = { .5, 1, 2, 4, 8 };

/* ======================================= audio */
static void *fio_audio(void *x) {
    Player *p = x; AVCodecContext *c = NULL; SwrContext *w = NULL; AVFrame *f = av_frame_alloc(); int serie = -1, dono = -1, taxa = 0, fmt = -1, can = 0; int16_t *b = NULL; int cap = 0; double pts = SEM;
    while (!atomic_load(&p->sair)) {
        int s; pthread_mutex_lock(&p->m); AVPacket *k = tira(&p->a, p->vivo ? 0 : memoria(0) / 8, p->ba); s = p->serie; if (!k) { espera(p, 50); pthread_mutex_unlock(&p->m); continue; }
        if (!c || s != serie || k->stream_index != dono) {
            if (!c || k->stream_index != dono || p->muda) { avcodec_free_context(&c); const AVCodec *d = p->pa ? avcodec_find_decoder(p->pa->codec_id) : NULL; if (d) { c = avcodec_alloc_context3(d); avcodec_parameters_to_context(c, p->pa); c->pkt_timebase = p->ba; if (avcodec_open2(c, d, NULL) < 0) avcodec_free_context(&c); } if (!c) registro("audio sem decodificador"); dono = k->stream_index; }
            else avcodec_flush_buffers(c);
            serie = s; pts = SEM;
        }
        AVRational tb = p->ba; pthread_mutex_unlock(&p->m);
        if (c && avcodec_send_packet(c, k) >= 0) while (avcodec_receive_frame(c, f) >= 0) {
            if (f->sample_rate != taxa || f->format != fmt || f->ch_layout.nb_channels != can) {
                swr_free(&w); AVChannelLayout e = AV_CHANNEL_LAYOUT_STEREO; taxa = f->sample_rate; fmt = f->format; can = f->ch_layout.nb_channels; AVChannelLayout de; if (f->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) av_channel_layout_default(&de, can); else { memset(&de, 0, sizeof de); av_channel_layout_copy(&de, &f->ch_layout); }
                if (swr_alloc_set_opts2(&w, &e, AV_SAMPLE_FMT_S16, TAXA, &de, (enum AVSampleFormat)fmt, taxa, 0, NULL) < 0 || swr_init(w) < 0) swr_free(&w);
                av_channel_layout_uninit(&de);
            }
            if (!w) continue;
            int q = swr_get_out_samples(w, f->nb_samples); if (q > cap) { cap = q; b = realloc(b, (size_t)cap * 4); } uint8_t *o[] = { (uint8_t *)b }; q = swr_convert(w, o, cap, (const uint8_t **)f->extended_data, f->nb_samples); if (q <= 0) continue;
            int64_t t = f->best_effort_timestamp; if (t != AV_NOPTS_VALUE) pts = (double)t * av_q2d(tb) + (double)q / TAXA; else if (pts != SEM) pts += (double)q / TAXA;
            if (p->ab && pts != SEM) ab_som(p->ab, b, q, pts - (double)q / TAXA - p->base); double df = p->durac, de = df - 420 > df / 2 ? df - 420 : df / 2, tq = pts - (double)q / TAXA - p->base; if (p->abf && pts != SEM && df > 240 && tq >= de) ab_som(p->abf, b, q, tq - de);
            pthread_mutex_lock(&p->m);
            if (pts != SEM && pts < p->desde && p->serie == serie) { pthread_mutex_unlock(&p->m); continue; }
            while (p->sn + q > ANEL && !atomic_load(&p->sair) && p->serie == serie) espera(p, 50);
            if (p->serie == serie && !atomic_load(&p->sair)) { int z = (p->si + p->sn) % ANEL; for (int i = 0; i < q; i++) { p->som[2 * z] = b[2 * i]; p->som[2 * z + 1] = b[2 * i + 1]; if (++z == ANEL) z = 0; } p->sn += q; if (pts != SEM) p->som_fim = pts; else p->som_fim += (double)q / TAXA; p->tem_som = 1; }
            pthread_mutex_unlock(&p->m);
        }
        av_packet_free(&k);
    }
    avcodec_free_context(&c); swr_free(&w); av_frame_free(&f); free(b); return NULL;
}

/* ======================================= video */
typedef struct { AVFilterGraph *g; AVFilterContext *e, *s; int w, h, f; } Desen;   /* desentrelacar: 1080i vira 50 ou 60 quadros */
static void d_solta(Desen *d) { avfilter_graph_free(&d->g); memset(d, 0, sizeof *d); }
static int d_abre(Desen *d, const AVFrame *f, AVRational tb) {
    d_solta(d); char a[300]; snprintf(a, sizeof a, "video_size=%dx%d:pix_fmt=%d:time_base=%d/%d:pixel_aspect=%d/%d", f->width, f->height, f->format, tb.num, tb.den, f->sample_aspect_ratio.num, f->sample_aspect_ratio.den ? f->sample_aspect_ratio.den : 1);
    AVFilterContext *y = NULL; d->g = avfilter_graph_alloc(); d->g->nb_threads = 4;
    if (avfilter_graph_create_filter(&d->e, avfilter_get_by_name("buffer"), "e", a, NULL, d->g) < 0 || avfilter_graph_create_filter(&y, avfilter_get_by_name("yadif"), "y", "mode=send_field:deint=interlaced", NULL, d->g) < 0 || avfilter_graph_create_filter(&d->s, avfilter_get_by_name("buffersink"), "s", NULL, NULL, d->g) < 0 || avfilter_link(d->e, 0, y, 0) < 0 || avfilter_link(y, 0, d->s, 0) < 0 || avfilter_graph_config(d->g, NULL) < 0) { d_solta(d); return -1; }
    d->w = f->width; d->h = f->height; d->f = f->format; registro("video entrelacado: desentrelacando"); return 0;
}
static void entrega(Player *p, AVFrame *f, AVRational tb, int serie, double *ult) {
    double t = f->best_effort_timestamp != AV_NOPTS_VALUE ? (double)f->best_effort_timestamp * av_q2d(tb) : f->pts != AV_NOPTS_VALUE ? (double)f->pts * av_q2d(tb) : *ult == SEM ? 0 : *ult + .04; *ult = t;
    pthread_mutex_lock(&p->m); if (t < p->desde - .03 && p->serie == serie) { pthread_mutex_unlock(&p->m); av_frame_unref(f); return; } while (p->qn == QUADROS && !atomic_load(&p->sair) && p->serie == serie) espera(p, 50);
    if (p->serie == serie && !atomic_load(&p->sair)) { Quadro *q = &p->q[(p->qi + p->qn) % QUADROS]; q->f = av_frame_alloc(); av_frame_move_ref(q->f, f); q->pts = t; q->serie = serie; p->qn++; } else av_frame_unref(f);
    pthread_mutex_unlock(&p->m);
}
static void *fio_video(void *x) {
    Player *p = x; AVCodecContext *c = NULL; AVFrame *f = av_frame_alloc(), *g = av_frame_alloc(); Desen d = { 0 }; int serie = -1; double ult = SEM; int ruins = 0, nivel = 0; double atras = 0, bom = 0;
    while (!atomic_load(&p->sair)) {
        int s; pthread_mutex_lock(&p->m); AVPacket *k = tira(&p->v, p->vivo ? 0 : memoria(0), p->bv); s = p->serie; if (!k) { espera(p, 50); pthread_mutex_unlock(&p->m); continue; } AVRational tb = p->bv;
        if (!c || s != serie) {
            if (!c || p->muda) { avcodec_free_context(&c); const AVCodec *a = avcodec_find_decoder(p->pv->codec_id); if (a) { c = avcodec_alloc_context3(a); avcodec_parameters_to_context(c, p->pv); c->pkt_timebase = tb; c->thread_count = p->pv->width > 2000 ? 12 : 8; c->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE; if (avcodec_open2(c, a, NULL) < 0) avcodec_free_context(&c); } if (!c) { registro("video sem decodificador"); snprintf(p->msg, sizeof p->msg, "O PS5 não sabe abrir o vídeo deste canal"); } }
            else avcodec_flush_buffers(c);
            serie = s; ult = SEM; d_solta(&d); atras = bom = 0;
        }
        /* o processador nao esta dando conta: primeiro sem o filtro de bordas, depois sem os quadros que ninguem usa de referencia */
        double rl = relogio(p), h = agora(); if (c && p->estado == TOCANDO && rl != SEM && ult != SEM && ult >= p->desde) {
            if (rl - ult > .12 && rl - ult < 30) { bom = 0; if (!atras) atras = h; else if (h - atras > 1 && nivel < 3) { nivel++; atras = h; registro("video pesado: alivio %d", nivel); } }
            else { atras = 0; if (!bom) bom = h; else if (h - bom > 20 && nivel) { nivel--; bom = h; registro("video pesado: alivio %d", nivel); } }
            c->skip_loop_filter = nivel >= 2 ? AVDISCARD_ALL : nivel ? AVDISCARD_NONREF : AVDISCARD_DEFAULT; c->skip_frame = nivel >= 3 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
        }
        pthread_mutex_unlock(&p->m); if (!c) { av_packet_free(&k); continue; }
        int r = avcodec_send_packet(c, k); if (r < 0 && ++ruins % 200 == 1) registro("video: pacote ruim (%d)", ruins); av_packet_free(&k);
        while (avcodec_receive_frame(c, f) >= 0) {
            if (!ajustes.desentrelacar || (!(f->flags & AV_FRAME_FLAG_INTERLACED) && !d.g)) { entrega(p, f, tb, serie, &ult); continue; }
            if ((!d.g || d.w != f->width || d.h != f->height || d.f != f->format) && d_abre(&d, f, tb)) { entrega(p, f, tb, serie, &ult); continue; }
            f->pts = f->best_effort_timestamp; if (av_buffersrc_add_frame(d.e, f) < 0) { av_frame_unref(f); continue; }
            while (av_buffersink_get_frame(d.s, g) >= 0) { g->best_effort_timestamp = AV_NOPTS_VALUE; entrega(p, g, av_buffersink_get_time_base(d.s), serie, &ult); }
        }
    }
    avcodec_free_context(&c); d_solta(&d); av_frame_free(&f); av_frame_free(&g); return NULL;
}

/* ======================================= rede */
static int vigia(void *x) { Player *p = x; return atomic_load(&p->sair) || agora() > p->prazo; }
static const char *explica(int e, char *d, size_t n) {
    if (e == AVERROR_EXIT || e == AVERROR(ETIMEDOUT)) return "O servidor demorou demais";
    if (e == AVERROR(ECONNREFUSED) || e == AVERROR(EIO) || e == AVERROR(EHOSTUNREACH)) return "Servidor fora do ar";
    if (e == AVERROR_HTTP_NOT_FOUND) return "Canal não encontrado no servidor";
    if (e == AVERROR_HTTP_FORBIDDEN || e == AVERROR_HTTP_UNAUTHORIZED) return "Acesso negado (ou limite de telas atingido)";
    if (e == AVERROR_HTTP_SERVER_ERROR || e == AVERROR_HTTP_OTHER_4XX || e == AVERROR_HTTP_BAD_REQUEST) return "O servidor não entregou o canal";
    if (e == AVERROR_INVALIDDATA) return "O servidor não mandou vídeo";
    av_strerror(e, d, n); return d;
}
static const char *lingua(const char *c) {
    static const char *const l[][2] = { { "por", "Português" }, { "pob", "Português (Brasil)" }, { "pt", "Português" }, { "ptb", "Português (Brasil)" }, { "eng", "Inglês" }, { "en", "Inglês" }, { "spa", "Espanhol" }, { "es", "Espanhol" }, { "fre", "Francês" }, { "fra", "Francês" }, { "fr", "Francês" }, { "ger", "Alemão" }, { "deu", "Alemão" }, { "de", "Alemão" }, { "ita", "Italiano" }, { "it", "Italiano" }, { "jpn", "Japonês" }, { "ja", "Japonês" }, { "kor", "Coreano" }, { "ko", "Coreano" }, { "chi", "Chinês" }, { "zho", "Chinês" }, { "rus", "Russo" }, { "ara", "Árabe" } };
    for (size_t i = 0; i < sizeof l / sizeof *l; i++) if (!strcasecmp(c, l[i][0]) || (strlen(l[i][0]) == 2 && !strncasecmp(c, l[i][0], 2) && c[2] == '-')) return l[i][1];
    return c;
}
static int eh_pt(const char *c) { return !strncasecmp(c, "pt", 2) || !strcasecmp(c, "por") || !strcasecmp(c, "pob"); }
static void nome_faixa(const AVStream *s, int k, char *d, size_t n) { const AVDictionaryEntry *l = av_dict_get(s->metadata, "language", NULL, 0), *t = av_dict_get(s->metadata, "title", NULL, 0); const char *q = l && strcmp(l->value, "und") ? T(lingua(l->value)) : ""; if (t && *t->value && strcasecmp(t->value, q)) snprintf(d, n, "%s%s%.50s", q, *q ? "  ·  " : "", t->value); else if (*q) snprintf(d, n, "%s", q); else snprintf(d, n, T("Faixa %d"), k + 1); }
int player_leg_pref = -1; char player_som_pref[80];   /* a escolha feita num episodio vale para os seguintes */
static int eh_lingua(const char *c, int q) { return q == LEG_PT ? eh_pt(c) : q == LEG_EN ? !strncasecmp(c, "en", 2) : q == LEG_ES ? !strncasecmp(c, "es", 2) || !strcasecmp(c, "spa") : q == LEG_RU ? !strncasecmp(c, "ru", 2) : 0; }
static int leg_escolhe(const Player *p, const char *som) {
    const int q_ = player_leg_pref >= 0 ? player_leg_pref : ajustes.leg;
    if (q_ == LEG_NAO || !p->legs) return -1;
    const int alvo = q_ == LEG_AUTO ? idioma == EN ? LEG_EN : idioma == RU ? LEG_RU : LEG_PT : q_; if (q_ == LEG_AUTO && (!*som || eh_lingua(som, alvo))) return -1;
    int m = -1, nota = 0; for (int i = 0; i < p->legs; i++) { const char *l = p->leg_lingua[i], *t = p->leg_nome[i]; if (!eh_lingua(l, alvo) && !(alvo == LEG_PT && strcasestr(t, "portug")) && !(alvo == LEG_RU && (strcasestr(t, "russ") || strstr(t, "Русск") || strstr(t, "русск")))) continue; int q = 3 - (strcasestr(t, "forc") != NULL) * 2 + (strcasestr(t, "bra") != NULL); if (q > nota) { nota = q; m = i; } }
    return m;
}
/* o texto vem no formato ASS: nove campos, marcas entre chaves e \N para quebrar a linha */
static char *leg_limpa(const char *s, int ass) {
    if (ass) for (int k = 0; k < 8 && *s; s++) k += *s == ',';
    char *d = malloc(strlen(s) + 2), *o = d; int des = 0; while (*s) { if (*s == '{') { const char *f = strchr(s, '}'); if (!f) break; for (const char *q = s; q + 2 < f; q++) if (q[0] == '\\' && q[1] == 'p' && q[2] >= '0' && q[2] <= '9') des = q[2] != '0'; s = f + 1; continue; } char c = *s++; if (c == '\\' && (*s == 'N' || *s == 'n')) { c = '\n'; s++; } else if (c == '\\' && *s == 'h') { c = ' '; s++; } else if (c == '<' && !ass) { const char *f = strchr(s, '>'); if (f) { s = f + 1; continue; } } if (c == '\r' || des) continue; *o++ = c; }
    while (o > d && (o[-1] == '\n' || o[-1] == ' ')) o--; *o = 0; if (!*d) { free(d); return NULL; } return d;
}
static void leg_ler(Player *p, AVPacket *k) {   /* no fio da rede */
    AVStream *st = p->fmt->streams[k->stream_index]; if (!p->cleg || p->dono_leg != k->stream_index) { avcodec_free_context(&p->cleg); p->dono_leg = k->stream_index; const AVCodec *c = avcodec_find_decoder(st->codecpar->codec_id); if (!c) return; p->cleg = avcodec_alloc_context3(c); avcodec_parameters_to_context(p->cleg, st->codecpar); p->cleg->pkt_timebase = st->time_base; if (avcodec_open2(p->cleg, c, NULL) < 0) { avcodec_free_context(&p->cleg); registro("legenda sem decodificador: %s", avcodec_get_name(st->codecpar->codec_id)); return; } }
    AVSubtitle b; int ha = 0; memset(&b, 0, sizeof b); if (k->pts == AV_NOPTS_VALUE || avcodec_decode_subtitle2(p->cleg, &b, &ha, k) < 0 || !ha) return;
    double t = (double)k->pts * av_q2d(st->time_base), ini = t + b.start_display_time / 1000., fim = b.end_display_time && b.end_display_time != UINT32_MAX && b.end_display_time > b.start_display_time ? t + b.end_display_time / 1000. : 0; Leg l = { 0 }; int fig = b.num_rects == 0;
    if (!fim && k->duration > 0) fim = t + (double)k->duration * av_q2d(st->time_base);
    l.ini = ini; l.cw = p->cleg->width > 0 ? p->cleg->width : p->pv ? p->pv->width : 1920; l.ch = p->cleg->height > 0 ? p->cleg->height : p->pv ? p->pv->height : 1080;
    for (unsigned i = 0; i < b.num_rects; i++) {
        const AVSubtitleRect *r = b.rects[i];
        if (r->type == SUBTITLE_BITMAP && r->w > 0 && r->h > 0 && r->w <= 4096 && r->h <= 4096 && r->data[0] && r->data[1]) { fig = 1; if (l.nr == 4) continue; uint32_t *px = malloc((size_t)(r->w * r->h) * 4); if (!px) continue; const uint32_t *pal = (const uint32_t *)(const void *)r->data[1]; for (int y = 0; y < r->h; y++) for (int x = 0; x < r->w; x++) { int q = r->data[0][y * r->linesize[0] + x]; uint32_t c = q < r->nb_colors ? pal[q] : 0; px[y * r->w + x] = (c & 0xff00ff00u) | (c >> 16 & 255) | (c & 255) << 16; } l.r[l.nr].c = (Caixa){ r->x, r->y, r->w, r->h }; l.r[l.nr++].px = px; }
        else if (r->type == SUBTITLE_ASS || r->type == SUBTITLE_TEXT) { char *q = leg_limpa(r->type == SUBTITLE_ASS ? r->ass ? r->ass : "" : r->text ? r->text : "", r->type == SUBTITLE_ASS); if (!q) continue; if (!l.txt) l.txt = q; else { size_t n = strlen(l.txt) + strlen(q) + 2; char *j = malloc(n); snprintf(j, n, "%s\n%s", l.txt, q); free(l.txt); free(q); l.txt = j; } }
    }
    l.fim = fim > ini ? fim : ini + (fig ? 30 : 5); avsubtitle_free(&b);
    pthread_mutex_lock(&p->m); if (fig) for (int i = 0; i < p->nlg; i++) if (p->lg[i].fim > ini) p->lg[i].fim = ini;   /* a figura nova, ou a vazia, tira a anterior */
    if (l.txt || l.nr) { if (p->nlg == NLEG) { leg_solta(&p->lg[0]); memmove(p->lg, p->lg + 1, (NLEG - 1) * sizeof *p->lg); p->nlg--; } p->lg[p->nlg++] = l; } pthread_mutex_unlock(&p->m);
}
static int abrir(Player *p, int i) {
    AVDictionary *o = NULL; char t[500]; AVFormatContext *c = avformat_alloc_context(); c->interrupt_callback = (AVIOInterruptCB){ vigia, p }; p->prazo = agora() + 12;
    av_dict_set(&o, "user_agent", p->agente[0] ? p->agente : "LmkgTV/" VERSAO, 0); av_dict_set(&o, "rw_timeout", "10000000", 0); av_dict_set(&o, "reconnect", "1", 0); av_dict_set(&o, "reconnect_delay_max", "3", 0); av_dict_set(&o, "protocol_whitelist", "http,https,tcp,tls,crypto,udp,rtp,hls,data", 0);
    if (strncmp(p->end[i], "http", 4) && strncmp(p->end[i], "udp:", 4) && strncmp(p->end[i], "rtp:", 4)) { av_dict_free(&o); avformat_free_context(c); return AVERROR_PROTOCOL_NOT_FOUND; }
    if (ajustes.conferir) { snprintf(t, sizeof t, "%.480s/assets/cacert.pem", pasta_app); av_dict_set(&o, "tls_verify", "1", 0); av_dict_set(&o, "ca_file", t, 0); }
    if (p->vivo) { c->probesize = 2500000; c->max_analyze_duration = 3 * AV_TIME_BASE; } c->flags |= AVFMT_FLAG_GENPTS | AVFMT_FLAG_DISCARD_CORRUPT;
    registro("abrindo servidor %d: %s", p->serv[i] + 1, p->end[i]); int r = avformat_open_input(&c, p->end[i], NULL, &o); av_dict_free(&o); if (r < 0) return r;
    p->prazo = agora() + 15; r = avformat_find_stream_info(c, NULL); int v = av_find_best_stream(c, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0), a = av_find_best_stream(c, AVMEDIA_TYPE_AUDIO, -1, v, NULL, 0);
    if (v >= 0 && c->streams[v]->disposition & AV_DISPOSITION_ATTACHED_PIC) v = -1;
    if (v < 0 && a < 0) { avformat_close_input(&c); return r < 0 ? r : AVERROR_INVALIDDATA; }
    pthread_mutex_lock(&p->m); limpar(p); p->desde = SEM; p->fmt = c; p->sv = v; p->sa = a; p->muda = 1; avcodec_parameters_free(&p->pv); avcodec_parameters_free(&p->pa); p->faixas = 0; p->faixa = 0; p->legs = 0; p->leg = -1; p->leg_muda = 0; p->cap_ini = p->cap_fim = p->cap_final = 0; char ls[16] = "";
    for (unsigned k = 0; k < c->nb_streams; k++) { AVStream *s = c->streams[k]; if (s->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && p->faixas < 16) { const AVDictionaryEntry *z = av_dict_get(s->metadata, "language", NULL, 0); if ((int)k == a) { p->faixa = p->faixas; if (z && strcmp(z->value, "und")) COPIA(ls, z->value); } nome_faixa(s, p->faixas, p->som_nome[p->faixas], sizeof p->som_nome[0]); p->faixas_i[p->faixas++] = (int)k; }
        else if (s->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE && s->codecpar->codec_id != AV_CODEC_ID_DVB_TELETEXT && p->legs < 32) { const AVDictionaryEntry *z = av_dict_get(s->metadata, "language", NULL, 0); COPIA(p->leg_lingua[p->legs], z ? z->value : ""); nome_faixa(s, p->legs, p->leg_nome[p->legs], sizeof p->leg_nome[0]); p->legs_i[p->legs++] = (int)k; s->discard = AVDISCARD_ALL; }
        else if ((int)k != v) s->discard = AVDISCARD_ALL; }
    for (int k = 0; k < p->faixas && player_som_pref[0]; k++) if (!strcmp(p->som_nome[k], player_som_pref)) { p->faixa = k; const AVDictionaryEntry *z = av_dict_get(c->streams[p->faixas_i[k]]->metadata, "language", NULL, 0); COPIA(ls, z ? z->value : ""); break; }
    p->leg = leg_escolhe(p, ls); if (p->leg >= 0) c->streams[p->legs_i[p->leg]]->discard = AVDISCARD_DEFAULT;
    for (unsigned k = 0; k < c->nb_chapters && !p->vivo; k++) { const AVChapter *q = c->chapters[k]; const AVDictionaryEntry *z = av_dict_get(q->metadata, "title", NULL, 0); if (!z) continue; double x = (double)q->start * av_q2d(q->time_base), y = (double)q->end * av_q2d(q->time_base); if (y - x > 5 && y - x < 200 && (!strcasecmp(z->value, "op") || strcasestr(z->value, "intro") || strcasestr(z->value, "opening") || strcasestr(z->value, "abertura"))) { p->cap_ini = x; p->cap_fim = y; } else if (x > p->durac * .6 && y > p->durac - 120 && (!strcasecmp(z->value, "ed") || strcasestr(z->value, "credit") || strcasestr(z->value, "crédito") || strcasestr(z->value, "ending") || strcasestr(z->value, "encerramento") || strcasestr(z->value, "outro"))) { if (!p->cap_final) p->cap_final = x; } }
    if (v >= 0) { p->pv = avcodec_parameters_alloc(); avcodec_parameters_copy(p->pv, c->streams[v]->codecpar); p->bv = c->streams[v]->time_base; AVRational q = av_guess_frame_rate(c, c->streams[v], NULL); p->fps = q.den ? av_q2d(q) : 0; snprintf(p->codec, sizeof p->codec, "%s", avcodec_get_name(p->pv->codec_id)); }
    if (a >= 0) { p->pa = avcodec_parameters_alloc(); avcodec_parameters_copy(p->pa, c->streams[a]->codecpar); p->ba = c->streams[a]->time_base; } p->tem_som = 0; p->durac = !p->vivo && c->duration > 0 ? (double)c->duration / AV_TIME_BASE : p->durac;
    p->base = c->start_time != AV_NOPTS_VALUE ? (double)c->start_time / AV_TIME_BASE : 0; pthread_mutex_unlock(&p->m);
    registro("aberto: %s %dx%d %.2f fps, audio %s, %.0f s", p->codec, p->pv ? p->pv->width : 0, p->pv ? p->pv->height : 0, p->fps, p->pa ? avcodec_get_name(p->pa->codec_id) : "nenhum", c->duration > 0 ? (double)c->duration / AV_TIME_BASE : 0); if (p->legs) registro("%d legendas, em uso: %s", p->legs, p->leg >= 0 ? p->leg_nome[p->leg] : "nenhuma"); return 0;
}
static void pular_ja(Player *p, double t) {   /* t: segundos desde o comeco */
    int64_t a = (int64_t)((t + p->base) * AV_TIME_BASE); p->prazo = agora() + 15; int r = avformat_seek_file(p->fmt, -1, INT64_MIN, a, a + 5 * AV_TIME_BASE, 0); pthread_mutex_lock(&p->m); if (r >= 0) { limpar(p); p->desde = t + p->base; p->muda = 0; if (p->estado != PAUSADO) mudar(p, CARREGANDO); } else registro("nao deu para pular"); pthread_mutex_unlock(&p->m);
}
static void *fio_leitor(void *x) {
    Player *p = x; AVPacket *k = av_packet_alloc(); int falhas = 0, seguidas = 0; double retoma = p->inicio; char e[120]; int tentou = 0;
    while (!atomic_load(&p->sair)) {
        if (!p->fmt) {
            int r = abrir(p, p->i_end);
            if (r < 0) {
                if (atomic_load(&p->sair)) break;
                const char *m = explica(r, e, sizeof e); registro("falhou: %s", m); pthread_mutex_lock(&p->m); snprintf(p->msg, sizeof p->msg, "%s", m); pthread_mutex_unlock(&p->m);
                int rede = r == AVERROR_EXIT || r == AVERROR(ETIMEDOUT) || r == AVERROR(ECONNREFUSED) || r == AVERROR(EHOSTUNREACH) || r == AVERROR(EIO), s = p->serv[p->i_end];
                /* servidor fora do ar: o .m3u8 dele tambem nao vai abrir, passa ao proximo servidor */
                do { p->i_end = (p->i_end + 1) % p->n_end; tentou++; } while (rede && tentou < p->n_end && p->serv[p->i_end] == s);
                if (tentou >= p->n_end) { tentou = 0; if (!p->abriu || ++falhas >= 3) { pthread_mutex_lock(&p->m); mudar(p, FALHOU); pthread_mutex_unlock(&p->m); break; } for (int i = 0; i < 20 && !atomic_load(&p->sair); i++) usleep(100000); }
                continue;
            }
            tentou = 0; p->abriu = 1; pthread_mutex_lock(&p->m); if (p->estado != PAUSADO) mudar(p, CARREGANDO); p->msg[0] = 0; pthread_mutex_unlock(&p->m);
            if (retoma > 1 && !p->vivo) { pular_ja(p, retoma); pthread_mutex_lock(&p->m); p->muda = 1; pthread_mutex_unlock(&p->m); } retoma = 0; seguidas = 0;
        }
        pthread_mutex_lock(&p->m); if (p->leg_muda) { p->leg_muda = 0; for (int i = 0; i < p->legs; i++) p->fmt->streams[p->legs_i[i]]->discard = i == p->leg ? AVDISCARD_DEFAULT : AVDISCARD_ALL; } pthread_mutex_unlock(&p->m);
        if (p->pula_sim) { pthread_mutex_lock(&p->m); double t = p->pula; p->pula_sim = 0; pthread_mutex_unlock(&p->m); pular_ja(p, t); }
        pthread_mutex_lock(&p->m); const double q0 = p->vivo ? 20 : 240; int cheio = p->v.bytes + p->a.bytes > (p->vivo ? 96 << 20 : memoria(1)) || ((p->sv < 0 || p->v.dur > q0) && (p->sa < 0 || p->a.dur > q0)) || p->v.dur > q0 * 2; if (cheio || p->acabou) { espera(p, 50); pthread_mutex_unlock(&p->m); continue; } pthread_mutex_unlock(&p->m);
        p->prazo = agora() + 12; int r = av_read_frame(p->fmt, k);
        if (r == AVERROR(EAGAIN)) { usleep(5000); continue; }
        if (r < 0) {
            if (atomic_load(&p->sair)) break;
            if (!p->vivo && (r == AVERROR_EOF || avio_feof(p->fmt->pb))) { double d = p->fmt->duration > 0 ? (double)p->fmt->duration / AV_TIME_BASE : 0; pthread_mutex_lock(&p->m); double c = relogio(p); pthread_mutex_unlock(&p->m); if (d <= 0 || c == SEM || c - p->base > d - 90 || p->v.dur + 5 + c - p->base > d) { pthread_mutex_lock(&p->m); p->acabou = 1; pthread_mutex_unlock(&p->m); continue; } }
            /* caiu no meio: o mesmo servidor de novo e, se insistir, o proximo */
            registro("a transmissao caiu: %s", explica(r, e, sizeof e)); pthread_mutex_lock(&p->m); double c = relogio(p); retoma = !p->vivo && c != SEM ? c - p->base : 0; snprintf(p->msg, sizeof p->msg, "A transmissão caiu. Reconectando..."); pthread_mutex_unlock(&p->m);
            avcodec_free_context(&p->cleg); avformat_close_input(&p->fmt); if (++seguidas > 1 || r == AVERROR_EXIT) { int s = p->serv[p->i_end]; for (int i = 0; i < p->n_end; i++) { p->i_end = (p->i_end + 1) % p->n_end; if (p->serv[p->i_end] != s) break; } } usleep(300000); if (++falhas > 30) { pthread_mutex_lock(&p->m); mudar(p, FALHOU); pthread_mutex_unlock(&p->m); break; } seguidas = seguidas > 1 ? 0 : seguidas; continue;
        }
        if (p->leg >= 0 && k->stream_index == p->legs_i[p->leg]) { leg_ler(p, k); av_packet_unref(k); continue; }
        pthread_mutex_lock(&p->m); int fx = p->faixas ? p->faixas_i[p->faixa] : -1; if (fx != p->sa && fx >= 0) { p->sa = fx; avcodec_parameters_copy(p->pa, p->fmt->streams[fx]->codecpar); p->ba = p->fmt->streams[fx]->time_base; esvazia(&p->a); }
        AVPacket *q = NULL; if (k->stream_index == p->sv) { q = av_packet_alloc(); av_packet_move_ref(q, k); poe(&p->v, q, p->bv); } else if (k->stream_index == p->sa) { q = av_packet_alloc(); av_packet_move_ref(q, k); poe(&p->a, q, p->ba); } else av_packet_unref(k);
        if (q) pthread_cond_broadcast(&p->c);
        pthread_mutex_unlock(&p->m); if (++seguidas > 3000) { falhas = 0; seguidas = 0; }
    }
    av_packet_free(&k); if (p->fmt) { p->prazo = agora() + 2; avformat_close_input(&p->fmt); } avcodec_free_context(&p->cleg); return NULL;
}

/* ======================================= para a tela */
static void fala(void *x, int n, const char *f, va_list v) { if (n > AV_LOG_ERROR) return; static double ult; static int q; double t = agora(); if (t - ult > 5) { ult = t; q = 0; } if (++q > 8) return; char b[700]; int pre = 1; av_log_format_line(x, n, f, v, b, sizeof b, &pre); registro("ffmpeg: %s", b); }
Player *player_abrir(const Fonte *f, int tipo, const Item *i, double de, uint64_t serie) {
    static int uma; if (!uma) { uma = 1; av_log_set_callback(fala); avformat_network_init(); }
    Player *p = calloc(1, sizeof *p); p->n_end = fonte_enderecos(f, tipo, i, p->end, p->serv, LINKS * 2); p->n_serv = i->url ? 1 : f->n; p->vivo = tipo == VIVO; p->leg = -1; if (i->quando) p->durac = i->minutos * 60.; if (serie && ajustes.intro != INTRO_NAO) p->ab = ab_abrir(serie, i->chave, 0); if (serie && ajustes.final != INTRO_NAO) p->abf = ab_abrir(serie, i->chave, 1); p->inicio = de; COPIA(p->agente, f->agente); p->sv = p->sa = -1; p->som = malloc(ANEL * 4); p->serie = 1; p->sf = -1; p->desde = SEM; p->ult = av_frame_alloc();
    pthread_mutex_init(&p->m, NULL); pthread_cond_init(&p->c, NULL); if (!p->n_end) { p->estado = FALHOU; snprintf(p->msg, sizeof p->msg, "A lista não tem endereço para este canal"); }
    fio_junto(&p->tv, fio_video, p); fio_junto(&p->ta, fio_audio, p); fio_junto(&p->leitor, fio_leitor, p); pthread_mutex_lock(&msom); atomic_store(&tocando_, p); pthread_mutex_unlock(&msom); return p;
}
static void *enterrar(void *x) {   /* fora do fio da tela: a rede pode demorar a soltar */
    Player *p = x; pthread_join(p->leitor, NULL); pthread_join(p->tv, NULL); pthread_join(p->ta, NULL); pthread_mutex_lock(&p->m); limpar(p); pthread_mutex_unlock(&p->m); avcodec_parameters_free(&p->pv); avcodec_parameters_free(&p->pa); av_frame_free(&p->ult); av_frame_free(&p->saida); av_free(p->nitido); sws_freeContext(p->sws); pthread_mutex_destroy(&p->m); pthread_cond_destroy(&p->c); ab_solta(p->ab); ab_solta(p->abf); free(p->som); free(p); return NULL;
}
void player_fechar(Player *p) { if (!p) return; ab_guardar(p->ab); ab_guardar(p->abf);   /* ja: o proximo episodio vai ler */
    pthread_mutex_lock(&msom); if (atomic_load(&tocando_) == p) atomic_store(&tocando_, NULL); pthread_mutex_unlock(&msom); atomic_store(&p->sair, 1); pthread_cond_broadcast(&p->c); if (fio(enterrar, p)) enterrar(p); }
static void nada(void *o, uint8_t *d) { (void)o; (void)d; }
/* realca os contornos no brilho, antes de mudar o tamanho. So em 8 bits e ate 1080p: acima disso a imagem ja encolhe */
static void nitidez(Player *p, AVFrame *e, const AVFrame *f) {
    if (!ajustes.nitidez || p->nivel_q > 1 || f->width > 1920 || f->height > 1088 || f->width < 16 || f->height < 16 || (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P && f->format != AV_PIX_FMT_YUV422P)) return;
    const int w = f->width, h = f->height, s = f->linesize[0], k = ajustes.nitidez == 1 ? 10 : 20; if (s < w) return;
    size_t n = (size_t)s * (size_t)h; if (n > p->nitido_cap) { av_free(p->nitido); p->nitido = av_malloc(n + 64); p->nitido_cap = p->nitido ? n : 0; if (!p->nitido) return; }
    for (int y = 0; y < h; y++) {
        const uint8_t *restrict a = f->data[0] + y * s, *restrict c = y ? a - s : a, *restrict b = y < h - 1 ? a + s : a; uint8_t *restrict o = p->nitido + (size_t)y * (size_t)s; o[0] = a[0]; o[w - 1] = a[w - 1];
        for (int x = 1; x < w - 1; x++) { int d = 4 * a[x] - c[x] - b[x] - a[x - 1] - a[x + 1]; int r = d * k / 64; r = r > 24 ? 24 : r < -24 ? -24 : r; r += a[x]; o[x] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r); }
    }
    e->data[0] = p->nitido;
}
static void pintar(Player *p, SDL_Surface *d, int formato) {
    const AVFrame *f = p->ult; if (!f->width) return;
    double ar = (double)f->width / f->height; if (f->sample_aspect_ratio.num > 0 && f->sample_aspect_ratio.den > 0) ar *= av_q2d(f->sample_aspect_ratio);
    int w = d->w, h = d->h, x = 0, y = 0; if (formato != 1) { if (ar > (double)w / h) { h = (int)(w / ar + .5) & ~1; y = (d->h - h) / 2; } else { w = (int)(h * ar + .5) & ~7; x = (d->w - w) / 2 & ~7; } }
    int fw = f->width, fh = f->height, cx = 0, cy = 0; if (formato == 2) { double q = (double)d->w / d->h; w = d->w; h = d->h; x = y = 0; if (ar > q) { fw = (int)(f->width * q / ar) & ~1; cx = (f->width - fw) / 2 & ~1; } else { fh = (int)(f->height * ar / q) & ~3; cy = (f->height - fh) / 2 & ~3; } }
    int hd = f->height > 576, cs = f->colorspace == AVCOL_SPC_BT2020_NCL ? SWS_CS_BT2020 : f->colorspace == AVCOL_SPC_BT709 || (f->colorspace == AVCOL_SPC_UNSPECIFIED && hd) ? SWS_CS_ITU709 : SWS_CS_ITU601, chave = cs * 2 + (f->color_range == AVCOL_RANGE_JPEG);
    if (!p->sws || p->sw != fw || p->sh != fh || p->sf != f->format || p->dw != w || p->dh != h || p->dx != x || p->dy != y || p->cs != chave + p->nivel_q * 100) {
        sws_freeContext(p->sws); p->sws = sws_alloc_context(); av_opt_set_int(p->sws, "srcw", fw, 0); av_opt_set_int(p->sws, "srch", fh, 0); av_opt_set_int(p->sws, "src_format", f->format, 0); av_opt_set_int(p->sws, "dstw", w, 0); av_opt_set_int(p->sws, "dsth", h, 0); av_opt_set_int(p->sws, "dst_format", AV_PIX_FMT_RGB0, 0); /* 0: o melhor; 1: bicubico simples; 2: o rapido de antes, se o processador nao der conta */
        const int cresce = w > fw + 8 || h > fh + 8; av_opt_set_int(p->sws, "sws_flags", p->nivel_q > 1 ? SWS_BILINEAR : p->nivel_q || !cresce ? SWS_BICUBIC | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INP : SWS_LANCZOS | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INP, 0); av_opt_set_int(p->sws, "threads", 10, 0);
        if (sws_init_context(p->sws, NULL, NULL) < 0) { sws_freeContext(p->sws); p->sws = NULL; registro("imagem %s sem conversor", av_get_pix_fmt_name(f->format)); return; }
        sws_setColorspaceDetails(p->sws, sws_getCoefficients(cs), f->color_range == AVCOL_RANGE_JPEG, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
        p->sw = fw; p->sh = fh; p->sf = f->format; p->dw = w; p->dh = h; p->dx = x; p->dy = y; p->cs = chave + p->nivel_q * 100;
    }
    AVFrame *e = av_frame_clone(f); if (!e) return; e->width = fw; e->height = fh; nitidez(p, e, f);
    if (cx || cy) { const AVPixFmtDescriptor *t = av_pix_fmt_desc_get(f->format); int b = t->comp[0].depth > 8 ? 2 : 1; for (int k = 0; k < 3 && e->data[k]; k++) { int sx = k ? t->log2_chroma_w : 0, sy = k ? t->log2_chroma_h : 0, n = t->comp[1].plane == t->comp[2].plane && k == 1 ? 2 : 1; e->data[k] += (cy >> sy) * e->linesize[k] + (cx >> sx) * b * n; } }
    if (!p->saida) p->saida = av_frame_alloc();
    AVFrame *o = p->saida; av_frame_unref(o); o->format = AV_PIX_FMT_RGB0; o->width = w; o->height = h; o->data[0] = (uint8_t *)d->pixels + y * d->pitch + x * 4; o->linesize[0] = d->pitch; o->buf[0] = av_buffer_create(o->data[0], (size_t)d->pitch * (size_t)h - (size_t)x * 4, nada, NULL, 0);
    if (y || x) { for (int j = 0; j < d->h; j++) { uint32_t *l = (uint32_t *)(void *)((uint8_t *)d->pixels + j * d->pitch); if (j < y || j >= y + h) for (int i = 0; i < d->w; i++) l[i] = 0xff000000u; else { for (int i = 0; i < x; i++) l[i] = 0xff000000u; for (int i = x + w; i < d->w; i++) l[i] = 0xff000000u; } } }
    sws_scale_frame(p->sws, o, e); av_frame_free(&e);
}
/* mede a pintura: se passar do que cabe entre dois quadros, desce a qualidade; a cada minuto, um resumo no registro */
static void ritmo(Player *p, double gasto) {
    double t = agora(); p->t_pinta += gasto; if (++p->n_pinta == 90) { double m = p->t_pinta / 90, q = p->passo > 0 ? p->passo : 1 / 30.; if (m > (q < .025 ? .0085 : .016) && p->nivel_q < 2) { p->nivel_q++; registro("pintura em %.1f ms: qualidade %d", m * 1000, p->nivel_q); } p->t_pinta = m * 30; p->n_pinta = 30; }
    if (!p->e_desde) p->e_desde = t; else if (t - p->e_desde > (getenv("LMKGTV_TESTE") ? 12 : 60)) { int n = p->e_certos + p->e_fora; registro("fluidez: %.1f quadros/s (video %.2f), %d fora do ritmo, %d pulados, pintura %.1f ms, tela %.2f Hz", n / (t - p->e_desde), p->fps, p->e_fora, p->e_pulados, p->t_pinta / p->n_pinta * 1000, 1 / tela_T); p->e_desde = t; p->e_certos = p->e_fora = p->e_pulados = 0; }
}
int player_quadro(Player *p, SDL_Surface *d, int formato, int de_novo) {
    AVFrame *novo = NULL; pthread_mutex_lock(&p->m); double t = agora(); double min = alvo_buf[ajustes.buffer];
    if (!p->vivo && min > 2) min = 2;
    if (p->desde > 0 && min > .6) min = .6;   /* depois de um pulo, volta logo */
    if (p->estado == CARREGANDO) {   /* espera encher antes de comecar */
        double b = p->sa >= 0 && p->a.n + p->sn ? p->a.dur + (double)p->sn / TAXA : p->v.dur; if (p->sv >= 0 && p->v.dur < b) b = p->v.dur + .3;
        if (!p->seco_em) p->seco_em = t;
        if ((p->sv < 0 || p->qn) && (p->sa < 0 || p->sn || t - p->seco_em > 3) && (b >= min || p->acabou || p->v.bytes > (48 << 20))) { p->seco_em = 0; double c = p->sn ? p->som_fim - (double)p->sn / TAXA : p->q[p->qi].pts; acertar(p, c); mudar(p, TOCANDO); if (p->pulo_em > 0) { registro("pulo para %.0f s: %s, %.2f s", c - p->base, p->pulo_mem ? "na memoria" : "pela rede", t - p->pulo_em); p->pulo_em = 0; } }
    } else if (p->estado == PAUSADO && !p->rel_ok && p->qn && p->desde > 0) { Quadro *q = &p->q[p->qi]; acertar(p, q->pts); novo = av_frame_clone(q->f); }   /* pulou parado: mostra o quadro de la */
    else if (p->estado == TOCANDO && !p->acabou && !p->v.n && !p->qn && !p->a.n && !p->sn) mudar(p, CARREGANDO);
    else if (p->estado == TOCANDO && p->acabou && !p->v.n && !p->qn && !p->sn) { p->acabou = 2; }
    /* o relogio anda uma atualizacao da tela por vez e so de leve vai atras do som: assim a cadencia dos quadros e sempre a mesma */
    double c = SEM; if (p->estado == TOCANDO && (c = relogio(p)) != SEM) { if (p->vc_n && tela_n - p->vc_n < 30) p->vc += (double)(tela_n - p->vc_n) * tela_T; else p->vc = c; double e = c - p->vc; if (fabs(e) > .045) p->vc = c; else { e *= .02; p->vc += e > .0003 ? .0003 : e < -.0003 ? -.0003 : e; } p->vc_n = tela_n; c = p->vc + tela_T; } else p->vc_n = 0;
    int tirados = 0; if (p->estado == TOCANDO) for (;;) {
        if (!p->qn) break;
        Quadro *q = &p->q[p->qi]; double falta = c == SEM ? 0 : q->pts - c;
        if (c != SEM && falta > tela_T * .5 && falta < 5) break;           /* ainda nao e a vez */
        if (falta < -5 || falta > 5) { if (!p->sn) acertar(p, q->pts); }   /* o tempo do canal saltou */
        if (!tirados++ && p->ult_n) { double g = (double)(tela_n - p->ult_n) * tela_T, w = q->pts - p->ult_pts; if (w > 0 && w < .2) { p->passo = w; if (fabs(g - w) < tela_T * .99) p->e_certos++; else p->e_fora++; } } else if (tirados > 1) p->e_pulados++;
        p->ult_pts = q->pts; p->ult_n = tela_n; av_frame_free(&novo); novo = q->f; q->f = NULL; p->qi = (p->qi + 1) % QUADROS; p->qn--; pthread_cond_broadcast(&p->c);
        if (falta > 5 || falta < -5) break;
    } else if (!p->ult->width && p->qn && p->estado == CARREGANDO) { Quadro *q = &p->q[p->qi]; novo = av_frame_clone(q->f); }   /* a primeira imagem ja aparece */
    pthread_mutex_unlock(&p->m); if (novo) { av_frame_unref(p->ult); av_frame_move_ref(p->ult, novo); av_frame_free(&novo); double a = agora(); pintar(p, d, formato); ritmo(p, agora() - a); return 1; }
    if (de_novo) { if (p->ult->width) pintar(p, d, formato); else SDL_FillRect(d, NULL, 0xff000000u); } return 0;
}
void player_situacao(Player *p, Situ *s) {
    memset(s, 0, sizeof *s); pthread_mutex_lock(&p->m); s->estado = p->estado; s->pulando = p->pulo_em > 0 && agora() - p->pulo_em < .5; s->servidor = p->n_end ? p->serv[p->i_end] : 0; s->total = p->n_serv; s->legendas = p->legs; s->legenda = p->leg; s->faixa = p->faixa; s->faixas = p->faixas; s->fim = p->acabou == 2; s->video_w = p->pv ? p->pv->width : 0; s->video_h = p->pv ? p->pv->height : 0; s->fps = p->fps; double c = relogio(p); s->pos = p->pula_sim || (c == SEM && p->desde > 0) ? p->pula : c == SEM ? 0 : c - p->base; if (s->pos < 0) s->pos = 0;
    if (!p->vivo) { const Fila *g = p->sv >= 0 ? &p->v : &p->a; if (g->a && g->z && g->a->t != SEM && g->z->t != SEM) { s->mem_ini = g->a->t - p->base; s->mem_fim = g->z->t - p->base; } }
    s->dur = !p->vivo && p->durac > 0 ? p->durac : 0; s->buffer = p->v.dur > p->a.dur ? p->v.dur : p->a.dur; COPIA(s->msg, p->msg); COPIA(s->codec, p->codec); Abertura *ab = p->ab, *abf = p->abf; double i = p->cap_ini, z = p->cap_fim, cf = p->cap_final; pthread_mutex_unlock(&p->m);
    if (s->dur > 240 && abf) { double a, b, de = s->dur - 420 > s->dur / 2 ? s->dur - 420 : s->dur / 2, r; if (cf <= 0 && ab_trecho(abf, &a, &b)) cf = de + a + 1; if (cf <= 0 && (r = ab_resto_de(abf)) > 0) cf = s->dur - r; if (cf > 0 && s->pos >= cf - .2) s->final = 1; }
    if (z <= i && !ab_trecho(ab, &i, &z)) return;
    if (s->pos >= i - .2 && s->pos < z - 3) { s->intro = 1; s->intro_fim = z - .4; }
}
void player_pausa(Player *p) { pthread_mutex_lock(&p->m); if (p->estado == TOCANDO) mudar(p, PAUSADO); else if (p->estado == PAUSADO) mudar(p, p->rel_ok && (p->sn || p->qn) ? TOCANDO : CARREGANDO); pthread_mutex_unlock(&p->m); }
/* com p->m: 1 se o ponto t (desde o comeco) ja esta na memoria; ai o pulo nao passa pela rede */
static int pular_na_memoria(Player *p, double t) {
    if (p->vivo || !p->fmt || p->leg_muda) return 0;
    const double T = t + p->base; Fila *f = p->sv >= 0 ? &p->v : &p->a; No *alvo = NULL, *som = NULL; double fim = SEM;
    for (No *n = f->a; n; n = n->prox) { if (n->t == SEM) continue; if (n->t <= T && (p->sv < 0 || n->p->flags & AV_PKT_FLAG_KEY)) alvo = n; if (n->t > fim) fim = n->t; }
    if (!alvo || (fim < T + .3 && !p->acabou)) return 0;
    if (p->sv >= 0 && p->sa >= 0) { double a0 = SEM, a1 = SEM; for (No *n = p->a.a; n; n = n->prox) { if (n->t == SEM) continue; if (a0 == SEM) a0 = n->t; a1 = n->t; if (!som && n->t >= T - .3) som = n; } if (p->a.a && (a0 > T + .1 || (a1 < T && !p->acabou))) return 0; cursor(&p->a, som, p->ba); }
    cursor(f, alvo, p->sv >= 0 ? p->bv : p->ba); for (; p->qn; p->qn--) { av_frame_free(&p->q[p->qi].f); p->qi = (p->qi + 1) % QUADROS; }
    p->sn = 0; p->serie++; p->rel_ok = 0; p->muda = 0; p->desde = T; p->pula_sim = 0; if (p->acabou) p->acabou = 1; if (p->estado != PAUSADO) mudar(p, CARREGANDO); p->seco_em = 0; pthread_cond_broadcast(&p->c); return 1;
}
static void pular_para(Player *p, double t) { p->pulo_em = agora(); p->pulo_mem = 0; if (pular_na_memoria(p, t)) { p->pula = t; p->pulo_mem = 1; return; } p->pula = t; p->pula_sim = 1; if (p->acabou) p->acabou = 0; pthread_cond_broadcast(&p->c); }
void player_pular(Player *p, double s) { pthread_mutex_lock(&p->m); double c = p->pula_sim || (!p->rel_ok && p->desde > 0) ? p->pula + p->base : relogio(p); if (!p->vivo && c != SEM) { double d = p->durac > 0 ? p->durac - 5 : 1e9; c = c - p->base + s; pular_para(p, c < 0 ? 0 : c > d ? d : c); } pthread_mutex_unlock(&p->m); }
void player_ir(Player *p, double t) { pthread_mutex_lock(&p->m); if (!p->vivo) pular_para(p, t < 0 ? 0 : t); pthread_mutex_unlock(&p->m); }
int player_faixas(Player *p, Faixa *f, int max) {
    int n = 0; pthread_mutex_lock(&p->m); for (int i = 0; i < p->faixas && n < max; i++) { f[n] = (Faixa){ 0, i, i == p->faixa, "" }; COPIA(f[n++].nome, p->som_nome[i]); }
    if (p->legs && n < max) f[n++] = (Faixa){ 1, -1, p->leg < 0, "Desligada" };
    for (int i = 0; i < p->legs && n < max; i++) { f[n] = (Faixa){ 1, i, i == p->leg, "" }; COPIA(f[n++].nome, p->leg_nome[i]); } pthread_mutex_unlock(&p->m); return n;
}
void player_escolher(Player *p, int legenda, int i) {   /* num filme, volta ao mesmo ponto: o que ja foi lido nao tinha a faixa nova */
    pthread_mutex_lock(&p->m); int muda = 0; if (legenda && i < p->legs && i != p->leg) { p->leg = i; p->leg_muda = 1; legs_limpa(p); muda = i >= 0; const char *l = i < 0 ? "" : p->leg_lingua[i]; player_leg_pref = i < 0 ? LEG_NAO : -1; for (int z = LEG_PT; i >= 0 && z <= LEG_RU; z++) if (eh_lingua(l, z)) player_leg_pref = z; } else if (!legenda && i >= 0 && i < p->faixas && i != p->faixa) { p->faixa = i; muda = 1; COPIA(player_som_pref, p->som_nome[i]); }
    double c = relogio(p); if (muda && !p->vivo && c != SEM) { p->pula = c - p->base; p->pula_sim = 1; pthread_cond_broadcast(&p->c); } pthread_mutex_unlock(&p->m);
}
double player_atraso(Player *p, double d) { pthread_mutex_lock(&p->m); p->atraso += d; if (p->atraso > 30) p->atraso = 30; if (p->atraso < -30) p->atraso = -30; double r = p->atraso; pthread_mutex_unlock(&p->m); return r; }
int player_marcar(Player *p) { pthread_mutex_lock(&p->m); double c = relogio(p); int ok = c != SEM && !p->vivo; c -= p->base; pthread_mutex_unlock(&p->m); return ok ? ab_marcar(p->ab, c) : -1; }
int player_marcar_final(Player *p) { pthread_mutex_lock(&p->m); double c = relogio(p), r = p->durac - (c - p->base); int ok = c != SEM && p->durac > 240 && r > 3 && r < p->durac * .4; pthread_mutex_unlock(&p->m); if (!ok || !p->abf) return -1; ab_resto(p->abf, r); registro("creditos marcados: %.0f s antes do fim", r); return 0; }
void player_legenda(Player *p, int base) {   /* por cima do quadro ja pintado */
    char t[1200] = ""; size_t o = 0; pthread_mutex_lock(&p->m); double c = relogio(p); if (c == SEM || p->leg < 0) { pthread_mutex_unlock(&p->m); return; } c -= p->atraso;
    for (int i = 0; i < p->nlg; i++) {
        const Leg *l = &p->lg[i]; if (c < l->ini || c >= l->fim) continue;
        if (l->txt && o < sizeof t - 2) { o += (size_t)snprintf(t + o, sizeof t - o, "%s%s", o ? "\n" : "", l->txt); if (o >= sizeof t) o = sizeof t - 1; }
        int dw = p->dw ? p->dw : 1920, dh = p->dh ? p->dh : 1080; for (int k = 0; k < l->nr; k++) { Caixa r = l->r[k].c; int y = p->dy + r.y * dh / l->ch, h = r.h * dh / l->ch; if (base < 900 && y + h > base) y = base - h; figura(l->r[k].px, r.w, r.h, (Caixa){ p->dx + r.x * dw / l->cw, y, r.w * dw / l->cw, h }); }
    }
    pthread_mutex_unlock(&p->m); if (!t[0]) return;
    /* as linhas largas demais quebram; no maximo 6 */
    int f = LG0 + ajustes.leg_tam, n = 0, a = altura(f); static char v[6][400]; char *r = t, *l; while ((l = strsep(&r, "\n")) && n < 6) {
        while (*l && n < 6) { if (largura(f, l) <= 1640 || strlen(l) < 8) { snprintf(v[n++], sizeof v[0], "%s", l); break; } size_t k = strlen(l), bom = 0; char b[400]; for (size_t z = 1; z < k && z < sizeof b - 1; z++) if (l[z] == ' ') { snprintf(b, sizeof b, "%.*s", (int)z, l); if (bom && largura(f, b) > 1640) break; bom = z; } if (!bom) { snprintf(v[n++], sizeof v[0], "%s", l); break; } snprintf(v[n++], sizeof v[0], "%.*s", (int)bom, l); l += bom; while (*l == ' ') l++; }
    }
    int y = base - n * (a + 2); for (int i = 0; i < n; i++, y += a + 2) { if (ajustes.leg_fundo) { int w = largura(f, v[i]); if (w) caixa(960 - w / 2 - 18, y - 1, w + 36, a + 4, 0, 0xff000000u, 170); } texto_contorno(f, 960, y, v[i]); }
}
