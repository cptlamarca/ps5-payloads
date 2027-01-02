"""Lista os textos que aparecem na tela e confere se todos tem traducao em src/idiomas.c.
uso: textos.py            lista
     textos.py confere    lista so os que faltam; termina com erro se faltar algum"""
import re,sys
FORA=set('registro getenv strcmp strncmp strcasecmp strncasecmp strcasestr strstr av_dict_set av_dict_get av_opt_set_int av_opt_set json_txt json_num json_de json_lista campo sscanf fopen ler_arquivo marcas_ler meu SDL_SetHint etapa atributo parametro avfilter_get_by_name avfilter_graph_create_filter embaralha sceNetPoolCreate'.split())
TOK=re.compile(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)+\'|[A-Za-z_]\w*|\s+|.',re.S)
def textos(arqs):
    r=[]
    for a in arqs:
        s=re.sub(r'(?m)^#(?!define C).*$','',open(a).read()); pilha=[]; ant=''; junta=None
        def fecha():
            nonlocal junta
            if junta is not None and not any(p in FORA for p in pilha):
                t=junta; p=re.sub(r'%[-+.0-9*]*(?:ll|l|z)?[a-zA-Z]','',t)
                if re.search(r'[A-Za-zÀ-ú]{2}',p) and t not in r: r.append(t)
            junta=None
        for m in TOK.finditer(s):
            t=m.group(0)
            if t.isspace() or t.startswith('/*') or t.startswith('//'): continue
            if t[0]=='"': junta=(junta or '')+t[1:-1]; continue
            if t!='VERSAO' or junta is None: fecha()
            if t=='(': pilha.append(ant)
            elif t==')' and pilha: pilha.pop()
            ant=t
    return r
if __name__=='__main__':
    t=textos(['src/%s.c'%x for x in ('main','player','fontes','web','pessoal')])
    if len(sys.argv)<2: print('\n'.join(t)); sys.exit()
    ig=set(l.rstrip('\n') for l in open('tools/textos-fora.txt')); d=open('src/idiomas.c').read(); f=[x for x in t if x not in ig and '{ "%s",'%x not in d]; print('\n'.join('falta: '+x for x in f) or 'tudo traduzido: %d textos'%len([x for x in t if x not in ig])); sys.exit(bool(f))
