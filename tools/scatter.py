"""Calibrate incident light in the moving paint's coordinate system.

Only RGB transmittance of already existing material nodes is adjusted. No
new time keys or images. Protect the release, the entire instrument layer,
the inactive navigation, cursor highlights, silhouettes and unpainted glass.
"""
from pathlib import Path
import struct
import cv2 as cv
import numpy as np
from pigment import recs,byte,project,U,sat
from anchors import load_frames

def refine(dst,clip=None,frames=None):
    dst=Path(dst)
    path=dst/'advection.bin'
    field=bytearray(path.read_bytes())
    camera=np.fromfile(dst/'damped.bin','<f4').reshape(898,17)
    offset=8;observations={}
    for a,b,left,right,n in recs():
        assert struct.unpack_from('<5H',field,offset)==(a,b,left,right,n)
        offset+=10
        for i in range(n+1):
            k=round(left+(right-left)*i/n)
            if (24<=k<=175 or 281<=k<=883) and k not in (491,667):
                observations.setdefault(k,[]).append((a,b,offset))
            offset+=8*151*76
    assert offset==len(field)
    def scan():
        return enumerate(frames) if frames is not None else load_frames(clip)
    sheets=[]
    for i in range(8):
        m=np.fromfile(dst/('oil%d.rgba'%i),'u1').reshape(900,1800,4)
        for j in range(4):
            y=j//2*450;x=j%2*900
            sheets.append(np.ascontiguousarray(m[y:y+450,x:x+900]))
    # Quadrature at two logical pixels; match locations at cell corners.
    y,x=np.mgrid[:226,:451].astype('f')*2
    def expand(t):return cv.remap(t,x/6,y/6,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
    def reduce(t):return cv.GaussianBlur(t,(9,9),1.52)[::3,::3]
    X=x+225;Y=y+130
    plate=sheets[25]
    base=cv.remap(plate[:,:,3],x-.5,y-.5,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
    mask=sat((base.astype('f')-208)/45)
    mask*=sat((X-241)/13)*sat((1117-X)/14)*sat((Y-140)/10)*sat((571-Y)/12)
    mask*=1-sat((355-X)/10)*sat((Y-204)/11)*sat((500-Y)/13)
    mask*=1-sat((X-320)/6)*sat((424-X)/6)*sat((Y-250)/9)*sat((475-Y)/10)
    protect=sat((X-537)/9)*sat((1028-X)/9)*sat((Y-264)/8)*sat((461-Y)/8)
    def within(mx,my,x0,y0,x1,y1):
        return (mx>x0)&(mx<x1)&(my>y0)&(my<y1)
    def sample(img,dx,dy):
        return cv.remap(img,x+dx-.5,y+dy-.5,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
    def pose(k,observed):
        # Exclusion in both planes prevents painting the moving letters,
        # sliders and selection ring into the background on steep tilts.
        p=camera[k];h=project(p);ih=np.linalg.inv(project(p[8:]))
        uv=cv.perspectiveTransform(np.dstack((X,Y)),ih)
        mx,my=uv[:,:,0],uv[:,:,1]
        blocked=within(mx,my,550,271,1025,452)|within(mx,my,862,209,1010,262)
        if 376<=k<=515:blocked|=within(mx,my,547,433,1013,488)
        if 453<=k<=606:blocked|=within(mx,my,298,188,635,277)
        blocked|=within(X,Y,852,202,1021,264)
        xy=cv.perspectiveTransform(np.dstack((X,Y)),h)
        target=cv.remap(observed,xy[:,:,0]-.5,xy[:,:,1]-.5,cv.INTER_LINEAR).astype('f')
        weight=mask*(1-protect)*(~blocked)
        weight*=within(xy[:,:,0],xy[:,:,1],8,8,1272,712)
        if 77<=k<=151:weight*=sat((X-380)/40)
        if 284<=k<=408:weight*=sat((X-340)/186)
        neutral=(target.min(2)>140)&(np.ptp(target,axis=2)<35)
        weight*=1-cv.dilate(neutral.astype('u1'),np.ones((5,5),'u1'))
        for a,b,off in observations[k]:
            view=np.frombuffer(field,'u1',count=151*76*8,offset=off).reshape(76,151,8)
            uv=expand(view[:,:,:4].astype('f')*.25-32)
            color=expand(view[:,:,4:].astype('f')/255.)
            first=sample(sheets[a],uv[:,:,0],uv[:,:,1]).astype('f')
            second=sample(sheets[b],uv[:,:,2],uv[:,:,3]).astype('f')
            rgba=first+color[:,:,:1]*(second-first)
            rgb=rgba[:,:,:3]
            m=weight*sat((rgba[:,:,3]-228)/26)
            illumination=np.minimum(1,color[:,:,1:]*p[16])
            delta=target-rgb*illumination
            # A robust, compact kernel. Reject high-gradient mismatches
            # rather than trying to turn a displaced brush into new pigment.
            good=m*sat((84-np.abs(delta).max(2))/52)
            energy=reduce(good)
            corr=reduce(np.clip(delta,-32,32)*good[:,:,None])
            den=reduce(rgb*good[:,:,None])
            change=corr/(den+12)/max(.38,float(p[16]))
            change=np.clip(change,-.18,.18)*sat((energy-.12)/.55)[:,:,None]
            old=view[:,:,5:].astype('f')
            view[:,:,5:]=byte(old+change*245.)
    seen=0
    for k,im in scan():
        if k in observations:
            pose(k,im)
            seen+=1
            if seen%90==0:print('illumination',seen,flush=True)
    assert seen==len(observations)
    path.write_bytes(field)
    print('PASS controlled illumination:',seen,'material knots')
