"""Optional V9 art exporter, Windows or POSIX. Original unmodified reference required.
Uses only the video track. The existing motion curves and registrations are artist inputs.
Run this script instead of calling individual passes. Writes to a new directory only.
"""
from pathlib import Path
import os,sys,tempfile,subprocess,shutil,argparse
import numpy as np
import cv2 as cv
def read(k):
    r=cv.imread(str(cache/f'{k}.png'))
    if r is None:raise ValueError('Missing pose '+str(k))
    return r[:,:,::-1].copy()
def get(k):
    return cv.imread(str(cache/f'brush{k}.png'))[:,:,::-1].copy()
def prepare():
    cap=cv.VideoCapture(str(clip))
    assert (int(cap.get(3)),int(cap.get(4)))==(1280,720)
    H=np.fromfile(here/'dolly.bin','<f8').reshape(-1,3,3)
    for k in range(742):
        assert cap.grab()
        if k not in (176,491,667,741):continue
        img=cap.retrieve()[1]
        if k==176:assert cv.imwrite(str(cache/f'brush{k}.png'),img)
        else:
            z=cv.warpPerspective(img,H[k]@U,(900,450),flags=cv.INTER_LINEAR|cv.WARP_INVERSE_MAP)
            assert cv.imwrite(str(cache/f'{k}.png'),z)
    cap.release()
def main():
    global cache,here,D,clip,R,U,Y,X
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('clip',type=Path);parser.add_argument('--ffmpeg',default='ffmpeg')
    parser.add_argument('--out',type=Path,required=True)
    opt=parser.parse_args()
    here=Path(__file__).resolve().parent;clip=opt.clip.resolve(strict=True)
    D=opt.out.resolve()
    if D.exists() and any(D.iterdir()):raise SystemExit('Please give a new or empty output directory.')
    D.mkdir(parents=True,exist_ok=True)
    cv.setNumThreads(2)
    U=np.array([[1.,0.,225.],[0.,1.,130.],[0.,0.,1.]])
    Y,X=np.mgrid[:450,:900];X+=225;Y+=130
    assets=here.parent/'app/src/main/assets'
    for f in ('camera.bin','flow.otf','OFL.txt'):shutil.copyfile(assets/f,D/f)
    R={'light':np.fromfile(D/'camera.bin','<f4').reshape(898,17)[:,16]}
    with tempfile.TemporaryDirectory(dir=D.parent) as scratch:
        cache=Path(scratch)
        for name in ('make_art','bloom','engrave'):
            args=[sys.executable,str(here/(name+'.py')),str(clip),'--out',str(D)]
            if name=='make_art':args+=['--ffmpeg',opt.ffmpeg]
            subprocess.run(args,check=True,cwd=cache)
        prepare()
        atlas=np.zeros((1024,1024,4),'u1')
        atlas[:512]=np.fromfile(D/'glyphs.rgba','u1').reshape(512,1024,4)
        atlas.tofile(D/'glyphs.rgba')
        glass()
        from pigment import bake
        bake(clip,D)
        from letterpress import plate
        plate(D,clip)
        from stabilize import damp
        damp(D)
        from anchors import register
        register(D,clip)
        from relight import lift
        lift(D,clip)
        from ground import finish
        finish(D,clip)
        from scatter import refine
        refine(D,clip)
        from clarity import finish as enhance_display
        enhance_display(D)
    print('Complete:',D)

def glass():
    def b(t):return np.clip(np.rint(t),0,255).astype('u1')
    def sat(t):return np.clip(t,0,1)
    def blur(t,r):return cv.GaussianBlur(t,(0,0),r)
    def mix(a,b,t):return a+(b-a)*t[...,None]
    def crop(q,x,y,w,h):return q[y-130:y-130+h,x-225:x-225+w]
    def node(q,z,u,fall,ambient):
     # Estimate opaque ink and the local glass by observing the same control at
     # two different exposures. The colour of the blue paint remains independent.
     m=np.maximum(np.max((q-u)/(256-u),2),np.max((u-q)/(u+1),2))
     bright=np.maximum.reduce([q.min(2)-42,z.min(2)-14,(q[:,:,0]-q[:,:,2])*.82])
     ink=sat((bright-7)/45)
     alpha=np.maximum(ink,np.maximum(m*.97,ambient))
     alpha=sat(alpha)*fall
     rgb=u+(q-u)/np.maximum(alpha[...,None],.05)
     pixel=b(np.dstack([rgb,alpha*255]))
     pixel[pixel[:,:,3]<=2]=0
     return pixel
    A=np.fromfile(D/'glyphs.rgba','u1').reshape(1024,1024,4)
    S=np.fromfile(D/'sky.rgba','u1').reshape(900,1800,4)
    dry=S[:450,:900,:3].astype('f')
    normal=read(667).astype('f');dark=read(741).astype('f')
    Y1,X1=np.mgrid[:24,:102].astype('f')
    feather=sat((np.minimum(X1,101-X1)+.35)/4)*sat((np.minimum(Y1,23-Y1)+.35)/3.5)
    for i in range(15):
     x=566+145*(i%3);y=284+32*(i//3)
     fg,dim,ground=[crop(q,x,y,102,24) for q in (normal,dark,dry)]
     atlasX=112*(i%9);atlasY=28*(i//9)
     A[atlasY:atlasY+24,atlasX:atlasX+102]=node(fg,dim,ground,feather,.17)
     A[364+atlasY:388+atlasY,atlasX:atlasX+102]=node(dim,dim,ground*.38,feather,.24)
    # Soft shade on the unoccupied background is continuous, not 15 burnt-in marks.
    def band(z,l,r,p=6):return sat((z-l)/p)*sat((r-z)/p)
    shade=band(X,560,1004,14)*band(Y,278,440,12)
    # A clean region behind the tab icons; keep the ring free of a permanent highlight.
    for j in range(4):
     tex=S[450*(j//2):450*(j//2+1),900*(j%2):900*(j%2+1),:3]
     q=tex.astype('f')
     q=mix(q,q*np.array([.945,.94,.944]),shade)
     tex[:]=b(q)
    # A front-on high-contrast selection ring retains all of the stippled filaments.
    for i,(y,active,idle) in enumerate([(265,normal,read(491).astype('f')),(441,read(491).astype('f'),normal)]):
     yy,xx=np.mgrid[-32:32,-32:32].astype('f')+.5
     r=np.hypot(xx,yy)
     x0=584+68*i
     a=crop(active,275,y-32,64,64);u=crop(idle,275,y-32,64,64)
     A[247:311,x0:x0+64]=node(a,a,u,band(r,8,30,4),.19)
    # The apparent header dot in the original is a separate paint star.
    A.tofile(D/'glyphs.rgba')
    S.tofile(D/'sky.rgba')
    wall=np.fromfile(D/'backdrop.rgb','u1').reshape(360,640,3)
    wall=cv.resize(wall,(1280,720),interpolation=cv.INTER_LINEAR).astype('f')
    new=get(176).copy()
    mask=np.zeros((720,1280),'u1')
    mask[227:261,932:963]=255
    new=cv.inpaint(new,mask,4,cv.INPAINT_TELEA)
    y,x=np.mgrid[:720,:1280]
    zone=band(y,55,626,20)*sat((x-219)/14)
    b(mix(wall,new.astype('f'),zone)).tofile(D/'backdrop.rgb')
    print('glazing ready',A.shape, S.shape)
    
    

if __name__=="__main__":main()
