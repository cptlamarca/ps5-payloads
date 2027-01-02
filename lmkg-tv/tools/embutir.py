import sys
d=open(sys.argv[1],'rb').read(); n='pagina_html'
open(sys.argv[2],'w').write('/* gerado de pagina.html */\nstatic const unsigned char %s[] = {%s};\nstatic const unsigned int %s_len = %d;\n'%(n,','.join(map(str,d)),n,len(d)))
