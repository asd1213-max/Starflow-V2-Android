"""Bake the V5 pigment library and the two-way advection mesh.
Input: the original visual reference and the registration curves in camera.bin.
No audio, screen frames, controls, cursor or backdrop are used as motion textures.
"""
from pathlib import Path
import struct, argparse
import numpy as np, cv2 as cv
cv.setNumThreads(2)
T=np.array([[1.,0,675],[0,1,355],[0,0,1]])
U=np.array([[1.,0,225],[0,1,130],[0,0,1]])
I=np.linalg.inv(T)
Y,X=np.mgrid[130:580,225:1125].astype('f')
GY,GX=np.mgrid[:76,:151].astype('f')*6-.5
XY=np.dstack([GX,GY])
# These are time landmarks for material changes, NOT screen-space poses.
# Only the pigment plane, rectified and decontaminated, enters the library.
KEYS=[0,26,54,76,89,112,137,158,240,251,261,269,276,282,306,329,
      365,389,425,455,491,541,577,613,642,667,691,718,741,786,829,875]
def sat(t):return np.clip(t,0.,1.)
def byte(t):return np.clip(np.rint(t),0,255).astype('u1')
def blur(t,r):return cv.GaussianBlur(t,(0,0),r)
def mix(a,b,t):return a+(b-a)*t[...,None]
def xy(t,x,y):return cv.remap(t,x,y,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
def grid(t):return xy(t,GX,GY)
def band(t,a,b,u):return sat((t-a)/u)*sat((b-t)/u)
def box(x,y,r,b,u=6):return band(X,x,r,u)*band(Y,y,b,u)
def circle(x,y,r,soft=3):return sat((r-np.hypot(X-x,Y-y))/soft)
def project(q):
    m=np.r_[q[:8],1.].reshape(3,3).astype('d')
    m[2,:2]/=[450.,225.]
    m[:2,:2]+=m[:2,2:]*m[2,:2]
    return T@m@I
def warp(f,h,smooth=1):
    return cv.warpPerspective(f,h@U,(900,450),flags=smooth|cv.WARP_INVERSE_MAP)
def strip(k):
    if k==0:return 0,0,0,0
    return k-1,k,KEYS[k-1],KEYS[k]
def strips():
    yield strip(0)
    yield 1,1,15,26
    for i in range(2,8):yield strip(i)
    yield 7,7,158,175
    yield 8,8,233,240
    for i in range(9,len(KEYS)):yield strip(i)
    yield 31,31,875,897
def recs():
    for i,j,l,r in strips():
        n=max(1,round((r-l)/(2 if 233<=l<282 else 3)))
        yield i,j,l,r,n
def sampleSet():
    todo=set([14,176,667,741,491,564,575,523,534,557,579,320,372,387,686,140,98,416,883])
    todo.update(range(228,281))
    for i,j,l,r,n in recs():
        for h in range(n+1):todo.add(round(l+(r-l)*h/n))
    return todo
class Lamp:
    def __init__(self,D,F):
        self.D=D;self.F=F
        self.C=np.fromfile(D/'camera.bin','<f4').reshape(898,17)
        self.H=[project(m) for m in self.C]
        self.HUD=[project(m[8:]) for m in self.C]
        self.L=self.C[:,16]
        sky=np.fromfile(D/'sky.rgba','u1').reshape(900,1800,4)[:450,:900]
        self.clean=sky[:,:,:3].astype('f')
        self.wall=F[176]
        a=sky[:,:,3].astype('f')/255.
        normal=self.local(667);dim=self.local(741)
        wall=warp(self.wall,np.eye(3)).astype('f')
        # Two illuminations constrain alpha where cobalt and wallpaper have the same hue.
        diff=np.maximum(np.abs(normal-wall),np.abs(dim-wall)).max(2)
        support=cv.dilate(a,np.ones((9,9),'u1'))
        under=(dim-.385*normal)[:,:,2]/(.615*wall[:,:,2]+1.)
        edge=sat(1-under)
        inner=cv.erode(a,np.ones((7,7),'u1'))
        a=np.maximum(inner,np.maximum(edge*.68+a*.32,sat((diff-7)/34)*.95))
        a*=sat((diff-3)/10+(inner-.7).clip(0)*4)
        a*=sat(support*1.6)
        a=np.maximum(a,box(544,263,1023,461))
        self.alpha=blur(a,.42)
        # An unoccupied night-blue ground for the type. The input line is a separate glyph.
        empty=self.local(564)
        m=byte(255*np.maximum(box(686,337,888,385),box(905,298,950,333)))
        fresh=cv.inpaint(byte(empty),m,4,cv.INPAINT_TELEA).astype('f')
        self.clean=mix(self.clean,fresh,box(554,272,1017,449,15))
        self.clean=mix(self.clean,normal,box(568,437,1010,484,8))
        self.clean=mix(self.clean,self.local(491),box(670,401,997,443,6))
        self.clean=mix(self.clean,normal,box(310,188,502,249,7))
        self.clean=mix(self.clean,normal,box(493,182,536,289,7))
        # Preserve detail behind the engraved letters in the first column.
        self.clean=mix(self.clean,fresh,box(532,274,644,403,12))
        self.clean=mix(self.clean,self.local(491),circle(307,265,35))
        for x,y in [(297,309),(294,353),(296,397),(307,441)]:
            self.clean=mix(self.clean,normal,circle(x,y,33))
        # Inpaint the tiny static icon centers. No traveling ring remains on the surface.
        nav=sum(circle(x,y,12,2) for x,y in [(307,265),(297,309),(294,353),(296,397),(307,441)])
        self.clean=cv.inpaint(byte(self.clean),byte(nav*255),3,cv.INPAINT_TELEA).astype('f')
        self.clean=mix(self.clean,normal,box(482,184,557,296,7))
        self.guard=np.maximum.reduce([box(551,267,1024,452,12),box(856,210,1013,265,9),box(276,234,342,473,6)])
        self.moving=sat((cv.erode(self.alpha,np.ones((7,7),'u1'))-.54)*3)
        self.moving*=1-box(563,278,1008,443)
        self.moving*=1-box(263,228,343,475)
        self.moving*=1-box(860,212,1010,260)
        self.moving=grid(blur(self.moving,2))
        self.matte=grid(self.alpha)
        self.flow=cv.DISOpticalFlow_create(cv.DISOPTICAL_FLOW_PRESET_FAST)
        self.flow.setFinestScale(1)
        self.flow.setVariationalRefinementIterations(2)
    def local(self,k):
        return warp(self.F[k],self.H[k],cv.INTER_CUBIC).astype('f')
    def mask(self,k):
        # Identify all instruments in their OWN plane, including its parallax.
        n=8 if k<15 or 306<=k<332 or 354<=k<515 else 15
        shield=np.zeros_like(X)
        if not 80<=k<=138:
            if 515<=k<586:
                shield=box(688,336,890,386)
            elif not 230<=k<258:
                for j in range(n):
                    x=563+145*(j%3);y=296+32*(j//3)
                    shield=np.maximum(shield,box(x-4,y-15,x+150,y+15,5))
                if n==15:shield=np.maximum(shield,box(996,275,1020,451))
            if (k<15 or 377<=k<515):shield=np.maximum(shield,box(553,440,1012,481))
            shield=np.maximum(shield,box(866,216,1001,257))
        shield=np.maximum(shield,box(309,194,493,245,6))
        if 510<=k<=549:shield=np.maximum(shield,box(340,196,632,272,6))
        m=cv.warpPerspective(shield,np.linalg.inv(U)@self.HUD[k]@U,(900,450))
        m=np.maximum(m,box(268,226,344,476,9))
        # White mouse cursor: remove neutral narrow highlights, never a gold mark.
        m=np.maximum(m,box(312,201,487,239,6))
        if 510<=k<=549:m=np.maximum(m,box(335,193,635,275,8))
        return m
    def reveal(self):
        # Determine wet coverage in the animated opening coordinate frame. Preserve
        # curled bristles near the leading tip instead of forcing an early rectangle.
        old=np.fromfile(self.D/'edge.bin','u1').reshape(53,101,201)
        out=np.empty_like(old)
        for k in range(228,281):
            h=self.H[k];j=k-228
            if k<233:
                out[j]=old[j];continue
            q=warp(self.F[k],h);b=warp(self.wall,h)
            delta=cv.absdiff(q,b).max(2).astype('f')
            coverage=sat((cv.blur(delta,(7,7))-6)/15)
            # Nearby deep-blue pigment can be hidden by a similar background.
            core=cv.morphologyEx(sat((delta-11)/13),cv.MORPH_CLOSE,np.ones((13,13),'u1'))
            coverage=np.maximum(coverage,.79*core)
            coverage=np.maximum(coverage,box(391,231,560,444,20)*sat((k-234)/6))
            coverage=np.maximum(coverage,sat((k-267)/12))
            projected=h[0,0]*X+h[0,1]*Y+h[0,2]
            coverage=np.maximum(coverage,sat((projected-1265)/12)*sat((k-259)/8))
            out[j]=byte(255*cv.resize(blur(coverage,1.28),(201,101),interpolation=cv.INTER_AREA))
        out.tofile(self.D/'edge.bin')
        self.edge=out
    def wash(self,k):
        # A shared alpha, variable pigment: the wallpaper is subtracted at the
        # perimeter, never recorded as part of the paint.
        h=self.H[k];L=max(.36,float(self.L[k]))
        a=self.local(k);bg=warp(self.wall,h).astype('f')
        if k==0:bg=warp(self.wall,np.eye(3)).astype('f')
        plate=(bg+(a-bg)/np.maximum(.19,self.alpha)[...,None])/L
        region=sat((self.alpha-.05)/.54)
        if 233<=k<280:
            region*=cv.resize(self.edge[k-228],(900,450)).astype('f')/255.
            region*=sat((1265-(h[0,0]*X+h[0,1]*Y+h[0,2]))/15)
        if k==0:region*=sat((X-312)/8)
        region*=1-self.mask(k)
        if 233<=k<281:
            region*=1-box(546,270,1022,448,10)*sat((k-257)/4)
        # No baked-in controls or hover markers.
        region*=1-box(549,262,1026,446,11)
        region*=1-box(862,211,1002,263,8)
        if 80<=k<=143:region*=sat((X-359)/23)
        # Recover the crest on both sides of the text independently from its glyphs.
        a=mix(self.clean,plate,region)
        a=np.clip(a,0,255)
        a+=np.clip((a-blur(a,.96))*(0. if k in (491,667) else .17 if k in (0,741) else .33),-14,14)
        # Headroom for warm highlights. Gains are fitted in unlit paint space.
        a=np.clip(a,0,255)
        al=self.alpha
        bright=a if k in (491,667) else a*np.minimum(1.23,255/np.maximum(1,a.max(2)))[...,None]
        blank=cv.dilate(al,np.ones((7,7),'u1'))<.01
        bright[blank]=0
        return byte(np.dstack([bright,255*al]))
    def gray(self,a):
        return cv.cvtColor(cv.resize(byte(a[:,:,:3]),(450,225),interpolation=cv.INTER_AREA),cv.COLOR_RGB2GRAY)
    def drift(self,a,y,t,gate):
        # Estimate backward displacement (screen-independent UV) relative to a
        # BRUSH SAMPLE, not the previous screen. Constrain it to the paint matte.
        if not t:return np.zeros_like(XY)
        d=self.flow.calc(y,a,None)
        d=xy(blur(d,1.13),(GX-.5)*.5,(GY-.5)*.5)*2
        d=np.clip(d,-28,28)*gate[...,None]
        # Retain direction but suppress tears in low contrast regions.
        d=.52*d+.48*blur(d,.78)
        return np.round(4*d)*.25
    def flowGrid(self,k,z,a,b,ga,gb):
        t=self.local(k)/max(float(self.L[k]),.36)
        t=np.clip(t,0,255)
        if k in range(15,23):t=byte((self.F[k].astype('f')-self.F[14]*(1-(k-14)/9))/((k-14)/9));t=warp(t,self.H[k]).astype('f')
        if k>=884:t=self.local(883)/.38
        if k>=885:t=np.clip(t,0,255)
        if k<15:mask=1-np.maximum(self.guard,box(300,191,495,249))
        else:mask=1-self.mask(k)
        mask*=1-box(544,264,1026,454,12)
        mask*=1-box(855,205,1010,265,10)
        mask*=1-box(253,228,354,475)
        if 78<=k<=147:mask*=sat((X-350)/24)
        if k<15:mask*=sat((X-312)/9)
        if 233<=k<280:
            mask*=cv.resize(self.edge[k-228],(900,450)).astype('f')/255.
        limit=grid(blur(mask,3.1))
        safe=self.moving*limit
        # A neutral field under letters prevents them ever driving the pigment.
        palette=a if z<.5 else b
        work=mix(palette[:,:,:3]*.82,t,mask)
        g=self.gray(work)
        pa=self.drift(ga,g,z>.001 or a is b,safe)
        pb=self.drift(gb,g,z<.999,safe) if b is not a else pa
        if k in KEYS:pa[:]=0;pb[:]=0
        # Project a continuous local blend between the two candidate flow fields.
        def field(q,d):
            q0=cv.blur(q,(7,7))
            return xy(q0[:,:,:3],GX+d[:,:,0],GY+d[:,:,1]).astype('f')
        p=field(a,pa);q=field(b,pb) if a is not b else p
        raw=grid(cv.blur(t,(7,7)))
        m=z*z*(3-2*z)
        u=q-p
        cost=(u*u).sum(2);value=((raw*1.19-p)*u).sum(2)
        w=m+np.clip((value-m*cost)/(cost+720),-.68,.68)*sat(4*m*(1-m))*safe
        w=sat(.62*w+.38*blur(w,.64))
        # Solve the RGB transmittance of a broad brush, not per-pixel video data.
        approx=mix(p,q,w)
        fallback=np.clip(1/1.23+(approx.max(2)-205).clip(0)*(.185/50),.81,1.)
        c=(raw+6)/(approx+7)
        c=mix(fallback[...,None],c,limit*self.matte)
        c=np.clip(c,.36,1.)
        c=.78*c+.22*blur(c,.62)
        if k in (491,667):c.fill(1.)
        buf=byte(np.dstack([128+4*pa,128+4*pb,255*w,255*c]))
        buf[self.matte<.005]=[128,128,128,128,round(255*m),209,209,209]
        return buf
    def bake(self):
        self.reveal()
        images=[]
        for i,k in enumerate(KEYS):
            a=self.wash(k);images.append(a)
            if i%4==3:
                group=np.concatenate([np.hstack(images[-4:-2]),np.hstack(images[-2:])],0)
                group.tofile(self.D/f'oil{i//4}.rgba')
        print('Pigment keys',len(images),flush=True)
        with open(self.D/'advection.bin','wb') as f:
            steps=list(recs())
            f.write(struct.pack('<4H',151,76,len(KEYS),len(steps)))
            for i,j,l,r,n in steps:
                f.write(struct.pack('<5H',i,j,l,r,n))
                print('Brush pair',i,j,':',l,r,'subdivisions',n,flush=True)
                a,b=images[i],images[j]
                ga,gb=self.gray(a),self.gray(b)
                for u in range(n+1):
                    k=round(l+(r-l)*u/n)
                    z=u/n if i!=j else 0.
                    f.write(self.flowGrid(k,z,a,b,ga,gb).tobytes())
def bake(src,dst):
    import tempfile
    # Keep video decoding out of the heap on memory-limited machines.
    with tempfile.TemporaryDirectory(dir=dst.parent) as tmp:
        todo=sorted(sampleSet());idx=0
        cache=np.memmap(Path(tmp)/'paints.tmp','u1','w+',shape=(len(todo),720,1280,3))
        frames={};cap=cv.VideoCapture(str(src))
        for i in range(898):
            assert cap.grab()
            if i==todo[idx]:
                cache[idx]=cv.cvtColor(cap.retrieve()[1],cv.COLOR_BGR2RGB)
                frames[i]=cache[idx];idx+=1
        cap.release();assert idx==len(todo)
        try:
            Lamp(dst,frames).bake()
        finally:
            frames.clear()
            cache._mmap.close()
            del cache
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('clip',type=Path);p.add_argument('--out',type=Path,required=True)
    a=p.parse_args()
    bake(a.clip,a.out)

