"""Optional UI registration pass, after stabilize.damp. Requires original artwork.
Writes local, signed 1/8 pixel offsets, not frame images. The gauges use their
own anchor points; calibration never changes the silhouette or wall camera.
"""
from pathlib import Path
import cv2 as cv
import numpy as np
from pigment import project,warp
cv.setNumThreads(2)
anchors=[(307,265),(297,309),(294,353),(296,397),(307,441)]
samples=[667,320,372,387,491,741,515,586,690]
def page(k):
    if k<=14 or 393<=k<515:return 4
    if 307<=k<=332 or 357<=k<=362:return 1
    if 363<=k<=377:return 2
    if 378<=k<=392:return 3
    if k in (515,516):return 6
    if 586<=k<=598:return 7
    if 669<=k<=740:return 8
    return 5 if k>=741 else 0
def crop(a,x,y,w,h):
    return a[y-130:y-130+h,x-225:x-225+w]
def high(a):
    q=cv.cvtColor(a,cv.COLOR_RGB2GRAY).astype('f')
    return q-cv.GaussianBlur(q,(11,11),1.52)
def fit(a,b,x,y,w,h,r=6):
    z=cv.matchTemplate(crop(a,x-r,y-r,w+2*r,h+2*r),crop(b,x,y,w,h),cv.TM_CCOEFF_NORMED)
    _,m,_,(u,v)=cv.minMaxLoc(z)
    def peak(l,c,d):return (d-l)*.5/max(.00001,2*c-l-d)
    i=peak(z[v,u-1],m,z[v,u+1]) if 0<u<2*r else 0.
    j=peak(z[v-1,u],m,z[v+1,u]) if 0<v<2*r else 0.
    return np.array([u-r+i,v-r+j,m])
def accept(v,low=.39,limit=5):
    return v[:2] if v[2]>low and abs(v[:2]).max()<limit else np.zeros(2)
def load_frames(clip):
    cap=cv.VideoCapture(str(clip))
    try:
        for k in range(898):
            ok,p=cap.read()
            if not ok:raise ValueError('incomplete input')
            yield k,cv.cvtColor(p,cv.COLOR_BGR2RGB)
    finally:cap.release()
