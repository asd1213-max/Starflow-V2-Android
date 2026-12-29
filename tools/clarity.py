"""Final V9 artwork pass. Run after scatter, on fresh V8-format plates only.

The UI uses logical coordinates and straight RGBA. Rasterise the small type
and instruments from outlines rather than enlarging video-compressed ink.
Do not alter any timing data, motion samples or coverage masks.
"""
from pathlib import Path
import struct
import cv2 as cv
import numpy as np
from PIL import Image, ImageDraw, ImageFont

DENSITY = 3
S = 12  # design samples per logical pixel, before filtering to atlas density
LETTERS = (
    "Starlight", "Frame Rate", "Parallax", "Play Time", "Shooting Stars",
    "Paint Flow", "Stardust", "Chimes", "Local Time", "Frame Time",
    "Frame Graph", "Coordinates", "Tap Counter", "Today", "Constellations",
    "Frame Rate", "Play Time", "Local Time", "Frame Time", "Frame Graph",
    "Coordinates", "Tap Counter", "Today",
    "Starlight", "Parallax", "Shooting Stars", "Constellations", "Moon Halo",
    "Gold Sheen", "Village Lights", "Deep Sky",
    "Paint Flow", "Stardust", "Ripples", "Twinkle", "Brush Light",
    "Long Tails", "Moon Arc", "Cloud Swirl",
    "Chimes", "Night Breeze", "Distant Bells", "Soft Rain", "Echo",
    "Low Octave", "Stereo", "Mute",
)


def byte(v):
    return np.clip(np.rint(v), 0, 255).astype(np.uint8)


def blur(v, s):
    return cv.GaussianBlur(v, (0, 0), s, borderType=cv.BORDER_REPLICATE)


def enhance(tile, gain=1.0):
    """Increase local acutance without amplifying quiet fields or alpha edges."""
    rgb = tile[:, :, :3].astype('f')
    y = cv.transform(rgb, np.float32([[.26, .63, .11]]))
    soft = blur(y, .88)
    broad = blur(y, 1.95)
    # Reject compression noise in the sky; constrain overshoot at bright seams.
    radius = np.ones((3, 3), np.uint8)
    hi, lo = cv.dilate(y, radius), cv.erode(y, radius)
    weight = np.clip((hi - lo - 2.5) / 13, 0, 1)
    if tile.shape[2] == 4:
        a = cv.erode(tile[:, :, 3], radius)
        weight *= np.clip((a.astype('f') - 30) / 152, 0, 1)
    change = ((y - soft) * .94 + (soft - broad) * .40) * weight * gain
    bound = np.minimum(3 + .12 * (hi - lo), 12)
    change = np.clip(change, np.maximum(lo-y-bound, -27), np.minimum(hi-y+bound, 27))
    tile[:, :, :3] = byte(rgb + change[:, :, None])


def paint(dst):
    # Each material is a separate image. Filtering the whole packed sheet
    # would let the most luminous dabs spill into the next pose.
    for name in ['sky'] + ['oil%d' % i for i in range(8)]:
        p = dst / (name + '.rgba')
        a = np.fromfile(p, 'u1').reshape(900, 1800, 4)
        for y in (0, 450):
            for x in (0, 900):
                enhance(a[y:y+450, x:x+900])
        a.tofile(p)

    p = dst / 'bloom.rgba'
    a = np.fromfile(p, 'u1').reshape(2048, 2048, 4)
    mesh = (dst / 'petals.bin').read_bytes()
    offset = 2
    for _ in range(struct.unpack_from('<H', mesh)[0]):
        _, _, _, _, _, x, y, w, h, n, m = struct.unpack_from('<11H', mesh, offset)
        offset += 22 + 6 * (n+1) * (m+1)
        enhance(a[y:y+h, x:x+w], 1.10)
    assert offset == len(mesh)
    a.tofile(p)

    p = dst / 'backdrop.rgb'
    a = np.fromfile(p, 'u1').reshape(720, 1280, 3)
    enhance(a, 1.18)
    # Reconstruct at 1080p only once, not every frame on the device.
    a = cv.resize(a, (1920, 1080), interpolation=cv.INTER_CUBIC)
    enhance(a, .48)
    a.tofile(p)

    p = dst / 'ornaments.rgba'
    a = np.fromfile(p, 'u1').reshape(256, 256, 4)
    enhance(a[128:240, :225], .8)
    a.tofile(p)


def canvas(w, h):
    return Image.new('RGBA', (w*S, h*S))


def xy(*p):
    return tuple(round(i*S) for i in p)


