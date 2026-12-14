"""Numerical resource checks; no game screenshots or image modification."""
from pathlib import Path
import hashlib,json,re
from PIL import Image
ROOT=Path(__file__).resolve().parents[1]
FOLDER=ROOT/'SimpleGame/Assets/PixelArt/Characters'
manifest=json.loads((FOLDER/'hero-general-weapons-v1.json').read_text(encoding='utf-8'))
header=(ROOT/'SimpleGame/WeaponSpriteFrames.h').read_text(encoding='utf-8')
table=header.split('constexpr Frame Frames[2][48]=',1)[1].split(';',1)[0]
registered=re.findall(r'\{(\d+),(\d+),(\d+),(\d+),([\d.]+)f,([\d.]+)f\}',table)
assert len(registered)==96
assert manifest['directions']==['E','SE','S','SW','W','NW','N','NE']
for kind,asset in enumerate(manifest['assets']):
    path=FOLDER/asset['file']
    assert hashlib.sha256(path.read_bytes()).hexdigest()==asset['sha256']
    image=Image.open(path)
    assert image.mode=='RGBA' and list(image.size)==asset['dimensions']
    alpha=image.getchannel('A');assert alpha.getextrema()==(0,255)
    solid=alpha.point(lambda v:255 if v>=128 else 0)
    covered=0
    for i,frame in enumerate(asset['frames']):
        x,y,w,h,fx,fy=frame
        assert list(map(float,registered[kind*48+i]))==list(map(float,frame))
        assert 0<=x<x+w<=image.width and 0<=y<y+h<=image.height
        box=solid.crop((x,y,x+w,y+h));assert box.getbbox() is not None
        covered+=box.histogram()[255]
        assert x<=fx<=x+w and y<=fy<=y+h
        if i%6==0:assert abs((fy-y)*asset['scales'][i//6]-74)<.001
    # Minor detached antialias pixels may sit outside a major connected body.
    assert covered>=solid.histogram()[255]*.99
print('PASS: 96 transparent weapon poses, measured bounds, unchanged PNG hashes, stable body scales and foot anchors')
