"""Separate the crescent from its paint, estimate the small glass opening,
and restore the tilt of the near edge without shaking the far edge."""
from pathlib import Path
import cv2 as cv
import numpy as np
from pigment import project,warp,byte,sat,blur,grid,X,Y,box,circle
from anchors import load_frames

def finish(dst,clip=None,frames=None):
    dst=Path(dst)
    def scan():
        return enumerate(frames) if frames is not None else load_frames(clip)
    camera=np.fromfile(dst/'damped.bin','<f4').reshape(898,17)
    raw=np.fromfile(dst/'camera.bin','<f4').reshape(898,17)
    poses={k:a.copy() for k,a in scan() if k in (176,491,564,667,741)}
    def paper(k):
        return warp(poses[k],project(camera[k]),cv.INTER_CUBIC).astype('f')
    # Distinct planes: the crescent cutout transmits the blue of the wall
    # even when its neighbouring gold and cobalt are in deep shadow.
    day=paper(667);night=paper(741)
    wall=warp(poses[176],project(camera[741])).astype('f')
    daylight=day[:,:,2];starlight=night[:,:,2]
    transmission=(starlight-.38*daylight)/np.maximum(42,.62*wall[:,:,2])
    # Keep the silhouette and decorative stars outside of the opening intact.
    lens=box(324,255,421,468,10)*sat((wall[:,:,2]-166)/54)
    lens*=sat((215.-day[:,:,0])/82)*sat((daylight-day[:,:,0]-66)/60)
    alpha=np.fromfile(dst/'oil6.rgba','u1').reshape(900,1800,4)[:450,900:,3]/255.
    adjust=sat((transmission-(1-alpha))/np.maximum(.1,alpha))*lens
    glass=byte(255*grid(blur(adjust.astype('f'),1.4)))
    assert 10<(glass>128).sum()<370 and glass.shape==(76,151)
    glass.tofile(dst/'glass.bin')
    # The bottom of the first ring overlapped the neutral area of its
    # neighbour when the 32 paint tiles were originally made. The idle
    # exposure, not a snapshot of the selected tab, gives the ground.
    idle=paper(491)
    patch=circle(307,265,34,6)*sat((Y-274)/4)*sat((296-Y)/4)
    # Remove a trace of the 'empty' hint from the glass. Retain the
    # original paint variation on the left of the first column.
    clear=box(684,338,890,385,9)
    for idx in range(8):
        path=dst/('oil%d.rgba'%idx)
        sheet=np.fromfile(path,'u1').reshape(900,1800,4)
        for j in range(4):
            x=j%2*900;y=j//2*450
            tex=sheet[y:y+450,x:x+900,:3]
            # Early washes precede the ring and the type; the pigment
            # beneath them must remain unmodified until the ink arrives.
            if idx*4+j in (8,9):continue
            gain=1. if idx*4+j in (20,25) else 1.23
            v=tex[142:168,44:119]
            m=patch[142:168,44:119,None]
            v[:]=byte(v+(idle[142:168,44:119]*gain-v)*m)
            v=tex[207:256,458:666]
            m=clear[207:256,458:666,None]
            # A low-frequency ground free of text or any active UI.
            base=np.minimum(v,np.array([17,31,78],dtype='f')*gain)
            v[:]=byte(v+(base-v)*m*.84)
        sheet.tofile(path)
    # Parallax residual with respect to the damped surface. Only the
    # moving near edge of the artwork is elastic; the instrument plane,
    # the reveal and the bottom-right corner are not changed.
    anchors=np.fromfile(dst/'anchors.bin','i1').reshape(898,46,2)
    result=np.zeros((898,49,2),'i1')
    result[:,:46]=anchors
    for k in range(281,884):
        move=np.linalg.inv(project(camera[k]))@project(raw[k])
        p=np.float64([[294,234,1],[294,354,1],[294,474,1]])
        q=p@move.T
        d=q[:,:2]/q[:,2:]-p[:,:2]
        weight=sat((np.max(abs(d))-.32)/.68)*sat((k-281)/6)
        # The dimmed pose loses most of this parallax. Reduce gain in
        # low light instead of amplifying registration noise on the rim.
        weight*=sat((camera[k,16]-.37)/.56)
        result[k,46:]=np.rint(8*weight*np.clip(d,-6,6)).astype('i1')
    result.tofile(dst/'anchors.bin')
    print('PASS paint isolation; glass nodes',np.count_nonzero(glass),'near edge',abs(result[:,46:].astype(int)).max()/8)

