#include "tv.h"
static void vazio(const char **p, const char *f) { while (*p < f && (**p == ' ' || **p == '\n' || **p == '\r' || **p == '\t' || **p == ',' || **p == ':')) ++*p; }
static int hexa(const char *p, const char *f, unsigned *v) { *v = 0; if (f - p < 4) return 0; for (int i = 0; i < 4; i++) { char c = p[i]; int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; if (d < 0) return 0; *v = *v * 16 + (unsigned)d; } return 1; }
static const char *cadeia(Arena *a, const char **p, const char *f) {
    const char *i = ++*p; while (*p < f && **p != '"') *p += **p == '\\' ? 2 : 1;
    if (*p >= f) { *p = f; return NULL; }
    const char *e = *p; ++*p; char *d = arena(a, (size_t)(e - i) + 1), *o = d;
    while (i < e) {
        if (*i != '\\') { *o++ = *i++; continue; }
        char c = i[1]; i += 2; unsigned u, v;
        if (c == 'n' || c == 't' || c == 'r') *o++ = ' ';
        else if (c == 'u' && hexa(i, e, &u)) {
            i += 4; if (u >= 0xd800 && u < 0xdc00 && e - i >= 6 && i[0] == '\\' && i[1] == 'u' && hexa(i + 2, e, &v) && v >= 0xdc00 && v < 0xe000) { u = 0x10000 + ((u - 0xd800) << 10) + (v - 0xdc00); i += 6; }
            if (!u || (u >= 0xd800 && u < 0xe000)) continue;
            if (u < 0x80) *o++ = (char)u; else if (u < 0x800) { *o++ = (char)(0xc0 | u >> 6); *o++ = (char)(0x80 | (u & 63)); }
            else if (u < 0x10000) { *o++ = (char)(0xe0 | u >> 12); *o++ = (char)(0x80 | (u >> 6 & 63)); *o++ = (char)(0x80 | (u & 63)); }
            else { *o++ = (char)(0xf0 | u >> 18); *o++ = (char)(0x80 | (u >> 12 & 63)); *o++ = (char)(0x80 | (u >> 6 & 63)); *o++ = (char)(0x80 | (u & 63)); }
        } else if (c == '"' || c == '\\' || c == '/') *o++ = c;
    }
    *o = 0; return d;
}
static Json *valor(Arena *a, const char **p, const char *f, int nivel) {
    vazio(p, f); if (*p >= f || nivel > 40) return NULL;
    Json *j = arena(a, sizeof *j); char c = **p;
    if (c == '"') { j->tipo = 's'; return (j->txt = cadeia(a, p, f)) ? j : NULL; }
    if (c == '{' || c == '[') {
        char fim = c == '{' ? '}' : ']'; Json **u = &j->filho; j->tipo = c; j->txt = ""; ++*p;
        for (;;) {
            vazio(p, f); if (*p >= f) return NULL;
            if (**p == fim) { ++*p; return j; }
            const char *k = NULL; if (c == '{') { if (**p != '"' || !(k = cadeia(a, p, f))) return NULL; }
            Json *v = valor(a, p, f, nivel + 1); if (!v) return NULL;
            v->chave = k; *u = v; u = &v->irmao;
        }
    }
    const char *i = *p; while (*p < f && !strchr(",]} \n\r\t", **p)) ++*p;
    if (*p == i) return NULL;
    j->tipo = (*i == '-' || (*i >= '0' && *i <= '9')) ? 'n' : *i == 't' ? 't' : *i == 'f' ? 'f' : '0';
    j->txt = j->tipo == '0' ? "" : arena_txt(a, i, (size_t)(*p - i)); return j;
}
Json *json_ler(Arena *a, const char **p, const char *fim) { return valor(a, p, fim, 0); }
/* alguns servidores mandam {"0":{...},"1":{...}} no lugar da lista */
int json_lista(const char **p, const char *fim) { if (fim - *p >= 3 && !memcmp(*p, "\xef\xbb\xbf", 3)) *p += 3; vazio(p, fim); if (*p >= fim || (**p != '[' && **p != '{')) return 0; ++*p; return 1; }
Json *json_item(Arena *a, const char **p, const char *fim) {
    vazio(p, fim); if (*p >= fim || **p == ']' || **p == '}') return NULL;
    const char *q = *p; if (*q == '"') { const char *c = q; if (!cadeia(a, &c, fim)) return NULL; while (c < fim && (*c == ' ' || *c == '\n')) c++; if (c < fim && *c == ':') *p = c + 1; }
    return valor(a, p, fim, 1);
}
const Json *json_de(const Json *o, const char *k) { if (o && o->tipo == '{') for (const Json *j = o->filho; j; j = j->irmao) if (!strcmp(j->chave, k)) return j; return NULL; }
const char *json_txt(const Json *o, const char *k) { const Json *j = json_de(o, k); return j && j->txt ? j->txt : ""; }
long long json_num(const Json *o, const char *k, long long v) { const char *t = json_txt(o, k); char *f; long long r = strtoll(t, &f, 10); return f == t ? v : r; }
