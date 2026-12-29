"""Finish the independent UI plates and estimate the exit motion of the HUD.
Expects a freshly registered 1024-square glyph atlas; never use a finished atlas.
Only the individual marks and 2D registration parameters enter the application.
"""
from pathlib import Path
import cv2 as cv
import numpy as np
from pigment import project,warp,sat,byte
from stabilize import encode
from anchors import fit,high,load_frames,crop,accept
cv.setNumThreads(2)

def lift(dst,clip=None,frames=None):
    dst=Path(dst)
    path=dst/'glyphs.rgba'
    atlas=np.zeros((1280,1024,4),'u1')
    atlas[:1024]=np.fromfile(path,'u1').reshape(1024,1024,4)
    camera=np.fromfile(dst/'damped.bin','<f4').reshape(898,17)
    reg=np.fromfile(dst/'anchors.bin','i1').reshape(898,46,2).astype('f')/8.
    def scan():
        return enumerate(frames) if frames is not None else load_frames(clip)
    def ui(k,a):
        return warp(a,project(camera[k])@project(camera[k,8:]),cv.INTER_LINEAR)
    def cell(j):
        return 566+j%3*145,284+j//3*32
    def pieces():
        for i in range(15):
            x,y=cell(i)
            yield 2*i,x+1,y+3,96,18
            yield 2*i+1,x+104,y+3,36,18
        for j in range(4):
            yield 30+j,876+32*j,226,18,20
    # A strong fade in RGB does not imply a stationary interface. Detect
    # the last leg on the engraved plane, never on the moving painting.
    wanted={564,669,740,741,667,690,491}|set(range(884,898))
    poses={k:a.copy() for k,a in scan() if k in wanted}
    dark=high(ui(741,poses[741]))
    for k in range(885,898):
        mat=project(camera[k,8:])
        q=high(ui(k,poses[k]))
        p0=[];p1=[]
        radius=9 if k<888 else min(47,(k-888)*4+17)
        for i,x,y,w,h in pieces():
            z=fit(q,dark,x,y,w,h,radius)
            if z[2]<.46:continue
            centre=np.array([x+w*.5,y+h*.5])
            p0.append(centre);p1.append(centre+z[:2])
        if len(p0)<14:
            camera[k,8:16]=camera[k-1,8:16]
            reg[k,:36]=reg[k-1,:36]
            continue
        # The large part of the motion belongs to the plane. Small
        # independent deviations remain in local 1/8-pixel coordinates.
        cv.setRNGSeed(33)
        change,inlier=cv.findHomography(np.float32(p0),np.float32(p1),cv.RANSAC,1.35)
        if change is None or int(inlier.sum())<12:
            camera[k,8:16]=camera[k-1,8:16]
            reg[k,:36]=reg[k-1,:36]
            continue
        camera[k,8:16]=encode(mat@change)
        b=high(ui(k,poses[k]))
        for i,x,y,w,h in pieces():
            reg[k,i]=accept(fit(b,dark,x,y,w,h,5),.39,4.5)
        for i in (0,1):
            z=fit(b,dark,1000,282+89*i,12,74,6)
            reg[k,34+i]=accept(z,.32,5.7)
        print('tracking',k,'marks',int(inlier.sum()),'HUD',camera[k,[10,13]].round(2))
    # Remove an off-state glint inside the first inactive button's
    # neighbour. Keep outlines and controls separate from the paint.
    def underlay():
        dry=ui(564,poses[564]).astype('f')
        dry[209:249,467:663]=[14,26,76]
        return dry
    dry=underlay()
    def ramp(w,h,t):
        y,x=np.mgrid[:h,:w].astype('f')+.5
        return sat(np.minimum(np.minimum(x,w-x),np.minimum(y,h-y))/t)
    used=atlas[:,:,3]>0
    def plate(u,v,x,y,w,h,mask,floor):
        fg=crop(im,x,y,w,h).astype('f')
        bg=crop(dry,x,y,w,h)*ambient
        delta=fg-bg
        cover=np.maximum(np.max(delta/(256-bg),2),np.max(-delta/(bg+1),2))
        alpha=sat(np.maximum(cover,floor))*mask
        color=bg+delta/np.maximum(alpha[:,:,None],.04)
        tex=byte(np.dstack([color,alpha*255]))
        tex[tex[:,:,3]==0]=0
        assert not used[v:v+h,u:u+w].any()
        used[v:v+h,u:u+w]=True
        atlas[v:v+h,u:u+w]=tex
    # Before and after the highlight the ink has different coverage. The
    # paper may dim by 2.6x without a similar attenuation of the lettering.
    for slot,(key,start,stop,ambient) in enumerate([(740,729,741,.42),(669,669,673,1.)]):
        im=ui(key,poses[key]);base=high(im)
        for j in range(15):
            x,y=cell(j)
            u=j%6*150;v=1024+slot*78+j//6*26
            plate(u,v,x,y,102,24,ramp(102,24,3.1),.27)
            yy,xx=np.mgrid[-12:12,-22:22].astype('f')+.5
            disc=sat((11.5-np.hypot(np.maximum(0,abs(xx)-10),yy))/3)
            plate(u+102,v,x+100,y,44,24,disc,.66)
        mask=ramp(16,166,2.8);mask[:,:3]=0;mask[:,12:]=0
        plate(900+22*slot,1010,998,281,16,166,mask,.38)
        for k,a in scan():
            if k<start:continue
            if k>=stop:break
            b=high(ui(k,a))
            for i,x,y,w,h in pieces():
                if i<30:reg[k,i]=accept(fit(b,base,x,y,w,h,6),.47,4.8)
            for j in range(2):
                z=fit(b,base,1000,282+89*j,12,74,5)
                reg[k,34+j]=accept(z,.43,4)
    # A single transfer correction for all night marks: recover contrast
    # lost in the two bilinear resampling passes. Work in composite space.
    def sharpen(x,y,w,h,gain,bg):
        t=atlas[y:y+h,x:x+w]
        a=t[:,:,3:4].astype('f')/255
        color=t[:,:,:3].astype('f')
        light=(color-bg)*a
        d=light-cv.GaussianBlur(light,(5,5),.83)
        color+=np.clip(gain*d,-22,22)/np.maximum(.38,a)
        t[:,:,:3]=byte(color)
        t[a[:,:,0]==0]=0
    for j in range(15):
        sharpen(j%9*112,364+j//9*28,102,24,.49,[7,16,38])
        addr=47+j
        sharpen(addr%20*48,512+addr//20*28,44,24,.46,[7,16,38])
    for j in range(4):sharpen(438+j*28,640,24,24,.45,[8,17,40])
    sharpen(926,802,16,166,.45,[8,17,40])
    assert np.isfinite(reg).all() and abs(reg).max()<15.9
    assert np.isfinite(camera).all() and camera[885:,8].min()>.8
    camera.tofile(dst/'damped.bin')
    np.rint(reg*8).astype('i1').tofile(dst/'anchors.bin')
    atlas.tofile(path)
    print('PASS two exposure states, exit registration, independent glyphs')
