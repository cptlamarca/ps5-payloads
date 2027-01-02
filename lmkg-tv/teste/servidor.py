import http.server,json,base64,time,sys,threading,os,io,random,urllib.parse as U
from PIL import Image,ImageDraw,ImageFont
D=os.path.dirname(os.path.abspath(__file__))+'/midia/'; F='/usr/share/fonts/opentype/inter/Inter-ExtraBold.otf'
def capa(t,w,h,n):
    random.seed(n); c1=[random.randint(20,200) for _ in 'rgb']; c2=[random.randint(20,120) for _ in 'rgb']; i=Image.new('RGB',(w,h)); p=i.load()
    for y in range(h):
        for x in range(0,w): p[x,y]=tuple(int(a+(b-a)*(x/w*.4+y/h*.6)) for a,b in zip(c1,c2))
    d=ImageDraw.Draw(i)
    for k in range(4): x,y,r=random.randint(0,w),random.randint(0,h),random.randint(w//8,w//3); d.ellipse((x-r,y-r,x+r,y+r),outline=(255,255,255),width=4)
    f=ImageFont.truetype(F,w//9); d.text((w/2,h*.8),t,font=f,anchor='mm',fill='white'); b=io.BytesIO(); i.save(b,'JPEG'); return b.getvalue()
def logo(n): i=Image.new('RGBA',(300,200)); d=ImageDraw.Draw(i); d.rounded_rectangle((20,40,280,160),30,fill=(60+n*37%190,80+n*71%170,200-n*29%150,255)); d.text((150,100),'C%d'%n,font=ImageFont.truetype(F,70),anchor='mm',fill='white'); b=io.BytesIO(); i.save(b,'PNG'); return b.getvalue()
NC=['Notícias','Esportes','Filmes e Séries 24h','Infantil','Documentários','XXX Adultos +18']; NF=['Ação','Comédia','Drama','Terror','Lançamentos 2026']; NS=['SERIES | DRAMA','Animação','Novelas']
B='http://127.0.0.1:%d'
def mk(port):
    b=B%port
    live=[dict(num=i+1,name=('Canal %d HD'%(i+1)) if i else 'Notícias da Manhã HD 📺',stream_id=100+i,stream_icon=b+'/logo/%d.png'%i,category_id=str(i%6+1),tv_archive=int(i%2==0),tv_archive_duration='3') for i in range(60)]
    vod=[dict(num=i+1,name='Filme de Teste %d: A Aventura'%(i+1),stream_id=str(1000+i),stream_icon=b+'/capa/%d.jpg'%i,category_id=str(i%5+1),rating='%.1f'%(5+i%5),added=str(1760000000+i*9999),container_extension='mkv' if i==0 else 'mp4') for i in range(int(os.environ.get('NVOD','400')))]
    ser=[dict(num=i+1,name=['Coração do Sertão','Rota 7','Os Guardiões'][i%3]+' %d'%(i+1),series_id=3000+i,cover=b+'/capa/%d.jpg'%(900+i),plot='Uma família volta à fazenda e descobre um segredo guardado há trinta anos. Agora precisa escolher entre a verdade e a paz.',genre='Drama, Família',releaseDate='2026-03-01',rating='8',last_modified=str(1770000000+i*777),backdrop_path=[b+'/pano/%d.jpg'%i],category_id=str(i%3+1)) for i in range(40)]
    return live,vod,ser
class S(http.server.BaseHTTPRequestHandler):
    protocol_version='HTTP/1.1'
    def log_message(s,*a): open('/tmp/acessos.txt','a').write('%d %s %s\n'%(s.server.server_port,s.path,s.headers.get('Range','')))
    def j(s,o): s.m(json.dumps(o).encode(),'application/json')
    def m(s,b,t,st=200): s.send_response(st); s.send_header('Content-Type',t); s.send_header('Content-Length',str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_GET(s):
        s.log_message(); u=U.urlparse(s.path); q={k:v[0] for k,v in U.parse_qs(u.query).items()}; P=s.server.server_port; p=u.path.split('/')
        if u.path=='/player_api.php':
            if q.get('username')!='jo ao@x' or q.get('password')!='s&nh#a': return s.j({'user_info':{'auth':0}})
            a=q.get('action'); l,v,r=mk(P)
            if not a: return s.j({'user_info':{'auth':1,'status':'Active','exp_date':'1830000000','max_connections':'2'},'server_info':{}})
            if a=='get_live_categories': return s.j([dict(category_id=str(i+1),category_name=n) for i,n in enumerate(NC)])
            if a=='get_vod_categories': return s.j([dict(category_id=str(i+1),category_name=n) for i,n in enumerate(NF)])
            if a=='get_series_categories': return s.j([dict(category_id=str(i+1),category_name=n) for i,n in enumerate(NS)])
            if a=='get_live_streams': return s.j(l)
            if a=='get_vod_streams': return s.j(v)
            if a=='get_series': return s.j(r)
            if a=='get_short_epg':
                t=int(time.time())//1800*1800-1800; n=int(q['stream_id']); e=[]
                for i in range(6): d=1800*(1+(n+i)%3); e.append(dict(title=base64.b64encode(('Programa %d do canal'%(i+1)).encode()).decode(),start_timestamp=str(t),stop_timestamp=str(t+d))); t+=d
                return s.j({'epg_listings':e if n%5!=4 else []})
            if a=='get_simple_data_table':
                t=int(time.time())//3600*3600+1800; e=[]
                for i in range(80): t0=t-3600*(i+1)+(3600 if i==0 else 0)-(0 if i else 0); e.append(dict(title=base64.b64encode(('Jornal das %d, edição %d'%(time.localtime(t0).tm_hour,i)).encode()).decode(),start=time.strftime('%Y-%m-%d %H:%M:%S',time.localtime(t0)),start_timestamp=str(t0),stop_timestamp=str(t0+3600),has_archive=1))
                return s.j({'epg_listings':e[::-1]})
            if a=='get_vod_info': return s.j({'info':{'plot':'Um grupo improvável precisa atravessar o país em uma noite. Nada sai como planejado, e a cada parada a história fica mais estranha.','genre':'Aventura','duration':'02:30:00','rating':'7.4','releasedate':'2025-10-10','backdrop_path':[B%P+'/pano/%s.jpg'%q['vod_id']]}})
            if a=='get_series_info': return s.j({'episodes':{str(t):[dict(id=str(5000+t*100+e),episode_num=e,title='O começo de tudo, parte %d'%e,container_extension='mp4',season=t,info={'movie_image':B%P+'/capa/%d.jpg'%(t*50+e)}) for e in range(1,9)] for t in (1,2)}})
        if p[1]=='capa': return s.m(capa('Capa %s'%p[2][:-4],300,450,int(p[2][:-4])),'image/jpeg')
        if p[1]=='pano': return s.m(capa('',1280,720,int(p[2][:-4])+7),'image/jpeg')
        if p[1]=='logo': return s.m(logo(int(p[2][:-4])),'image/png')
        if p[1]=='lista.m3u':
            return s.m(('#EXTM3U\n'+''.join('#EXTINF:-1 tvg-logo="%s/logo/%d.png" group-title="%s",Aberto %d, ao vivo\n%s/live/a/b/%d.ts\n'%(B%P,i,NC[i%2],i,B%P,100+i) for i in range(10))+'#EXTINF:-1 group-title="Cinema",Filme solto\n%s/movie/a/b/1.mp4\n'%(B%P)).encode(),'audio/x-mpegurl')
        if p[1] in('timeshift','streaming'):
            if p[1]=='timeshift' and P==9302: return s.m(b'nao','text/plain',404)
            p=['','movie','','','tempo']
        if p[1]=='live':
            if P==9302 and '/101.' in s.path: return s.m(b'nao','text/plain',404)
            if s.path.endswith('m3u8'): return s.m(b'nao','text/plain',404)
            d=open(D+('i.ts' if '/102.' in s.path else 'a.ts'),'rb').read(); dur=20 if '/102.' in s.path else 40; s.send_response(200); s.send_header('Content-Type','video/mp2t'); s.send_header('Connection','close'); s.end_headers(); t0=time.time()-4; n=0; r=len(d)/dur
            try:
                while True:
                    if P==9302 and '/103.' in s.path and time.time()-t0>10: s.close_connection=True; s.connection.close(); return
                    k=min(65536,len(d)-n%len(d)); s.wfile.write(d[n%len(d):n%len(d)+k]); n+=k
                    while n/r>time.time()-t0: time.sleep(.01)
            except Exception: s.close_connection=True; return
        if p[1] in('movie','series'):
            time.sleep(float(os.environ.get('LENTO','0'))); q=p[-1]; n={'1000.mkv':'leg.mkv','5101.mp4':'ep1.mp4','5102.mp4':'ep2.mp4','5103.mp4':'ep3.mp4','5104.mp4':'ep4.mp4','tempo':'a.ts'}.get(q,'f.mp4'); d=open(D+n,'rb').read(); a,z=0,len(d)-1; R=s.headers.get('Range')
            if R: x=R.split('=')[1].split('-'); a=int(x[0]); z=int(x[1]) if x[1] else z
            s.send_response(206 if R else 200); s.send_header('Content-Type','video/mp4'); s.send_header('Accept-Ranges','bytes'); s.send_header('Content-Length',str(z-a+1))
            if R: s.send_header('Content-Range','bytes %d-%d/%d'%(a,z,len(d)))
            s.end_headers()
            try: s.wfile.write(d[a:z+1])
            except Exception: s.close_connection=True
            return
        s.m(b'nada','text/plain',404)
v=[]
for P in map(int,sys.argv[1:]): h=http.server.ThreadingHTTPServer(('127.0.0.1',P),S); h.daemon_threads=True; threading.Thread(target=h.serve_forever,daemon=True).start()
time.sleep(1e6)
