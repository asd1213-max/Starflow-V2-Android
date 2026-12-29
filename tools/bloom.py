"""Optional V5 brush rig baker; input must be the user's untrimmed original.
Run after make_art.py. Transparent ink only, not a captured window or a video stream.
"""
import argparse, struct
from pathlib import Path
import cv2 as cv, numpy as np
cv.setNumThreads(2)
def sat(x):return np.clip(x,0.,1.)
def byte(x):return np.clip(np.rint(x),0,255).astype('u1')
def blur(a,s):return cv.GaussianBlur(a,(0,0),s)
def dilate(a,n):return cv.dilate(a,np.ones((n,n),'u1'))
def shot(k):
    # Reference coordinates of the sun and the dolly. The first 54 ticks have their own rig.
    a=np.array([(220,1.565,546,364),(225,1.52,531,364),(230,1.46,516,366),
        (235,1.42,503,367),(240,1.38,493,368),(245,1.35,484,369),(250,1.31,478,369),
        (255,1.26,474,369),(260,1.21,474,369),(265,1.16,478,369),(270,1.10,485,369),
        (275,1.04,494,368),(280,1,500,367)])
    return [np.interp(k,a[:,0],v) for v in a.T[1:]]
def stroke(k,f,bg):
    # Reject stationary cursor and everything outside the brush's advancing contour.
    d=cv.absdiff(f,bg).max(2);v=blur(d.astype('f'),1.24)
    y,x=np.mgrid[:720,:1280].astype('f')
    t=np.array([(177,668,342,56,53),(182,673,355,89,88),(189,657,355,101,100),
                (194,633,356,117,98),(198,616,359,126,115),(203,578,346,172,138),
                (208,575,335,209,161),(218,550,315,247,230),(225,542,302,278,249),
                (236,565,315,305,273),(241,544,321,323,280)])
    a,b,w,h=[np.interp(k,t[:,0],i) for i in t.T[1:]]
    p=np.maximum(abs(x-a)/w,abs(y-b)/h)
    # Matte is constrained by a dilated, connected high-contrast interior.
    ink=(v>17)&(p<1)
    n,lab,stats,_=cv.connectedComponentsWithStats(ink.astype('u1'))
    keep=stats[:,4]>25;keep[0]=False
    base=keep[lab].astype('u1')
    B=dilate(base,13);left,top,W,H=cv.boundingRect(B)
    assert W>0 and H>0
    window=np.s_[top:top+H,left:left+W]
    f=f[window].astype('f');bg=bg[window].astype('f')
    matte=sat((v[window]-5)/32)*blur(dilate(base[window],9).astype('f'),.8)
    # A small residual minimum opacity makes decontamination stable at cobalt-on-cobalt edges.
    matte=np.maximum(matte,np.max(np.where(f>=bg,(f-bg)/(256-bg),(bg-f)/(bg+1)),axis=2)*sat((v[window]-5)/9)*B[window])
    rgb=bg+(f-bg)/np.maximum(.055,matte[...,None])
    rgb=byte(rgb)
    rgb[matte<.01]=0
    image=np.dstack([rgb,byte(255*matte)])
    return left,top,image
def pack(images):
    rects=[]
    for scale in [1.,.96,.91,.86,.81,.75,.69,.62]:
        rects=[]
        for k,(x,y,a) in images.items():
            h,w=a.shape[:2]
            fac=1 if k<=206 else (1 if k<211 else .85)*scale
            rects.append([k,x,y,w,h,0,0,int(w*fac+.5),int(h*fac+.5),max(4,round(w/6)),max(4,round(h/6))])
        skyline=np.zeros(2048,'i')
        for r in sorted(rects,key=lambda a:-a[8]):
            w,h=r[7]+4,r[8]+4
            maxima=np.lib.stride_tricks.sliding_window_view(skyline,w).max(axis=1)
            x=int(np.argmin(maxima));y=int(maxima[x])
            r[5:7]=x+2,y+2
            skyline[x:x+w]=y+h
        if skyline.max()<=2048:break
    assert skyline.max()<=2048
    print('Rig keys:',len(rects),'atlas height:',skyline.max(),'later scale:',scale)
    return rects
def warpfield(a,b):
    # Travel vectors are estimated on isolated pigment, with no wallpaper velocity.
    A=np.zeros((560,700),'u1');B=A.copy();mask=A.copy()
    for (x,y,t),dest in ((a,A),(b,B)):
        x-=220;y-=53;h,w=t.shape[:2]
        gray=cv.cvtColor(t[:,:,:3],cv.COLOR_RGB2GRAY)
        dest[y:y+h,x:x+w]=byte((.8*gray+48)*(t[:,:,3]/255))
    x,y,t=b
    mask[y-53:y-53+t.shape[0],x-220:x-220+t.shape[1]]=t[:,:,3]
    flow=cv.calcOpticalFlowFarneback(A,B,None,.5,4,21,4,5,1.1,0)
    return np.clip(blur(flow,2.1),-29.,29.),blur(mask,1.5)
