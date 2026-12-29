"""Separate the movable ornaments and the letter runs from the oil ground."""
from pathlib import Path
import cv2 as cv,numpy as np
from pigment import project,warp,sat,byte,blur,mix
cv.setNumThreads(2)
def plate(dst,clip):
    U=np.array([[1.,0,225],[0,1,130],[0,0,1]])
    reg=np.loadtxt(Path(__file__).with_name('registration.txt')).reshape(-1,3,3)
    C=np.fromfile(dst/'camera.bin','<f4').reshape(898,17)
    picks=[667,320,372,387,491,741,525,534,557,579,564,515,686,416,98,0,278,279]
    F={};cap=cv.VideoCapture(str(clip))
    for k in range(max(picks)+1):
        assert cap.grab()
        if k in picks:
            f=cv.cvtColor(cap.retrieve()[1],cv.COLOR_BGR2RGB)
            F[k]=f
    cap.release()
    def ui(k):
        if k in picks[1:4]:
            M=reg[picks.index(k)-1]@np.linalg.inv(U)
        else:M=project(C[k])@project(C[k,8:])
        return warp(F[k],M,cv.INTER_CUBIC).astype('f')
    def paper(k):return warp(F[k],project(C[k]),cv.INTER_CUBIC).astype('f')
    def tile(i):
        a=np.fromfile(dst/f'oil{i//4}.rgba','u1').reshape(900,1800,4)
        x=900*(i%2);y=450*((i//2)%2)
        return a[y:y+450,x:x+900,:3].astype('f')
    def crop(img,x,y,w,h):return img[y-130:y-130+h,x-225:x-225+w]
    def ramp(sz,t):
        y,x=np.mgrid[:sz[0],:sz[1]].astype('f')
        return sat((np.minimum(x,sz[1]-1-x)+.35)/t)*sat((np.minimum(y,sz[0]-1-y)+.35)/t)
    def extract(f,u,fade,amount=.13):
        # Estimate coverage before changing brightness. This keeps a changed
        # toggle from leaving a ghost, unlike painting a translucent oval on it.
        fg=f-u
        m=np.maximum(np.max(fg/(256-u.clip(0,255)),2),np.max(-fg/(1+u.clip(0,255)),2))
        ink=sat((f.min(2)-32)/39)
        warm=sat((f[:,:,0]-f[:,:,2]+1)/41)
        a=sat(np.maximum.reduce([m,ink,warm,np.full_like(m,amount)]))*fade
        return u+fg/np.maximum(.035,a[...,None]),a
    A=np.fromfile(dst/'glyphs.rgba','u1').reshape(1024,1024,4)
    A[512:]=0
    def put(x,y,q):
        rgb,alpha=q
        h,w=alpha.shape
        assert 0<=x<=1024-w and 0<=y<=1024-h
        z=byte(np.dstack([rgb,255*sat(alpha)]))
        z[z[:,:,3]==0]=0
        A[y:y+h,x:x+w]=z
    dry=tile(25)
    normal=ui(667)
    night=ui(741)
    for page,k in enumerate(picks[:6]):
        # Preserve each specimen's own off-white strokes, metal, shadow and
        # halftone. The footprint is clipped within the individual control.
        a=ui(k)
        J=project(C[k,8:])
        if page in (1,2,3):J=np.linalg.inv(project(C[k]))@reg[page-1]@np.linalg.inv(U)
        under=cv.warpPerspective(dry,np.linalg.inv(U)@J@U,(900,450),flags=cv.INTER_LINEAR|cv.WARP_INVERSE_MAP)
        if page==5:under*=.38
        if page in (1,2,3):a=np.clip(a+.55*(a-blur(a,.88)),0,255)
        for j in range(15 if page in (0,5) else 8):
            run=j if page in (0,5) else 15+8*(page-1)+j
            addr=run if page!=5 else 47+j
            x=566+j%3*145;y=284+j//3*32
            L,T=[crop(im,x,y,102,24) for im in (a,under)]
            col,cov=extract(L,T,ramp(L.shape,3.4),.195)
            put(run%9*112,run//9*28+(364 if page==5 else 0),(col,cov))
            L,T=[crop(im,x+100,y,44,24) for im in (a,under)]
            yy,xx=np.mgrid[-12:12,-22:22].astype('f')+.5
            d=np.hypot(np.maximum(abs(xx)-10,0),yy)
            span=sat((11.5-d)/3)
            col,cov=extract(L,T,span,.56)
            put(addr%20*48,512+addr//20*28,(col,cov))
    # Each orbit is distinct in the reference. The moving ring includes
    # its active center; paint the idle icons separately.
    for j,(x,y) in enumerate([(307,265),(297,309),(294,353),(296,397),(307,441),(307,265)]):
        off=paper(491 if j==0 else 667)
        on=paper(picks[j])
        u=crop(off,x-32,y-32,64,64);a=crop(on,x-32,y-32,64,64)
        if j==5:u*=.38
        yy,xx=np.mgrid[-32:32,-32:32].astype('f')+.5
        r=np.hypot(xx,yy)
        put(j*68,640,extract(a,u,sat((31-r)/6),.80))
        if j<5:
            co=crop(off,x-12,y-12,24,24)
            bk=crop(dry,x-12,y-12,24,24)
            put(448+j*27,250,extract(co,bk,sat((12-r[20:44,20:44])/2.2),.35))
    # Four independent small action marks, not attached to the title plane.
    for i,x in enumerate((885,917,949,981)):
        fg=crop(normal,x-12,224,24,24)
        u=crop(dry,x-12,224,24,24)
        put(108+28*i,172,extract(fg,u,ramp(fg.shape,4),.31))
        fg=crop(night,x-12,224,24,24)
        put(438+28*i,640,extract(fg,u*.38,ramp(fg.shape,4),.31))
    # A search bar can be empty, composing, committed, shortened or changing page.
    for i,k in enumerate([491,525,557,579,515]):
        a=crop(ui(k),303,201,176,38)
        u=crop(normal,303,201,176,38)
        put(180*i,728,extract(a,u,ramp(a.shape,3),.95))
    # The small candidate strip is independently positioned below the box.
    for j,k in enumerate((525,534)):
        a=crop(ui(k),349,235,272,29)
        put(455+275*j,210,(a,ramp(a.shape,1.8)))
    # Label/value caps for the two rails, and the thumb in its own transparent disc.
    # Do not include the track or the thumb in the label texture.
    for i,k in enumerate((387,491)):
        y=463 if i==0 else 460
        q=crop(ui(k),565,y-12,438,24)
        b=crop(normal,565,y-12,438,24)
        col,cov=extract(q,b,ramp(q.shape,3),.17)
        cov[:,80:398 if i==0 else 392]=0
        put(0,204+i*28,(col,cov))
        u=crop(ui(k),947 if i==0 else 778,y-9,18,18)
        yy,xx=np.mgrid[-9:9,-9:9].astype('f')+.5
        put(570+i*23,640,(u,sat((7.7-np.hypot(xx,yy))/2.5)))
    # Two tiny, independent transparent flecks for the trailing end of the
    # brush. The moving bead detaches and runs up the rim in less than 0.2 s.
    # A 3-frame flow fit cannot transport it: the speed is ~39px per tick.
    for i,(k,x,y) in enumerate([(278,940,459),(279,972,452)]):
        rgb=F[k][y-24:y+24,x-32:x+32].astype('f')
        warm=sat((rgb[:,:,0]-rgb[:,:,2]+7)/38)
        warm=np.maximum(warm,sat((rgb.min(2)-91)/56))
        coverage=sat((rgb[:,:,0]-71)/69)*warm*ramp(rgb.shape,6)
        put(680+68*i,645,(rgb,coverage))
    A.tofile(dst/'glyphs.rgba')
    print('Letterpress: 47 labels, 62 independent toggle endpoints, 6 orbit states, title, rails and thumbs.')
if __name__=='__main__':
    import sys
    plate(Path(sys.argv[2]),sys.argv[1])

