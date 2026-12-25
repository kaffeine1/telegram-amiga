#!/usr/bin/env python3
"""Build frontends/mui/emojis.bin: every emoji the MUI window knows.

Input: frontends/mui/emojis.txt (the sequences in Unicode's order, "= name"
where a category begins) and NotoColorEmoji.ttf of Noto Emoji v2.051, whose
CBDT table holds the 128 pixel pictures third_party/noto-emoji/NOTICE.txt
speaks of. Needs Pillow. Output, big endian:

  "AEM1", count u16, edge u16, eight u16 (where the seven categories begin
  and the count), count + 1 u32 (each picture's place in the file), then
  per emoji a length byte and its UTF-8, then the pictures: raw deflate of
  the number of colours, that many A R G B, edge * edge colour numbers.

usage: gen-emoji-all.py <NotoColorEmoji.ttf>
"""
import io, os, struct, sys, zlib
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EDGE = 36
COLORS = 64
d = open(sys.argv[1], 'rb').read()
U = lambda f, o: struct.unpack_from('>' + f, d, o)
T = {}
for k in range(U('H', 4)[0]):
    t, c, o, l = U('4sIII', 12 + 16 * k)
    T[t] = o

def cmap():
    o=T[b'cmap']; m={}
    for k in range(U('H',o+2)[0]):
        p,e,off=U('HHI',o+4+8*k)
        if U('H',o+off)[0]==12:
            for q in range(U('I',o+off+12)[0]):
                a,b,s=U('III',o+off+16+12*q)
                for c in range(a,b+1): m[c]=s+c-a
    return m
def glyphs():
    o=T[b'CBLC']; b=T[b'CBDT']; out={}
    ns=U('I',o+4)[0]
    for s in range(ns):
        arr,_,n=U('III',o+8+48*s)
        for k in range(n):
            f,l,off=U('HHI',o+arr+8*k); h=o+arr+off
            xf,imf,data=U('HHI',h)
            if xf==1:
                for g in range(f,l+1):
                    a,z=U('II',h+8+4*(g-f)); out[g]=(b+data+a,z-a,imf)
            elif xf==3:
                for g in range(f,l+1):
                    a,z=U('HH',h+8+2*(g-f)); out[g]=(b+data+a,z-a,imf)
    return out
def png(g,gl):
    a,n,imf=gl[g]
    if n==0: return None
    skip={17:5,18:8,19:0}[imf]; ln=U('I',a+skip)[0]; return d[a+skip+4:a+skip+4+ln]
def cover(o):
    f,n=U('HH',o)
    if f==1: return list(U('%dH'%n,o+4))
    r=[]
    for k in range(n):
        a,b,s=U('HHH',o+4+6*k); r+=range(a,b+1)
    return r
def ligs():
    o=T[b'GSUB']; lo=o+U('H',o+8)[0]; out={}
    for k in range(U('H',lo)[0]):
        l=lo+U('H',lo+2+2*k)[0]; ty,fl,n=U('HHH',l)
        for s in range(n):
            st=l+U('H',l+6+2*s)[0]; t=ty
            if t==7: f,t,x=U('HHI',st); st+=x
            if t!=4: continue
            f,c,ns=U('HHH',st); cv=cover(st+c)
            for q in range(ns):
                ss=st+U('H',st+6+2*q)[0]
                for w in range(U('H',ss)[0]):
                    lg=ss+U('H',ss+2+2*w)[0]; g,cc=U('HH',lg)
                    out[(cv[q],)+U('%dH'%(cc-1),lg+4)]=g
    return out

def picture(data):
    im = Image.open(io.BytesIO(data)).convert('RGBA')
    w, h = im.size
    x0, _, x1, _ = im.getbbox()
    side = h if x0 >= (w - h) // 2 and x1 <= (w + h) // 2 else w
    sq = Image.new('RGBA', (side, side), (0, 0, 0, 0))
    sq.paste(im, ((side - w) // 2, (side - h) // 2))
    q = sq.resize((EDGE, EDGE), Image.LANCZOS).quantize(
        COLORS, method=Image.Quantize.FASTOCTREE)
    used = sorted(set(q.tobytes()))
    pal = q.getpalette('RGBA')
    raw = bytes([len(used)])
    for u in used:
        r, g, b, a = pal[4 * u:4 * u + 4]
        raw += bytes([a, r, g, b])
    raw += bytes(used.index(v) for v in q.tobytes())
    z = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    return z.compress(raw) + z.flush()

m, gl, li = cmap(), glyphs(), ligs()
texts, pics, starts = [], [], []
for line in open(os.path.join(ROOT, 'frontends/mui/emojis.txt')):
    if line[0] == '#':
        continue
    if line[0] == '=':
        starts.append(len(texts))
        continue
    s = [int(x, 16) for x in line.split()]
    g = tuple(m[c] for c in s if c != 0xfe0f)
    pics.append(picture(png(g[0] if len(g) == 1 else li[g], gl)))
    texts.append(''.join(map(chr, s)).encode())
starts.append(len(texts))
assert len(starts) == 8
names = b''.join(bytes([len(x)]) + x for x in texts)
at = 24 + 4 * (len(texts) + 1) + len(names)
out = b'AEM1' + struct.pack('>10H', len(texts), EDGE, *starts)
for p in pics:
    out += struct.pack('>I', at)
    at += len(p)
out += struct.pack('>I', at) + names + b''.join(pics)
open(os.path.join(ROOT, 'frontends/mui/emojis.bin'), 'wb').write(out)
print(len(texts), 'emoji,', len(out), 'bytes, longest', max(map(len, texts)))