def bake(source,dst):
    dst.mkdir(parents=True,exist_ok=True)
    cap=cv.VideoCapture(str(source));cut={};mat=[];keys=[*range(177,213),*range(213,240,3),240]
    ay,ax=np.mgrid[:101,:201].astype('f')*4.5
    ax+=225;ay+=130
    for k in range(281):
        assert cap.grab(),k
        if k<176 or (k!=176 and k not in keys and k<228):continue
        f=cv.cvtColor(cap.retrieve()[1],cv.COLOR_BGR2RGB)
        if k==176:
            bg=f;assert bg.shape==(720,1280,3)
            # The apparent launch glint at x=690 in the empty shot is actually
            # the ridge of the wallpaper. Preserve it; remove only the pointer.
            mask=np.zeros(bg.shape[:2],'u1');mask[224:262,929:970]=255
            clean=cv.inpaint(bg,mask,4,cv.INPAINT_TELEA)
            wall=np.fromfile(dst/'backdrop.rgb','u1').reshape(360,640,3)
            u=cv.resize(clean,(640,360),interpolation=cv.INTER_AREA)
            y,x=np.mgrid[:360,:640]
            zone=sat((x-111)/11)*sat((y-24)/16)*sat((316-y)/14)
            byte(wall+(u.astype('f')-wall)*zone[...,None]).tofile(dst/'backdrop.rgb')
            continue
        if k in keys:cut[k]=stroke(k,f,bg)
        if k>=228:
            z,x,y=shot(k)
            px=(ax-500)*z+x;py=(ay-367)*z+y
            f1=cv.absdiff(f,bg).max(2)
            valid=(px>183)&(py>53)&(py<616)&(px<1250)
            m=sat((cv.blur(f1,(5,5)).astype('f')-8)/13)
            m=cv.remap(m,px.astype('f'),py.astype('f'),cv.INTER_LINEAR)
            mat.append(m*valid)
    cap.release()
    # Coverage in panel coordinates. The plate remains one continuously flowing
    # live surface; its edges can fold back and separate from the main stroke.
    data=np.stack(mat)
    for i in range(1,len(data)-1):
        data[i]=np.maximum(data[i],np.minimum(data[i-1],data[i+1]))
    for i,q in enumerate(data):
        q=np.maximum(q,cv.morphologyEx(q,cv.MORPH_CLOSE,np.ones((3,3),'u1'))*.81)
        # Paint the right wing through the crop edge, not just where visible in the reference.
        z,x,y=shot(i+228);px=(ax-500)*z+x
        q=np.maximum(q,sat((px-1269)/9)*sat((i-28)/6))
        q=np.maximum(q,sat((i-43)/7))
        data[i]=blur(q,.48)
    byte(data*255).tofile(dst/'edge.bin')
    atlas=np.zeros((2048,2048,4),'u1')
    rects=pack(cut)
    with (dst/'petals.bin').open('wb') as file:
        file.write(struct.pack('<H',len(rects)))
        for idx,r in enumerate(rects):
            k,x,y,w,h,s,t,p,q,n,m=r
            file.write(struct.pack('<11H',*r))
            a=cut[k][2]
            atlas[t:t+q,s:s+p]=cv.resize(a,(p,q),interpolation=cv.INTER_AREA)
            fy,fx=np.mgrid[:m+1,:n+1].astype('f')
            X=(x-220-.5)+fx*w/n;Y=(y-53-.5)+fy*h/m
            data=[]
            for j in (max(idx-1,0),min(idx+1,len(rects)-1)):
                field,alpha=warpfield(cut[k],cut[rects[j][0]])
                v=cv.remap(field,X,Y,cv.INTER_LINEAR)
                coverage=cv.remap(alpha,X+v[:,:,0],Y+v[:,:,1],cv.INTER_LINEAR)
                data.extend([byte(v[:,:,0]*4+128),byte(v[:,:,1]*4+128),coverage])
            file.write(np.dstack(data).tobytes())
    atlas.tofile(dst/'bloom.rgba')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument("clip",type=Path)
    p.add_argument("--out",type=Path,default=Path(__file__).resolve().parents[1]/'app/src/main/assets')
    opt=p.parse_args()
    bake(opt.clip,opt.out)