def caption(im, font_path, text, x, baseline, size, max_width, color, shear=.13):
    # Use only the bundled OFL subset. Width condensation is independent
    # of height, so the long fifth row keeps the same readable cap height.
    f = ImageFont.truetype(str(font_path), round(size*S))
    width = min(max_width, f.getlength(text)/S)
    dx = width*S/f.getlength(text)
    ink = Image.new('L', (round(f.getlength(text))+8*S, im.height))
    draw = ImageDraw.Draw(ink)
    draw.text(xy(3, baseline), text, font=f, fill=255, anchor='ls',
              stroke_width=1 if dx < .84 else 0)
    m = ink.transform(im.size, Image.Transform.AFFINE,
        (1/dx, shear/dx, 3*S - (x + shear*(baseline-size*.34))*S/dx, 0, 1, 0),
        resample=Image.Resampling.BICUBIC)
    shadow = Image.new('L', im.size)
    shadow.paste(m.point(lambda a: a*.73), xy(.26, .92))
    for hue, alpha in [((2, 8, 28), shadow), (color, m)]:
        layer = Image.new('RGBA', im.size, hue)
        layer.putalpha(alpha)
        im.alpha_composite(layer)


def star(d, x, y, r, fill, solid=False, points=5):
    p = []
    for j in range(2*points):
        t = np.pi * j / points
        z = r * (1 if not j % 2 else (.49 if points==5 else .36))
        p.append(xy(x+z*np.sin(t), y-z*np.cos(t)))
    if solid:
        d.polygon(p, fill)
    d.line(p+[p[0]], fill, round(S*1.10), joint='curve')


def icon(index, active=False):
    """Five tab silhouettes, followed by the four small title actions."""
    im = canvas(24, 24)
    d = ImageDraw.Draw(im)
    col = '#fff1bc' if active else '#e2edff'
    def path(*p, width=1.55):
        d.line(xy(*p), col, round(S*width), joint='curve')
    def rect(x,y,w,h,r=1.0):
        d.rounded_rectangle(xy(x,y,x+w,y+h), round(r*S), outline=col, width=round(1.55*S))
    def ring(x,y,r):
        d.ellipse(xy(x-r,y-r,x+r,y+r), outline=col, width=round(S*1.58))
    if index == 0:
        for x in [3.7,13.1]:
            for y in [3.7,13.1]:
                rect(x,y,7.2,7.2,1.45)
    elif index == 1:
        rect(3,4,18,16,2)
        path(4,9,20,9)
        path(9,9,9,19)
    elif index == 2:
        rect(3,3.5,18,17,2)
        path(4,16,9.5,10.5,13,13.5,18,8.5)
        path(14,8.5,18,8.5,18,12.5)
    elif index == 3:
        d.arc(xy(2.5,4,20,16), 185, 525, col, round(1.68*S))
        ring(14,10,3.4)
        path(3,18.7,8,17.1,15,19,21,17.3)
    elif index == 4:
        path(7.4,17.3,7.4,6,20.1,3.6,20.1,14.7)
        path(7.4,9.1,20,6.7)
        for x,y in [(5,18.1),(17.7,15.6)]:
            d.ellipse(xy(x-3.1,y-2.65,x+3.1,y+2.65), col)
    elif index == 5:
        ring(12,12,7.2)
        ring(12,12,3.45)
        for a in np.arange(0, 2*np.pi, np.pi/4):
            u,v=np.cos(a),np.sin(a)
            path(12+u*8,12+v*8,12+u*9.6,12+v*9.6)
    elif index == 6:
        for x in (5,19):
            for y in (5,19):
                path(x+(12-x)*.60,y,x,y,x,y+(12-y)*.60)
                path(x,y,x+(12-x)*.62,y+(12-y)*.62)
    elif index == 7:
        d.arc(xy(4.1,4.1,19.9,19.9),200,490,col,round(S*1.7))
        path(4,5,4,10,9,10)
        path(12,8,12,12,15,13.8)
    elif index == 8:
        path(5.4,12,18.6,12,width=1.9)
    return im


