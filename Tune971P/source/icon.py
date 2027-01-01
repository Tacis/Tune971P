# The icon of Tune 971P: a monitor in one piece with its stand, and two sliders on the screen.
# The light body is joined from the frame to the foot, so it does not fall apart where the dark outline cannot be seen.
# Drawn by hand for 16, 20 and 24 pixels; the larger sizes are whole multiples, blocky like the VestaMon icon.
import sys,struct,io
from PIL import Image
C={'.':(0,0,0,0),'#':(24,24,24,255),'w':(232,232,232,255),'s':(20,84,190,255),'l':(255,255,255,255),'k':(255,222,60,255)}
def base(n,frame,panel,screen,neck,foot,lines,knobs):
    """rectangles are (x0,y0,x1,y1), both corners included"""
    g=[['.']*n for _ in range(n)]
    def box(r,c):
        for y in range(r[1],r[3]+1):
            for x in range(r[0],r[2]+1): g[y][x]=c
    grow=lambda r,d:(r[0]-d,r[1]-d,r[2]+d,r[3]+d)
    for r in (panel,neck,foot): box(grow(r,1) if r is not neck else (r[0]-1,r[1],r[2]+1,r[3]),'#')
    for r in (panel,neck,foot): box(r,'w')
    box(screen,'s')
    for r in lines: box(r,'l')
    for r in knobs: box(r,'k')
    return g
G={16:base(16,1,(1,1,14,10),(2,2,13,9),(6,10,9,14),(3,14,12,14),[(3,4,12,4),(3,7,12,7)],[(5,3,6,5),(9,6,10,8)]),
   20:base(20,1,(1,1,18,13),(2,2,17,12),(8,13,11,17),(4,17,15,18),[(4,5,15,5),(4,9,15,9)],[(6,4,8,6),(11,8,13,10)]),
   24:base(24,1,(1,1,22,16),(3,3,20,14),(9,16,14,21),(5,21,18,22),[(5,6,18,7),(5,10,18,11)],[(7,5,9,8),(14,9,16,12)])}
def draw(n):
    b=next(k for k in ((20,) if n in (20,40) else (24,) if n==24 else (16,)) if n%k==0); g=G[b]; im=Image.new('RGBA',(b,b))
    im.putdata([C[c] for row in g for c in row]); return im.resize((n,n),0)
sizes=[16,20,24,32,40,48,64,256]; ims=[draw(s) for s in sizes]
def dib(im):
    n=im.size[0]; b=im.tobytes('raw','BGRA'); rows=[b[i*n*4:(i+1)*n*4] for i in range(n)][::-1]
    st=(n+31)//32*4; mask=b''; p=im.load()
    for y in range(n-1,-1,-1):
        row=bytearray(st)
        for x in range(n):
            if p[x,y][3]==0: row[x//8]|=0x80>>(x%8)
        mask+=bytes(row)
    return struct.pack('<IiiHHIIiiII',40,n,2*n,1,32,0,len(b)+len(mask),0,0,0,0)+b''.join(rows)+mask
if __name__=='__main__':
    data=[]
    for s,im in zip(sizes,ims):
        if s==256:
            o=io.BytesIO(); im.save(o,'PNG'); data.append(o.getvalue())
        else: data.append(dib(im))
    out=struct.pack('<HHH',0,1,len(sizes)); off=6+16*len(sizes)
    for s,d in zip(sizes,data): out+=struct.pack('<BBBBHHII',s%256,s%256,0,0,1,32,len(d),off); off+=len(d)
    open(sys.argv[1],'wb').write(out+b''.join(data))
