"""V9 UI atlas contract. From Starflow/: python tests/clarity_test.py"""
from pathlib import Path
from struct import unpack_from

assets = Path(__file__).resolve().parents[1] / 'app/src/main/assets'
for name, length in {
    'glyphs.rgba': 2040*1560*4,
    'backdrop.rgb': 1920*1080*3,
    'sky.rgba': 1800*900*4,
    'bloom.rgba': 2048*2048*4,
    'ornaments.rgba': 256*256*4,
    'damped.bin': 898*17*4,
    'anchors.bin': 898*49*2,
    **{f'oil{i}.rgba': 1800*900*4 for i in range(8)},
}.items():
    assert (assets/name).stat().st_size == length, name

atlas = (assets/'glyphs.rgba').read_bytes()
density, stride = 3, 2040


def alpha(u, v, w, h):
    assert 0 <= u < u+w <= 680 and 0 <= v < v+h <= 520
    rows = []
    for j in range(v*density, (v+h)*density):
        start = (j*stride+u*density)*4+3
        rows.append(atlas[start:start+w*density*4:4])
    return rows


for i in range(47):
    x, y = 106*(i%6), 28*(i//6)
    # Check the star and caption independently. A transparent run must
    # not pass because the accompanying star still has coverage.
    for u, width in ((x,23), (x+23,79)):
        tile = alpha(u, y, width, 24)
        assert max(map(max,tile)) >= 230, i
        assert max(tile[0]+tile[-1]) < 32, i
        assert max(max(row[0],row[-1]) for row in tile) < 48, i
    for row in alpha(x+102,y,4,24):
        assert max(row) == 0
for i in range(9):
    rows = alpha(408+28*i,224,24,24)
    assert max(map(max,rows)) >= 245
for i in range(2):
    for u,w,h in ((408+48*i,44,24),(504+24*i,20,20)):
        rows = alpha(u,252,w,h)
        assert rows[len(rows)//2][w*density//2] == 255
        assert not rows[0][0]
for i in range(5):
    bar = alpha(20+180*(i%2),292+42*(i//2),176,38)
    assert min(bar[19*density][10*density:165*density]) >= 220
for i in range(4):
    assert max(map(max,alpha(384,292+33*i,272,29))) == 255

mesh = (assets/'petals.bin').read_bytes()
offset = 2
assert unpack_from('<H',mesh)[0] == 46
for i in range(46):
    k,_,_,_,_,x,y,w,h,n,m = unpack_from('<11H',mesh,offset)
    assert x+w <= 2048 and y+h <= 2048
    offset += 22 + (n+1)*(m+1)*6
assert offset == len(mesh)
print('PASS: 47 caption and star cells, 9 actions, switches, search, 46 paint pieces and atlas dimensions')