def switch(on, thumb):
    # Analytic profiles avoid the blurry double outline of a rescaled switch.
    w,h = (20,20) if thumb else (44,24)
    y,x = np.mgrid[:h*S,:w*S].astype('f')/S
    y += .5/S-h/2
    x += .5/S-w/2
    radius = np.hypot(x if thumb else np.maximum(abs(x)-10, 0), y)
    a = np.zeros_like(x)
    rgb = np.zeros((*a.shape,3), 'f')
    def add(coverage, color):
        coverage = np.clip(coverage, 0, 1)
        rgb[:] = rgb * (1-coverage[:,:,None]) + coverage[:,:,None]*np.float32(color)
        a[:] = a*(1-coverage)+coverage
    if not thumb:
        add(.53*np.exp(-.55*np.maximum(0,radius-6)**2), (1,9,37))
        edge = (233,182,100) if on else (115,156,218)
        add(7.85-radius, edge)
        ramp = np.clip(.5-y/11,0,1)[:,:,None]
        lo,hi = ((94,48,14),(160,94,22)) if on else ((11,36,80),(28,67,118))
        add(6.58-radius, np.float32(lo)+ramp*(np.float32(hi)-lo))
    else:
        add(.54*np.exp(-.52*np.maximum(0,radius-5)**2), (255,189,52) if on else (8,22,61))
        z = np.clip(np.hypot(x+.8, y+1.6)/7,0,1)[:,:,None]
        lo,hi = ((255,255,239),(255,218,108)) if on else ((226,242,255),(140,184,240))
        add(6.08-radius,np.float32(lo)+z*z*(np.float32(hi)-lo))
        if not on:
            add(np.minimum(5.95-radius, 4.68-np.hypot(x-1.95,y+1.20)), (29,63,115))
    rgb /= np.maximum(a[:,:,None],1e-6)
    return Image.fromarray(byte(np.dstack([rgb,a*255])))


