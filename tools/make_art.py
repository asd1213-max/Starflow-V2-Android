"""Standard pigment and velocity field pass. Use rebuild_art.py for a complete V5 export.
Requires the user-supplied 33.25 s, 1280x720 clip. Do not use a re-encoded copy.
Not run by either Android build. Requires numpy, opencv-python-headless, Pillow
and ffmpeg. The input is read-only; no audio is decoded or retained.
"""
from pathlib import Path
import os, sys, tempfile, subprocess, argparse
import numpy as np
from PIL import Image
import cv2 as cv
def gray(a):return a@np.array([.299,.587,.114])
def read(k):
    path='work/ref/%02d.png'%k if isinstance(k,int) else k
    return np.asarray(Image.open(path).convert('RGB'),dtype=np.float32)
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('clip',type=Path)
parser.add_argument('--ffmpeg',default='ffmpeg')
parser.add_argument('--out',type=Path,default=Path(__file__).resolve().parents[1]/'app/src/main/assets')
args=parser.parse_args()
source=args.clip.resolve(strict=True)
assets=args.out.resolve()
assets.mkdir(exist_ok=True,parents=True)
video=cv.VideoCapture(str(source))
if (int(video.get(3)),int(video.get(4)))!=(1280,720) or not 980<=video.get(7)<=1010:
    raise SystemExit('Input must be the original 1280 x 720, 30 fps reference clip.')
video.release()
cv.setNumThreads(3)
def decode(vf,out):
    subprocess.run([args.ffmpeg,'-v','error','-nostdin','-y','-i',str(source),
        '-an','-vf',vf,'-fps_mode','vfr',out],check=True)
