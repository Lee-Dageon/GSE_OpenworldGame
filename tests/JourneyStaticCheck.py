from pathlib import Path
from PIL import Image
import json, hashlib, math, shlex
root=Path(__file__).resolve().parents[1]
image=root/'SimpleGame/Assets/PixelArt/Journey/journey-sites-v1.png'
meta=json.loads(image.with_suffix('.json').read_text())
im=Image.open(image)
assert im.mode=='RGBA' and im.getchannel('A').getextrema()[0]==0 and im.getchannel('A').getextrema()[1]>=250
assert hashlib.sha256(image.read_bytes()).hexdigest()==meta['sha256']
assert len(meta['poses'])==6
for r in range(2):
    for c in range(3):
        assert im.getchannel('A').crop((c*im.width//3,r*im.height//2,(c+1)*im.width//3,(r+1)*im.height//2)).getbbox()
steps=[shlex.split(line) for line in (root/'SimpleGame/Data/story.gse').read_text(encoding='utf-8-sig').splitlines() if line.startswith('step ')]
def fractions(name,count):
    seed=2166136261
    for value in name.encode(): seed=((seed^value)*16777619)&0xffffffff
    result=[]
    for i in range(count):
        seed=(seed*1664525+1013904223)&0xffffffff
        result.append((i+.5+((seed>>8)/16777215-.5)*.3)/count)
    return result
assert fractions('south_travel',5)==fractions('south_travel',5)
assert fractions('south_travel',5)!=fractions('forest_travel',5)
previous=(0,1.4); legs=0; scheduled=0; kinds=set()
for step in steps:
    end=tuple(map(float,step[4:6])); distance=math.dist(previous,end)
    if distance>=70:
        legs+=1; count=max(2,math.ceil(distance/55)); scheduled+=count+1
        assert distance/count<=55
        positions=fractions(step[1],count)
        assert all(0<t<1 for t in positions)
        gaps=[(b-a)*count for a,b in zip(positions,positions[1:])]
        assert all(.7<=gap<=1.3 for gap in gaps)
        assert any(abs(gap-1)>.001 for gap in gaps)
        kinds.update(0 if i==0 else 1+(i-1)%4 for i in range(count))
    previous=end
assert kinds=={0,1,2,3,4} and legs>10
manager=(root/'SimpleGame/GameManager.cpp').read_text(encoding='utf-8-sig')
for hook in ('Interact','Update','Attack','Hint'): assert 'JourneySystem::'+hook in manager
renderer=(root/'SimpleGame/WorldRenderer.cpp').read_text(encoding='utf-8-sig')
assert renderer.count('m_JourneyTexture')>=4
assert 'if (!discovered) DrawItemSparkle(site.position,100,sparklePhase);' in renderer
assert 'SetSpriteEmission(discovered ? 0' in renderer
assert 'discovered ? .06f' in renderer
print(f'PASS static: {legs} long quest legs, {scheduled} base sites before safe placement, deterministic random 70-130% base spacing, six RGBA props and gameplay/render hooks')
print('C++ build/runtime, actual safe-placement and playability checks NOT run.')