def register(D,clip=None,frames=None):
    D=Path(D)
    A=np.fromfile(D/'damped.bin','<f4').reshape(898,17)
    def scan():return enumerate(frames) if frames is not None else load_frames(clip)
    def ui(k,a,body=False,cubic=False):
        m=project(A[k])
        if not body:m=m@project(A[k,8:])
        return warp(a,m,cv.INTER_CUBIC if cubic else cv.INTER_LINEAR)
    selected=samples+[513,525,534,549,557,564,579,599,516,728,416]
    source={k:a.copy() for k,a in scan() if k in selected}
    paper=[ui(k,source[k],True) for k in samples]
    screen=[ui(k,source[k]) for k in samples]
    plane=list(map(high,screen));base=list(map(high,paper))
    atlas=np.fromfile(D/'glyphs.rgba','u1').reshape(1024,1024,4)
    used=atlas[:,:,3]>0
    def put(u,v,img,under,mask,minimum):
        d=img.astype('f')-under
        alpha=np.maximum(np.max(d/(256.-under),2),np.max(-d/(under+1.),2))
        alpha=np.maximum(alpha,minimum).clip(0,1)*mask
        rgb=under+d/np.maximum(alpha[:,:,None],.05)
        p=np.dstack([rgb,alpha*255]).round().clip(0,255).astype('u1')
        p[p[:,:,3]==0]=0
        h,w=p.shape[:2]
        assert not np.any(used[v:v+h,u:u+w]),(u,v,w,h)
        used[v:v+h,u:u+w]=True
        atlas[v:v+h,u:u+w]=p
    def feather(w,h,n):
        y,x=np.mgrid[:h,:w].astype('f')+.5
        return np.minimum(np.minimum(x,w-x),np.minimum(y,h-y)).clip(0,n)/n
    # A transient filtered grid, the cleared search and the luminous pose
    # have different text or raster phases. Keep every run and thumb separate.
    dry=ui(564,source[564]).astype('f')
    for j in range(15):
        x=566+j%3*145;y=284+j//3*32
        for n in range(3):
            u=j%6*150;v=772+n*78+j//6*26
            img=screen[n+6];under=dry.copy() if j==7 else dry
            if j==7:under[209:245,471:654]=[14,26,76]
            for ox,w in ((0,102),(100,44)):
                fg=crop(img,x+ox,y,w,24)
                bg=crop(under,x+ox,y,w,24)
                if n==2:bg=bg*1.155
                if w==44:
                    yy,xx=np.mgrid[-12:12,-22:22].astype('f')+.5
                    mask=np.clip((11.5-np.hypot(np.maximum(0,abs(xx)-10),yy))/3,0,1)
                else:mask=feather(w,24,3.4)
                put(u+(102 if ox else 0),v,fg,bg,mask,.51 if w==44 else .17)
    # Candidate rows before, during, and after composition.
    for j,k in enumerate((513,515,525,534)):
        fg=crop(ui(k,source[k]),349,235,272,29)
        put(276*(j%2),278+32*(j//2),fg,crop(screen[4],349,235,272,29).astype('f'),feather(272,29,1),1.)
    # Night idle marks, scroll and no-match label against actual nearby paint.
    for j,(x,y) in enumerate(anchors):
        yy,xx=np.mgrid[-12:12,-12:12].astype('f')+.5
        fg=crop(paper[5],x-12,y-12,24,24)
        bg=crop(paper[0],x-12,y-12,24,24).astype('f')*.38
        put(900+j*24,772,fg,bg,np.clip((12-np.hypot(xx,yy))/2,0,1),.55)
    for j,idx in enumerate((0,5,6,7,8)):
        fg=crop(screen[idx],998,281,16,166)
        bg=crop(dry,998,281,16,166)*[1.,.38,1.,1.,1.15][j]
        mask=feather(16,166,3.3);mask[:,:3]=0;mask[:,12:]=0
        put(904+j*22,802,fg,bg,mask,.27)
    fg=crop(dry,697,345,181,31)
    bg=np.full_like(fg,[14,26,75])
    put(584,312,fg,bg,feather(181,31,3),.97)
    # Genuine moving slider paint. Measure the colour and thickness of its
    # middle away from thumb, label and numeric value.
    for j,k in enumerate((387,491)):
        y=460 if j else 463
        im=screen[3+j]
        for n,x in enumerate([705,859]):
            colors=crop(im,x,y-5,48,10).mean(1)
            if not j and not n:colors=crop(im,774,y-5,45,10).mean(1)
            if not j and n:colors=crop(screen[4],859,455,48,10).mean(1)
            q=np.repeat(colors[:,None,:],8,axis=1)
            mask=np.array([0,0,.1,.72,1,1,.72,.1,0,0])[:,None]
            put(630+10*(j*2+n),640,q,np.full_like(q,[13,26,77]),mask,.97)
    atlas.tofile(D/'glyphs.rgba')
    # 30 letter/endpoint pairs, four header icons, scroll top and bottom,
    # five idle marks, one active orbit, two track endpoints, label and value.
    result=np.zeros((898,46,2),'f')
    for k,a in scan():
        if (0<k<15) or 176<=k<=280 or k>884:continue
        t=page(k);p=t if t<5 else 0
        im=ui(k,a);h=high(im);b=high(ui(k,a,True))
        offset=result[k]
        if not (78<=k<=138 or 517<=k<586):
            # Reject ambiguous edges using adjacent cells on the same row.
            early=k in (305,306,331,332,354,355,356,361,362,377,392)
            for i in range(8 if p else 15):
                x=566+145*(i%3);y=296+32*(i//3)
                for j,u,w in [(0,1,98),(1,104,36)]:
                    guess=fit(h,plane[t],x+u,y-9,w,18,14 if early else 7)
                    offset[2*i+j]=accept(guess,.31 if early else .49,13 if early else 5.7)
            if t==0 or t>=5 or k==332:
                for i in range(2):
                    z=fit(h,plane[t if k!=332 else 0],1000,282+i*89,12,74,14)
                    if z[2]>.43 and abs(z[0])<6:
                        offset[34+i]=[z[0],z[1] if abs(z[1])<12 else 0]
        if not 80<=k<=138:
            for i in range(4):
                q=fit(h,plane[5 if k>=738 else 0],876+32*i,226,18,20,13)
                offset[30+i]=accept(q,.48,12)
            m=np.median(offset[30:34],0)
            for j in range(30,34):
                if np.max(np.abs(offset[j]-m))>1.6:offset[j]=m
        if not 83<=k<=145:
            active=4 if k==515 else (1 if k in (306,355,356) else 0 if k==332 else p)
            for j,(x,y) in enumerate(anchors):
                if active==j:
                    z=fit(b,base[5 if j==0 and k>=735 else j],x-20,y-20,40,40,15)
                    offset[41]=accept(z,.35,12)
                else:
                    z=fit(b,base[0 if j else 4],x-9,y-9,18,18,12)
                    offset[36+j]=accept(z,.47,9)
        if (p in (3,4) and k!=392):
            y=463 if p==3 else 460
            for i,x in enumerate((573,961)):
                z=fit(h,plane[p],x,y-10,66 if not i else 37,20,12)
                offset[44+i]=accept(z,.39,9)
            # Robust centreline of the gold shaft, measured above a dark ground.
            delta=crop(im,650,y-7,296 if p==3 else 123,14).astype('f')
            signal=np.maximum(0,delta[:,:,0]-delta[:,:,2]-28)
            weight=signal.sum(0)
            use=weight>64
            if use.sum()>45:
                centers=(signal*(np.arange(14)[:,None]-6.5)).sum(0)/np.maximum(1,weight)
                X=np.arange(len(weight))
                line=np.polyfit(X[use],centers[use],1)
                offset[42,1],offset[43,1]=np.clip(np.polyval(line,[-3,314 if p==3 else 300]),-3,3)
        if k%150==0:print('anchors',k,flush=True)
    # Never carry a previous shot across a cut. Suppress tiny frame-to-frame
    # registration noise only in near-stationary neighbourhoods.
    result[1:15]=result[0]
    result[885:]=result[884]
    for lo,hi in [(15,77),(81,139),(141,176),(281,305),(307,331),(333,354),(357,361),(363,377),(378,392),(393,515),(517,586),(586,599),(601,669),(669,741),(741,884)]:
        src=result[lo:hi].copy()
        for j in range(1,len(src)-1):
            m=np.median(src[j-1:j+2],axis=0)
            diff=m-src[j]
            result[j+lo]+=np.where(abs(diff)<.39,.55*diff,0)
    result[abs(result)<.07]=0
    assert np.isfinite(result).all() and abs(result).max()<16
    np.rint(result*8).astype('i1').tofile(D/'anchors.bin')
    print('PASS calibration:',result.shape,'max',np.max(abs(result)))