def bake():
    Path('work/ref').mkdir(parents=True,exist_ok=True)
    decode("fps=2,select='eq(n,33)+eq(n,37)+eq(n,44)'","work/ref/t%d.png")
    for i,k in enumerate([34,38,45],1):
        Path(f'work/ref/t{i}.png').rename(f'work/ref/{k}.png')
    decode("fps=30,select='eq(n,176)'","work/ref/extra%d.png")
    """Build the clean matte, backdrop and measured motion paths from the supplied clip.
    The resulting runtime assets contain no functional controls or encoded video."""


    dst=assets
    def write(file,a):cv.imwrite('work/'+file,cv.cvtColor(a.clip(0,255).astype('uint8'),cv.COLOR_RGBA2BGRA if a.shape[-1]==4 else cv.COLOR_RGB2BGR))
    def byte(a):return a.clip(0,255).round().astype(np.uint8)
    def sat(x):return np.clip(x,0,1)
    def blur(a,r):return cv.GaussianBlur(a,(0,0),r)
    def blend(a,b,t):return a+(b-a)*t[:,:,None]
    def png(k):return read(k).astype('f')
    def poly(pts):
     m=np.zeros((720,1280),'f')
     cv.fillPoly(m,[np.asarray(pts,np.int32)],1)
     return m
    Y,X=np.mgrid[:720,:1280].astype('f')
    def box(x,y,w,h,smooth=0):
     q=((X>=x)&(X<x+w)&(Y>=y)&(Y<y+h)).astype('f')
     return blur(q,smooth) if smooth else q
    def disc(x,y,rx,ry):return np.hypot((X-x)/rx,(Y-y)/ry)
    def patch(pic,m,r=4):
     return cv.inpaint(byte(pic),byte(m*255),r,cv.INPAINT_TELEA).astype('f')
    def crop(im):return im[130:580,225:1125]
    a=png(45);bg=png("work/ref/extra1.png")
    # Remove cursor and launch glyph before smoothing. Replace desktop icons/captions
    # with continuous falloff of the wallpaper and remove all edges of the recording.
    wall=patch(bg,box(934,221,33,38)+box(659,295,65,88),8)
    xm=np.maximum(X,222.0)
    wall=cv.remap(wall,xm,Y,cv.INTER_CUBIC,borderMode=cv.BORDER_REPLICATE)
    t=sat((X-135)/101);t=t*t*(3-2*t)
    dark=np.stack((1+Y*.008,9+Y*.024,18+Y*.05),2)
    wall=blend(dark,wall,t)
    wall=blend(wall,dark,.98*sat((76-Y)/10)*sat((363-X)/38))
    # Use adjacent colours to remove the small logo on the top left, not a patch of black.
    for y in range(80):
     wall[y,:345]=wall[80,:345]*(.63+.37*y/80)
    wall=blend(wall,blur(wall,26),sat((370-X)/40)*sat((117-Y)/26))
    wall=blend(wall,blur(wall,28),sat((Y-574)/32)*sat((X-830)/140))
    wall=blur(wall,3.2)
    write("wall.jpg",wall)
    byte(cv.resize(wall,(640,360),interpolation=cv.INTER_AREA)).tofile(dst/'backdrop.rgb')
    # Suppress capture noise. Color-key only near the traced contour; the core is
    # opaque even where the cobalt brush and background have identical colours.
    dist=np.max(abs(a-bg),axis=2)
    delta=blur(dist,.85)
    arc=poly([(435,156),(404,172),(378,203),(356,246),(345,275),(336,328),(334,373),(344,431),(364,471),(398,507),(451,532),(423,547),(372,553),(335,542),(306,520),(281,485),(263,444),(254,401),(253,355),(261,294),(271,256),(292,214),(317,189),(355,165),(398,156)])
    base=poly([(352,282),(369,241),(401,210),(463,180),(496,167),(561,173),(611,181),(666,172),(724,164),(786,176),(896,192),(960,186),(997,177),(1032,165),(1067,169),(1053,188),(1086,192),(1062,215),(1022,230),(1095,227),(1081,269),(1061,302),(1096,295),(1063,341),(1087,355),(1075,399),(1059,440),(1032,465),(994,491),(936,514),(871,526),(765,523),(681,506),(613,517),(508,522),(431,521),(376,486),(354,427),(372,365),(369,350),(348,320)])
    # Divide into explicit inner matte and narrow adaptive perimeter.
    def matte(m,d=11):
     t=cv.distanceTransform(byte(m),cv.DIST_L2,5)-cv.distanceTransform(byte(1-m),cv.DIST_L2,5)
     return np.maximum(sat((t-1)/d),sat((delta-8)/15)*sat((t+d)/4))
    alpha=matte(arc,8)
    mm=matte(base,12)
    # asymmetric bristle tips on the right, tiny void between the two pieces
    outer=poly([(964,183),(986,162),(1103,147),(1114,304),(1101,420),(1030,471),(1015,401),(1036,280),(984,215)])
    mm=mm*(1-outer)+outer*np.maximum(sat((delta-7)/15),poly([(968,193),(1032,185),(1039,211),(1026,265),(1055,246),(1034,316),(1054,319),(1033,360),(1028,387),(1038,408),(1000,452),(935,438)]))
    gap=poly([(327,221),(404,170),(443,172),(404,210),(367,276),(346,310),(346,343),(386,364),(350,435),(382,485),(349,474),(329,415),(329,341),(348,250)])
    # Recover any remaining small transparent cuts from the background signal.
    alpha=np.maximum(mm,alpha)
    alpha*=1-gap*(1-sat((delta-10)/13))
    alpha=blur(alpha,.68)
    # Layer from the empty panel transition supplies the painting behind the grid.
    empty=png(38)
    plate=blend(a,empty,box(554,277,157,164,2))
    # Selected nav halo is a separate moving ornament. Inactive icon positions come from
    # another instant when the fifth item was selected.
    idle=png(34)
    plate=blend(plate,idle,blur((disc(307,264,30,34)<1).astype('f'),1.6))
    nav=[(307,265),(297,309),(294,353),(296,397),(307,441)]
    # Separate small ornaments. Extract the paint rather than rectangular
    # screenshots; the menu, words, switches and painting are independent.
    atlas=np.zeros((256,256,4),'u1')
    def tile(xx,yy,im,alpha):
        h,w=im.shape[:2]
        atlas[yy:yy+h,xx:xx+w]=np.dstack([byte(im),byte(255*sat(alpha))])
    def patchAt(pic,x,y,w,h):
        return pic[y-h//2:y+h//2,x-w//2:x+w//2].copy()
    # The gold selection ring can travel over all five positions. Difference
    # keying removes the crescent underneath; keep the hole fully transparent.
    ref=patchAt(a,307,265,64,64)
    ground=patchAt(idle,307,265,64,64)
    yy,xx=np.mgrid[-32:32,-32:32].astype('f')+.5
    radius=np.hypot(xx,yy)
    warm=sat((ref[:,:,0]-ref[:,:,2]+22)/65)
    opaque=sat((ref[:,:,0]-ground[:,:,0]-8)/65)*sat((radius-9)/4)*sat((28-radius)/5)*warm
    tile(0,0,ref,blur(opaque,.32))
    # Off and on paint, in a transparent 44 x 24 cell. Mid-states are drawn
    # dynamically as a sliding knob; these endpoints retain the tiny bristles.
    for j,(x,y) in enumerate([(833,296),(978,296)]):
        paint=patchAt(a,x,y,44,24)
        lumin=gray(paint)
        edge=np.maximum(sat((lumin-24)/24),sat((paint[:,:,2]-69)/35))
        yy,xx=np.mgrid[-12:12,-22:22].astype('f')+.5
        gate=sat((10-np.hypot(np.maximum(abs(xx)-11,0),yy))/2)
        core=sat((6.3-np.hypot(np.maximum(abs(xx)-9,0),yy))/1.8)
        tile(68+j*48,0,paint,blur(np.maximum(gate*edge,core),.45))
    def glyph(src,x,y,w,h,u,v):
        patch=patchAt(src,x,y,w,h)
        # Estimate and subtract the local dark backing to isolate the ink.
        ink=patch.min(2)
        under=cv.morphologyEx(ink,cv.MORPH_OPEN,np.ones((5,5),'u1'))
        alpha=sat((ink-np.minimum(under,43)-4)/158)
        tile(u,v,np.ones_like(patch)*255,alpha)
    for i,(x,y) in enumerate(nav):
        glyph(idle if not i else a,x,y,20,20,2+24*i,68)
    for i,x in enumerate([885,917,949,981]):
        glyph(a,x,236,20,20,2+24*i,92)
    glyph(a,723,297,16,16,132,68)
    # Make the painted slider rail and moving thumb two separate ornaments.
    for j,(x,y) in enumerate([(833,296),(978,296)]):
        knob=patchAt(a,x+(-9 if not j else 9),y,18,18)
        yy,xx=np.mgrid[-9:9,-9:9].astype('f')+.5
        tile(160+j*22,0,knob,sat((7.6-np.hypot(xx,yy))/1.9))

    mask=sum((disc(x,y,12.5,12)<1) for x,y in nav)
    # Header icons, tiny pointer dot, the scrollbar and residual artwork-independent UI.
    mask=mask+box(875,225,118,25)+box(998,282,19,79)+box(907,307,32,20)
    plate=patch(plate,mask,4)
    # Separate illustration and control layers. A few very fine background lines
    # pass beneath the controls; these come from the adjacent control-free frame.
    # Remove the original text, including the line near the bottom that belongs to
    # a different page.
    ramp=sat((X-557)/136)
    wash=(.70*ramp+.16*sat((X-533)/25))*sat((Y-272)/17)*sat((447-Y)/21)
    navy=np.stack([11+4*np.sin(X/47+Y/41),24+6*np.cos((Y-339)/33)+2*np.sin(X/40),70+12*np.cos((Y-338)/32)+6*np.sin(X/72)],2)
    co=empty.copy()
    hole=box(695,345,227,29)+box(582,409,430,26)+box(908,308,30,20)+box(990,271,27,121)
    co=blend(co,navy,blur(hole.clip(0,1),3))
    gate=sat((Y-272)/9)*sat((449-Y)/13)*sat((X-648)/30)*sat((1020-X)/15)
    plate=blend(plate,co,gate)
    plate=blend(plate,navy,wash*sat((1032-X)/30)*(.36+.12*sat((698-X)/105)))
    # Fade under the first text column to roughly match the observed contrast.
    zone=sat((X-531)/58)*sat((Y-277)/12)*sat((434-Y)/15)*sat((720-X)/60)
    plate=blend(plate,navy,zone*.065)
    plate=blend(plate,navy,box(655,439,322,23,5)*.86)
    # Denoise/Tiny unsharp mask to restore bristle edges lost to the source encode.
    plate=plate+.43*(plate-blur(plate,1.1))
    plate=byte(plate)
    al=byte(alpha*255)
    # Color bleed along transparent margins prevents dark fringes with bilinear sampling.
    tmp=plate.copy();valid=al>165
    for _ in range(3):
     p=cv.blur(tmp.astype('f')*valid[...,None],(3,3));w=cv.blur(valid.astype('f'),(3,3))
     grow=(w>.01)&(~valid)
     tmp[grow]=byte(p[grow]/w[grow,None]);valid|=grow
    tmp[al<110]=tmp[al<110]*valid[al<110,None]
    canvas=np.dstack([tmp,al])
    # Four independent paint samples within one atlas. Only the flowing
    # material changes between tiles, never the letters, buttons or stars.
    # The UV mesh moves continuously across phase boundaries (no flipbook).
    panel=crop(canvas).copy()
    # Approximate additive exposure in straight-alpha ImGui, independent of
    # the controls. Keep the original blue hue at the top of the light ramp.
    hi=cv.resize(panel.astype('f'),(225,112),interpolation=cv.INTER_AREA)
    mx=hi[:,:,:3].max(2)
    rgb=hi[:,:,:3]*(255/np.maximum(1,mx))[:,:,None]
    weight=sat(.17*mx/np.maximum(1,255-mx))
    tile(0,128,rgb,weight*hi[:,:,3]/255)
    # Separate one painted star tip for the rotating launch gesture. Two
    # independently registered frames provide the foreground and backdrop.
    cap=cv.VideoCapture(str(source))
    for _ in range(176):assert cap.grab()
    clean=cap.read()[1][:,:,::-1].copy()
    for _ in range(9):ok,seed=cap.read()
    cap.release();assert ok
    seed=seed[:,:,::-1]
    cropStar=lambda image:image[301:397,609:705].astype('f')
    gold,under=cropStar(seed),cropStar(clean)
    yy,xx=np.mgrid[-48:48,-48:48].astype('f')+.5
    key=sat((gold[:,:,0]-under[:,:,0]-6)/150)
    key=np.maximum(key,sat((gold[:,:,1]-under[:,:,1]-8)/145))
    key*=sat((47-np.hypot(xx,yy))/5)
    key=blur(key,.59)
    ink=under+(gold-under)/np.maximum(key[:,:,None],.09)
    tile(160,30,ink,key)
    atlas.tofile(assets/'ornaments.rgba')
    guard=np.maximum.reduce([box(554,279,464,170),box(873,222,124,31),box(235,140,110,412)])
    guard=blur(cv.dilate(guard,np.ones((7,7),'u1')),3.3)
    guard=np.maximum(guard,box(657,439,310,22,4))
    area=(1-crop(guard))*sat((crop(alpha)-.50)/.48)
    ay,ax=np.mgrid[130:580,225:1125]
    for sx,sy,rr in [(459,251,24),(501,367,26),(408,339,18),(603,250,24),(578,222,10)]:
        area*=sat((np.hypot(ax-sx,ay-sy)-rr)/9)
    tiles=[panel]
    src=cv.VideoCapture(str(source))
    variants={}
    for _ in range(486):assert src.grab()
    for frame in range(486,704):
        ok=src.grab();assert ok
        if frame in (492,560,686):
            raw=src.retrieve()[1][:,:,::-1].astype('f')
            tex=crop(raw)
            if frame==686:tex=tex*(.844+.15*sat((tex-145)/90))
            tex+=.74*(tex-blur(tex,1.13))
            variants[frame]=np.dstack([byte(blend(panel[:,:,:3].astype('f'),tex,area)),panel[:,:,3]])
    src.release()
    tiles.extend(variants[i] for i in [686,492,560])
    rgba=np.vstack((np.hstack(tiles[:2]),np.hstack(tiles[2:])))
    rgba.tofile(dst/'sky.rgba')
    write("plate.png",rgba)
    write("clean.png",blend(wall,plate,alpha))
    np.save('work/alpha.npy',alpha)
    print('bounds at 0.5:',cv.boundingRect(byte(alpha>.5)),'area',round(alpha.sum()))
    print('wall samples',np.min(wall),np.max(wall),np.percentile(gray(wall),[25,50,90,99]))



    def calc():
     cap=cv.VideoCapture(str(source))
     for _ in range(669):assert cap.grab()
     V=[]
     for i in range(669,722):
      ok,fr=cap.read();assert ok
      if (i-669)%2:continue
      g=cv.cvtColor(fr,cv.COLOR_BGR2GRAY)[130:580,225:1125]
      if i>669:
       v=cv.calcOpticalFlowFarneback(last,g,None,.51,3,15,3,5,1.1,0)*15
       V.append(np.clip(v,-92,92))
      last=g
     V=np.stack(V)
     cap.release()
     return np.sort(V,axis=0)[2:-2].mean(0)
    if not Path('work/v.npy').is_file():np.save('work/v.npy',calc())
    V=np.load('work/v.npy')
    V=cv.GaussianBlur(V,(0,0),2.1)
    M=np.load('work/alpha.npy')[130:580,225:1125]
    Y,X=np.mgrid[:450,:900].astype('f');X+=225;Y+=130
    def sat(x):return np.clip(x,0,1)
    def spline(pts):
     from numpy import interp
     x,y=zip(*pts)
     center=np.interp(X,x,y)
     return center,np.gradient(center,axis=1)
    top,dt=spline([(360,265),(392,232),(433,205),(472,188),(510,180),(537,181),(610,197),(643,195),(695,184),(740,180),(786,183),(850,192),(930,199),(982,200),(1034,192),(1094,179)])
    base,db=spline([(417,496),(514,505),(547,504),(633,483),(675,482),(723,490),(788,507),(851,510),(898,506),(954,490),(1010,452),(1055,411),(1092,351)])
    topw=sat((X-370)/80)*sat((32-abs(Y-top))/14)
    basew=sat((X-470)/110)*sat((34-abs(Y-base))/15)
    def channel(z,w,u,v):
     q=np.dstack([np.broadcast_to(u,X.shape),np.broadcast_to(v,X.shape)])
     return z+(q-z)*w[...,None]
    f=V.copy()
    # Restore velocity at nearly flat-coloured areas with few reliable features.
    def direct(A,q):return np.where(np.linalg.norm(A,axis=-1)<5,.75*q,.35*q)
    f=channel(f,direct(V,topw),35/np.sqrt(1+dt*dt),35*dt/np.sqrt(1+dt*dt))
    f=channel(f,direct(V,basew),27/np.sqrt(1+db*db),27*db/np.sqrt(1+db*db))
    right=sat((X-983)/55)*sat((Y-191)/54)*sat((490-Y)/50)
    f=channel(f,direct(V,right),15,-19)
    # The two wisps overhead travel faster than the underpainting.
    wisps=sat((X-638)/45)*sat((1047-X)/28)*sat((Y-203)/18)*sat((291-Y)/22)
    f=channel(f,wisps*.38,32,np.clip(f[:,:,1]*1.2,-16,10))
    # Give the small whirlpool an independent current; the sun, cypress
    # and accessory details do not follow the waves.
    r=np.hypot((X-536)/83,(Y-287)/51)
    s=sat((1.14-r)/.31)*sat((X-470)/38)*sat((603-X)/18)
    f=channel(f,s,.30*(287-Y),.095*(X-536))
    coast=sat((X-322)/71)*sat((651-X)/60)*sat((Y-345)/36)*sat((421-Y)/25)
    f=channel(f,.46*coast,7,-2)
    # Compensate motion attenuation after the two moving textures are composited.
    gain=1+.095*topw+.24*basew-.072*right+.05*wisps-.17*s
    field=cv.GaussianBlur((f*gain[...,None]).astype('f'),(0,0),3.5)
    power=np.maximum.reduce([topw,basew,right,wisps,s,coast,sat((np.linalg.norm(V,axis=2)-1.6)/7)])
    power*=sat((M-.07)/.85)*sat((X-337)/42)
    for x,y,rad in [(459,251,19),(500,367,21),(492,215,9),(408,339,12),(578,222,10),(525,203,5),(382,313,5),(494,301,5),(599,251,19)]:
     power*=sat((np.hypot(X-x,Y-y)-rad*.65)/(.75*rad))
    power=np.maximum(power,.46*sat((343-X)/18)*sat((M-.05)/.83)*sat((np.linalg.norm(V,axis=2)-1.1)/5))
    power=cv.GaussianBlur(power.astype('f'),(0,0),1.8)*sat((np.linalg.norm(field,axis=2)-.6)/1.8)
    # Integrate forward/backward along curved streamlines. Nine samples per
    # vertex, delta UV units = 1/3 pixel. Runtime interpolation is backend neutral.
    def fetch(q,xy):return cv.remap(q,xy,None,cv.INTER_LINEAR,borderMode=cv.BORDER_REPLICATE)
    y,x=np.mgrid[0:101,0:201].astype('f')*4.5
    grid=np.stack([x,y],-1)
    weights=fetch(power,grid);weights[weights<.055]=0
    data=np.zeros((101,201,19),dtype='u1');data[:,:,0]=np.round(255*weights)
    for sign in [-1,1]:
     uv=grid.copy()
     for n in range(5):
      j=1+2*(4+n*sign)
      data[:,:,j:j+2]=np.clip(np.round(128+3*(uv-grid)),0,255)
      for i in range(4):uv+=(-sign*.038)*fetch(field,uv)
    data[data[:,:,0]==0,:]=0
    data.tofile(assets/'current.bin')
    print('mesh',data.shape,'active',(weights>0).sum(),'px/s p90',np.percentile(np.linalg.norm(field,axis=-1)[power>.8],90))
    for px,py in [(460,250),(502,368),(539,246),(496,179),(631,195),(709,237),(865,190),(895,507),(616,485),(1040,404),(685,295)]:
     print(px,py,np.round(field[py-130,px-225],2),round(power[py-130,px-225],2))


if __name__=='__main__':
    base=Path.cwd()
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        try:
            os.chdir(tmp)
            bake()
        finally:
            os.chdir(base)