def sample(im):
    # Prefilter straight-alpha outlines as premultiplied data. The modest
    # support keeps slanted stems continuous during movement even at 720p.
    w,h = im.size
    data = np.array(im, dtype='f')
    data[:,:,:3] *= data[:,:,3:4]/255
    q = blur(data, .29*S)
    q = cv.resize(q, (w*DENSITY//S,h*DENSITY//S), interpolation=cv.INTER_AREA)
    q[:,:,:3] *= 255/np.maximum(q[:,:,3:4],.01)
    return byte(q)


def lift(tile, strength=1.05):
    # Filter a single extracted sprite, never its atlas neighbours.
    t = tile.copy()
    enhance(t, strength)
    h,w = t.shape[:2]
    z = t.astype('f')
    z[:,:,:3] *= z[:,:,3:4]/255
    z = cv.resize(z, (w*DENSITY,h*DENSITY), interpolation=cv.INTER_CUBIC)
    z[:,:,:3] *= 255/np.maximum(z[:,:,3:4],.01)
    return byte(z)


def instruments(dst):
    old = np.fromfile(dst/'glyphs.rgba', 'u1').reshape(1280, 1024, 4)
    font = dst/'flow.otf'
    out = np.zeros((520*DENSITY,680*DENSITY,4),'u1')
    used = np.zeros((520,680),bool)

    def put(x,y,art):
        tile = sample(art) if isinstance(art, Image.Image) else art
        h, w = (size//DENSITY for size in tile.shape[:2])
        taken = used[y:y+h,x:x+w]
        assert taken.shape == (h,w) and not taken.any()
        taken[:] = True
        # Extrude RGB into the transparent edge. Linear sampling must not
        # blend black into white type when the camera is between texels.
        alpha = tile[:,:,3]
        col = tile[:,:,:3]
        col[alpha == 0] = 0
        fringe = cv.dilate(col, np.ones((3,3),'u1'))
        col[alpha == 0] = fringe[alpha == 0]
        out[y*DENSITY:(y+h)*DENSITY,x*DENSITY:(x+w)*DENSITY] = tile

    assert len(LETTERS) == 47
    for i,word in enumerate(LETTERS):
        im = canvas(102,24)
        filled = word in {'Starlight','Frame Rate','Shooting Stars','Paint Flow'}
        star(ImageDraw.Draw(im),13.5,12.1,6.65,'#e9f2ff' if filled else '#93b5e9',filled)
        caption(im,font,word,25,17.35,15,74.25,'#e9f0fb')
        put(i%6*106,i//6*28,im)

    for i in range(6):
        # Retain the original gold/oil ring, replace only the tiny centre.
        tile = lift(old[640:704,i*68:i*68+64])
        y,x = np.mgrid[:64*DENSITY,:64*DENSITY].astype('f')
        r = np.hypot((x+.5)/DENSITY-32,(y+.5)/DENSITY-32)
        spot = np.clip((15.6-r)/2.7,0,1)
        bg = (8,17,36,244) if i==5 else (17,37,79,245)
        middle = Image.fromarray(byte(tile + (np.float32(bg)-tile)*spot[:,:,None]))
        symbol = sample(icon(i%5,True))
        if i==5:
            symbol[:,:,:3] = byte(symbol[:,:,:3]*.8)
        middle.alpha_composite(Image.fromarray(symbol),dest=(20*DENSITY,20*DENSITY))
        put(i*68,224,np.array(middle))
    for i in range(9):
        put(408+28*i,224,icon(i))
    for i in range(2):
        put(408+48*i,252,switch(i,False))
        put(504+24*i,252,switch(i,True))
    mark = canvas(16,16)
    star(ImageDraw.Draw(mark),8,8,6.5,'#ffdb8b',True)
    put(560,252,mark)

    bar = canvas(16,166)
    d = ImageDraw.Draw(bar)
    d.rounded_rectangle(xy(5,4,7.4,162),S,fill=(86,125,184,112))
    d.rounded_rectangle(xy(5,5,7.4,72.5),S,fill=(184,199,227,243))
    put(0,292,bar)

    for i in range(5):
        # Preserve the original composing Chinese glyphs, punctuation and caret.
        # The placeholder, lens and field silhouette are newly typeset.
        field = canvas(176,38)
        d = ImageDraw.Draw(field)
        d.rounded_rectangle(xy(1.6,2.6,174.4,36.5),S*11,
                            fill=(2,13,31,243), outline=(75,111,164,236), width=S)
        d.ellipse(xy(19.5,12.0,31.8,24.3),outline='#cbdbf4',width=round(1.55*S))
        d.line(xy(30,22.6,34.5,27.1),fill='#cbdbf4',width=round(1.7*S))
        if i in (0,1,4):
            text = {0:'Search',1:"n'h",4:'n'}[i]
            caption(field,font,text,45.5,24,15,68,'#aec3df' if not i else '#ebf3ff')
            if i:
                caret = 67 if i==1 else 55
                d.line(xy(caret,10.7,caret,28),fill='#fff2c1',width=S)
        plate = sample(field)
        if i in (2,3):
            view = old[735:759,180*i+40:180*i+103]
            plate[7*DENSITY:31*DENSITY,40*DENSITY:103*DENSITY] = lift(view,1.23)
        put(20+(i%2)*180,292+(i//2)*42,plate)
    for i in range(4):
        u,v = i%2*276,278+32*(i//2)
        put(384,292+33*i,lift(old[v:v+29,u:u+272],1.22))

    note=canvas(181,31)
    d=ImageDraw.Draw(note)
    star(d,15.6,15.6,6.9,'#ffd68f',False,4)
    caption(note,font,'No matching mods.',29.5,20.6,14.9,93.5,'#e9f0ff')
    caption(note,font,'Show all',127,20.6,14.9,47.5,'#ffe5ad')
    d.line(xy(127,22.6,174,22.6),'#ffe5ad',S)
    put(20,420,note)

    for j,word in enumerate(['Flow Speed','Volume']):
        cap = canvas(80,24)
        d = ImageDraw.Draw(cap)
        if not j:
            d.arc(xy(7.7,5.4,22.8,20.5),173,367,'#cadaef',round(1.6*S))
            d.line(xy(8,14,22.5,14),'#cadaef',round(1.5*S))
            d.line(xy(14,14,19,8),'#ffda8e',round(1.7*S))
        else:
            d.polygon(xy(7,10,10.5,10,15.5,6,15.5,18,10.5,14,7,14),'#cadaef')
            for r in (5,8):
                d.arc(xy(14-r,12-r,14+r,12+r),-48,48,'#cadaef',round(1.4*S))
        caption(cap,font,word,26,17,14,52,'#ebf3ff')
        put(0,462+28*j,cap)
        val = canvas(46,24)
        caption(val,font,'46%' if j else '1.00x',10,17,14.4,33,'#ffdfa3')
        put(84,462+28*j,val)
        thumb = canvas(18,18)
        ImageDraw.Draw(thumb).ellipse(xy(3.6,3.6,14.4,14.4),fill='#ffebad',
                                       outline='#f6b045',width=S)
        put(142+24*j,462,thumb)
        put(300+68*j,460,lift(old[645:693,680+68*j:744+68*j]))
    for j,c in enumerate(['#edb456','#5275ab','#f9c772','#5275ab']):
        rail = canvas(8,10)
        ImageDraw.Draw(rail).rectangle(xy(0,3.55,8,6.45),fill=c)
        put(206+12*j,462,rail)
    out.tofile(dst/'glyphs.rgba')


def finish(dst):
    dst = Path(dst)
    if (dst/'backdrop.rgb').stat().st_size != 1280*720*3 or \
       (dst/'glyphs.rgba').stat().st_size != 1024*1280*4:
        raise ValueError('Expected freshly generated V8 plates; do not double-filter.')
    instruments(dst)
    paint(dst)
    print('V9: 47 typeset runs, 3x instruments, 1080p wall and filtered paint')
