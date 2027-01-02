import urllib.request as R,json,urllib.parse as U,time
b='http://127.0.0.1:8095'
def p(u,**k): return json.loads(R.urlopen(R.Request(b+u,U.urlencode(k).encode()),timeout=5).read())
for _ in range(100):
    try: n=len(R.urlopen(b+'/').read()); break
    except Exception: time.sleep(.5)
time.sleep(1); print('pagina',n); print(p('/listas',pin='00000')); pin=open('/tmp/pin').read().strip(); print(p('/listas',pin=pin)); print(p('/salvar',pin=pin,tipo='xtream',nome='',usuario='',senha='',links='http://x'))
print(p('/salvar',pin=pin,tipo='m3u',nome='Aberta "TV"',links='http://127.0.0.1:9301/nada.m3u\nhttp://127.0.0.1:9303/lista.m3u'))
