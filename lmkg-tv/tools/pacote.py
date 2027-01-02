import os,struct,sys,zlib
b=sys.argv[1]; o=open(sys.argv[2],'wb'); l=[]
for d,_,a in os.walk(b): l+=[os.path.relpath(os.path.join(d,n),b) for n in a]
for n in sorted(l,key=lambda x:(x=='eboot.bin',x)):   # o eboot.bin por ultimo
    d=open(os.path.join(b,n),'rb').read(); c=zlib.compress(d,9); k=n.encode(); o.write(struct.pack('<IIIII',len(k),0o755 if n.endswith(('.bin','.prx')) and '/icones' not in n else 0o644,len(d),len(c),zlib.crc32(d))+k+c)
