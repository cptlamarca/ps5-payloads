import glob,sys
from PIL import Image
f=sorted(glob.glob('/tmp/fotos/*.bmp')); c=2; W=960; H=540; o=Image.new('RGB',(W*c,H*((len(f)+c-1)//c)))
for k,x in enumerate(f): o.paste(Image.open(x).convert('RGB').resize((W,H),3),(k%c*W,k//c*H))
o.save('/tmp/folha.png'); print(len(f))
