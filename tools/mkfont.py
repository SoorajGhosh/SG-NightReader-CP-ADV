"""Regenerates main/font_latin.h: Shinonome 6x12 Latin plus narrow book punctuation.

Usage: python3 tools/mkfont.py BDF_DIR
BDF_DIR holds shnm6x12a.bdf and shnmk12.bdf. On Ubuntu: get them from the
xfonts-shinonome package (.pcf.gz files) with zcat and pcf2bdf.
make_jpfont.py is from cardputer-adv-pocketjs (MIT, (c) 2026 dj-oyu).
"""
import os
import sys
import make_jpfont as m

BDF = sys.argv[1]
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "main", "font_latin.h")
a,_,g=m.parse_bdf(os.path.join(BDF, 'shnm6x12a.bdf'))
T={e:(6,m.place(b,r,a,12,12)) for e,b,r in g if 0x20<=e<=0x7e or 0xa1<=e<=0xff}
_,_,k=m.parse_bdf(os.path.join(BDF, 'shnmk12.bdf')); K={}
for e,b,r in k:
    c=m.jis_to_unicode(e)
    if c: K[c]=(12,m.place(b,r,a,12,12))
for c in '◆♥†◇○●★☆♪※→←↑↓×÷'+''.join(map(chr,range(0x391,0x3ca))):
    if ord(c) in K and ord(c) not in T: T[ord(c)]=K[ord(c)]
def put(cp,adv,rows):
    c=[0]*12
    for y,s in rows.items():
        for x,ch in enumerate(s):
            if ch=='#': c[y]|=1<<(11-x)
    T[cp]=(adv,c)
put(0xa0,6,{})
put(0x2018,4,{1:'.#',2:'#.',3:'##'}); put(0x2019,4,{1:'##',2:'.#',3:'#.'})
put(0x201c,6,{1:'.#..#',2:'#..#.',3:'##.##'}); put(0x201d,6,{1:'##.##',2:'.#..#',3:'#..#.'})
put(0x2022,6,{5:'.###.',6:'.###.',7:'.###.'}); put(0x2026,8,{9:'#..#..#'})
put(0x2013,7,{6:'######'}); put(0x2014,12,{6:'###########'}); put(0x2009,3,{}); put(0x200b,0,{}); put(0xfeff,0,{})
T[0x2010]=T[0x2011]=T[0x2212]=T[ord('-')]; T[0x2032]=T[0x2019]; T[0x271d]=T[0x2020]
def macron(b):
    c=list(T[ord(b)][1]); y=next(i for i,v in enumerate(c) if v); y=max(y-2,0); c[y]|=0b011100000000; return (6,c)
for u,b in {0x14c:'O',0x14d:'o',0x16b:'u',0x16a:'U',0x101:'a',0x113:'e',0x12b:'i'}.items():
    T[u]=macron(b)
img,_=m.build(12,12,a,T,0); m.parse_image(img)
o='// Generated: English/Latin subset for builds whose jp_font partition is absent (e.g. installed\n// by M5Launcher). Shinonome 0.9.11 (public domain) plus narrow book punctuation. JPF1 format.\nstatic const uint8_t latin_fallback[] __attribute__((aligned(4))) = {\n'
for i in range(0,len(img),16): o+='    '+','.join('0x%02x'%b for b in img[i:i+16])+',\n'
open(OUT, 'w').write(o+'};\n'); print(len(T),len(img))
