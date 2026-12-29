"""Separate the mechanical camera from pigment motion.
The only input is the original registration data. Never smooth across a cut.
Reproject the front layer inversely to keep the controls in their measured positions.
"""
import numpy as np
from pigment import T,I,project
def encode(m):
    q=I@m@T
    q/=q[2,2]
    q[:2,:2]-=q[:2,2:]*q[2,:2]
    q[2,:2]*=[450.,225.]
    return q.ravel()[:8]
def band(k):
    for lo,hi in [(15,175),(239,280),(280,475),(475,598),(598,663),(663,740),(740,884)]:
        if lo<=k<=hi:return lo,hi
    return k,k
def damp(dst):
    raw=np.fromfile(dst/'camera.bin','<f4').reshape(898,17)
    poses=raw.copy()
    # Do not estimate a camera from the moving gold rim: long lens stabilization
    # is applied only during the low-velocity hold, not during the reveal itself.
    for k,v in enumerate(raw):
        l,r=band(k)
        if k in (l,r) or l in (475,663):continue
        a=1.08 if k<78 else .9 if k<149 else 1.12 if k<176 else .84 if k<280 else 1.16 if k<474 else 1.08
        p=np.clip(min((k-287)/10,(403-k)/14),0,1)
        p=p*p*(3-2*p)
        sig=np.array([a+4.6*p,a+.6*p,a+1.8*p,a+.55*p,a+.65*p,a+.51*p,a+5.4*p,a+.76*p])
        ids=np.arange(max(l,k-17),min(r,k+17)+1)
        weight=np.exp(-.5*((ids[:,None]-k)/sig)**2)
        poses[k,:8]=np.sum(raw[ids,:8]*weight,0)/weight.sum(0)
        before=project(v)@project(v[8:])
        poses[k,8:16]=encode(np.linalg.inv(project(poses[k]))@before)
        after=project(poses[k])@project(poses[k,8:])
        assert np.max(np.abs(after/after[2,2]-before/before[2,2]))<.0002
    poses.astype('<f4').tofile(dst/'damped.bin')
    print('Damped camera; 898 poses. HUD composition preserved.')
if __name__=='__main__':
    import sys
    from pathlib import Path
    damp(Path(sys.argv[1]))

