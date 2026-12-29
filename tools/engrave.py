"""Re-cut the title, text runs, knobs & translucent oil plate. Requires original visual input.
Run after make_art.py, not required by the Android build. No font recognition or substitute
lettering is used for text visible in the five specimen pages.
"""
from pathlib import Path
import cv2 as cv, numpy as np
import argparse
cv.setNumThreads(2)
def sat(q):return q.clip(0,1)
def byte(q):return q.round().clip(0,255).astype('u1')
def blur(q,s):return cv.GaussianBlur(q,(0,0),s)
def mix(a,b,t):return a+(b-a)*t[...,None]
def box(a,x,y,w,h):return a[y-130:y-130+h,x-225:x-225+w]
def load(src):
 cap=cv.VideoCapture(str(src));data={}
 for k in range(742):
  assert cap.grab()
  if k in (320,372,387,491,518,533,557,564,667,741,501,515,525,534,546,583,555,584,514,553,574):
   data[k]=cv.cvtColor(cap.retrieve()[1],cv.COLOR_BGR2RGB).astype('f')
 cap.release()
 return data
def refine(dst,source,poses):
 P=np.loadtxt(poses).reshape(-1,3,3)
 F=load(source)
 def local(k):
  if k not in (320,372,387):return F[k][130:580,225:1125].copy()
  return cv.warpPerspective(F[k],P[[320,372,387].index(k)],(900,450),flags=cv.INTER_CUBIC|cv.WARP_INVERSE_MAP)
 a,b=local(667),local(491)
 dry=local(564)
 dim=local(741)
 # Undo the limited-resolution resampling of angled control planes in the source.
 def sharpen(im,z):
  return im+(im-blur(im,1.05))*z
 buf=np.zeros((512,1024,4),'u1')
 def put(x,y,c,m):
  h,w=c.shape[:2];q=byte(np.dstack([c,255*sat(m)]))
  q[q[:,:,3]==0]=0
  assert 0<=x<=1024-w and 0<=y<=512-h
  buf[y:y+h,x:x+w]=q
 def ink(im,under,hardness=36,missing=False):
  # Estimate sub-pixel coverage for the off-white text, its brass glyph and shadow.
  delta=im-under
  alpha=sat((np.maximum(delta[:,:,0],delta[:,:,1])-4)/hardness)
  if missing:
   lum=im.min(2);base=cv.morphologyEx(lum,cv.MORPH_OPEN,np.ones((6,6),'u1'))
   alpha=sat((lum-base-4)/hardness)*sat((lum-26)/18)
   alpha=np.maximum(alpha,sat((im[:,:,0]-im[:,:,2]-4)/22))
  alpha=blur(alpha,.31)
  color=under+delta/np.maximum(alpha[...,None],.08)
  return color,alpha
 for i,k in enumerate((667,320,372,387,491)):
  art=local(k)
  if i not in (0,4):art=sharpen(art,.53)
  n=15 if i==0 else 8
  for j in range(n):
   x=566+145*(j%3);y=284+32*(j//3)
   q=box(art,x,y,102,24);base=box(dry,x,y,102,24)
   col,alpha=ink(q,base,24)
   # The left-most caption touches a moving wave. Keep only strokes and not the sea.
   lum=q.min(2)
   rec=cv.morphologyEx(lum,cv.MORPH_OPEN,np.ones((6,6),'u1'))
   mark=np.maximum(sat((lum-rec-4)/13),sat((q[:,:,0]-q[:,:,2]-2)/25))
   alpha*=np.maximum(mark,sat((lum-65)/36))
   alpha[:3]=0;alpha[21:]=0
   if j//3==2 and j%3==1:
    # Independent specimen for a row hidden behind the transient prompt.
    col,alpha=ink(q,np.full_like(q,(15,30,75)),26,True)
   slot=j if i==0 else 15+(i-1)*8+j
   put((slot%9)*112,(slot//9)*28,col,alpha)
 # Retain endpoints separately; no switch baked into its label.
 for j,x in enumerate((833,978)):
  q=box(a,x-22,284,44,24);under=box(dry,x-22,284,44,24)
  yy,xx=np.mgrid[-12:12,-22:22].astype('f')+.5
  dist=np.hypot(np.maximum(abs(xx)-10,0),yy)
  cov=np.maximum(sat((9.2-dist)/2.5)*sat((np.max(abs(q-under),2)-2)/17),sat((7.1-dist)/2.7))
  put(j*48,172,q,cov)
 # Engraved title icons. Recover them against an empty background, independent of exposure.
 for j,x in enumerate((885,917,949,981)):
  q=box(a,x-12,224,24,24);w=box(dim,x-12,224,24,24)
  alpha=sat((w.min(2)-6)/102)
  g=w*.48+q*.52
  col=(g- np.array([7,14,40])*(1-alpha[...,None]))/np.maximum(alpha[...,None],.04)
  put(108+j*28,172,col,alpha)
 # Isolated right-hand scroll indicator.
 q=box(a,998,281,16,166);base=box(dry,998,281,16,166)
 z=np.maximum(sat((q[:,:,0]-base[:,:,0]-4)/22),sat((q[:,:,2]-base[:,:,2]-4)/32))
 z[:,:3]=0;z[:,12:]=0;put(1004,174,q,z)
 # Two independent in-app indicators, a label, rail, movable thumb and value.
 for idx,k in enumerate((387,491)):
  q=box(local(k),565,448,438,24)
  if k==387:q=sharpen(q,.45)
  under=box(a,565,448,438,24)
  alpha=sat((np.max(abs(q-under),2)-8)/37)
  Y,X=np.mgrid[:24,:438]
  alpha*=sat((X-1)/5)*sat((438-X)/8)*sat((13-abs(Y-12))/4)
  alpha[:,78:389]=0
  put(0,204+idx*28,q,alpha)
 # Lettering of the small input prompt and the two changing candidate rows.
 # Transparent corners are retained; no desktop, recording or clickable program is embedded.
 q=box(dry,697,345,181,31)
 alpha=sat((q.min(2)-26)/38);alpha=np.maximum(alpha,sat((q[:,:,0]-q[:,:,2]-5)/34))
 put(225,172,q,alpha)
 for n,(k,x,y,w,h) in enumerate([(525,349,204,134,31),(557,349,204,134,31),(525,349,235,272,29),(534,349,235,272,29)]):
  im=box(local(k),x,y,w,h)
  m=np.ones((h,w),'f')
  put(455+(n%2)*275,174+(n//2)*36,im,m)
 # Independent orbit paint. Separate both idle and active icons for the crescent.
 for j,(x,y) in enumerate(((307,265),(297,309),(294,353),(296,397),(307,441))):
  q=box(b if j==0 else a,x-12,y-12,24,24)
  yy,xx=np.mgrid[-12:12,-12:12].astype('f')+.5
  m=sat((12-np.hypot(xx,yy))/2)*sat((q.min(2)-27)/37)
  put(448+j*27,250,q,m)
 for j,(pic,x,y,idle) in enumerate(((a,307,265,b),(b,307,441,a))):
  q=box(pic,x-32,y-32,64,64);base=box(idle,x-32,y-32,64,64)
  yy,xx=np.mgrid[-32:32,-32:32].astype('f')+.5
  rad=np.hypot(xx,yy)
  mask=sat((q[:,:,0]-base[:,:,0]-4)/35)*sat((rad-8)/4)*sat((30-rad)/4)
  put(584+j*68,247,q,mask)
 # In the fifth tab the slider value runs under the bottom edge of the controls.
 # Store short value glyphs; geometry and thumb are driven at runtime.
 buf.tofile(dst/'glyphs.rgba')
 # Start from the original four brush fields, not a screenshot of the visible UI.
 tiles=np.fromfile(dst/'sky.rgba','u1').reshape(900,1800,4)
 y,x=np.mgrid[130:580,225:1125].astype('f')
 mask=np.zeros((450,900),'u1')
 cv.rectangle(mask,(694-225,346-130),(879-225,375-130),255,-1)
 cv.rectangle(mask,(910-225,307-130),(939-225,328-130),255,-1)
 clean=cv.inpaint(byte(dry),mask,5,cv.INPAINT_TELEA).astype('f')
 # Recover the uninterrupted gold detail at y=425 from the compact page.
 zone=sat((y-399)/10)*sat((442-y)/9)*sat((x-648)/14)*sat((1010-x)/12)
 clean=mix(clean,b,zone)
 safe=sat((x-552)/12)*sat((y-271)/12)*sat((450-y)/12)*sat((1025-x)/12)
 for j in range(4):
  piece=tiles[450*(j//2):450*(j//2+1),900*(j%2):900*(j%2+1)]
  q=piece[:,:,:3].astype('f')
  q=mix(q,clean,safe)
  # Restore a clean ground under the header and the true brush crest below the columns.
  q=mix(q,a,sat((y-436)/7)*sat((466-y)/6)*sat((x-610)/14)*sat((1017-x)/14))
  if j==0:
   keep=(1-sat((x-537)/14)*sat((y-271)/7)*sat((450-y)/7)*sat((1023-x)/14))
   keep*=1-sat((x-858)/10)*sat((y-212)/10)*sat((258-y)/7)*sat((1013-x)/10)
   keep*=sat((x-337)/12)
   q=mix(q,a,keep)
  piece[:,:,:3]=byte(q)
 tiles.tofile(dst/'sky.rgba')
if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('clip',type=Path)
 p.add_argument('--out',type=Path,default=Path(__file__).resolve().parents[1]/'app/src/main/assets')
 opt=p.parse_args()
 refine(opt.out,opt.clip,Path(__file__).with_name('registration.txt'))

