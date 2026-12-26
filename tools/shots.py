"""Contact sheet of simulator screenshots: python3 tools/shots.py SHOT_DIR OUT.png (needs Pillow)."""
import sys,glob
from PIL import Image
fs=sorted(glob.glob(sys.argv[1]+'/*.raw')); W,H=240,135; s=2; cols=3
ims=[]
for f in fs:
    d=open(f,'rb').read(); im=Image.new('RGB',(W,H)); px=im.load()
    for i in range(W*H):
        v=d[2*i]|d[2*i+1]<<8; px[i%W,i//W]=((v>>11)*255//31,(v>>5&63)*255//63,(v&31)*255//31)
    ims.append(im.resize((W*s,H*s),0))
rows=(len(ims)+cols-1)//cols
o=Image.new('RGB',(cols*(W*s+8),rows*(H*s+8)),(70,90,120))
for i,im in enumerate(ims): o.paste(im,((i%cols)*(W*s+8)+4,(i//cols)*(H*s+8)+4))
o.save(sys.argv[2])
