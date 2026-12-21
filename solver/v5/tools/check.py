#!/usr/bin/env python3
"""Check emitted NG45 DEF routing geometry, cut spacing and pin connectivity.

Usage: python3 tools/check.py DATA FINAL.DEF
Signal routing and the actual special wire rectangles are checked. This is a
single-width checker, not a substitute for full foundry or timing verification.
"""
import re
import sys
import subprocess
import tempfile
from pathlib import Path

tools=Path(__file__).resolve().parent
sys.path.insert(0,str(tools.parent/'src'))
from design import Design,orient,num
from access import has_notch


def geometry(d,s,f):
    def line(*a):print(*a,file=f)
    layers=d.tech.layers
    notches=0
    via={}
    for name,l in layers.items():
        line('L',num(name)*(-1 if name.startswith('via') else 1),l.space)
    for name,v in d.tech.vias.items():
        via[name]=[(num(z)*(-1 if z.startswith('via') else 1),*q) for z,q in v.items()]
    inst={}
    for i,m,x,y,o in re.findall(r'- (\S+) (\S+) \+ (?:PLACED|FIXED) \( (\d+) (\d+) \) (\w+)',s):
        inst[i]=(d.cells[m],int(x),int(y),o)
    def boxes(k,x,y,rect):
        line(k,len(rect),*(v for z,a,b,c,e in rect for v in (z,x+a,y+b,x+c,y+e)))
    segments=re.compile(r'(?:ROUTED|NEW) (metal\d+)(?: (\d+) \+ SHAPE \w+)? \( (\d+) (\d+) \) (?:\( (\d+) (\d+) \)|(via\d+_\d+))')
    # The supply port is the origin of each special net. Include every
    # rail and macro strap, so clipping a row feed creates a local open.
    supplies = {}
    ports = s.split('\nPINS ',1)[1].split('END PINS',1)[0]
    for entry in ports.split(';')[1:]:
        if '+ SPECIAL' not in entry:
            continue
        m = re.search(r'\+ LAYER (metal\d+) \( (-?\d+) (-?\d+) \) \( (-?\d+) (-?\d+) \) \+ FIXED \( (\d+) (\d+) \) N',entry)
        assert m,entry
        layer,a,b,c,e,x,y=m.groups()
        supplies[entry.split()[1]]=(int(x),int(y),[(num(layer),int(a),int(b),int(c),int(e))])
    assert len(supplies)==2,'Expected two top-level supply ports'
    for section in ('SPECIALNETS','NETS'):
        fragment=s.split('\n'+section+' ',1)[1].split('END '+section)[0]
        total=0;nv=0
        for net in fragment.split(';')[1:]:
            if not net.strip():continue
            name=net.split(None,2)[1];line('N',name)
            access=[]
            if section=='SPECIALNETS':
                boxes('P',*supplies[name])
                for i,(cell,x,y,o) in inst.items():
                    pin=cell.pins[name]
                    assert pin.use in ('POWER','GROUND'),(i,name)
                    for rect in pin.rect:
                        boxes('P',x,y,[orient(rect,cell.w,cell.h,o)])
            else:
                for i,p in re.findall(r'\( (\S+) (\S+) \)',net.split('+',1)[0]):
                    if i=='PIN':
                        t=d.ports[p];h=layers['metal'+str(t.layer)].width//2
                        boxes('P',t.x,t.y,[(t.layer,-h,-h,h,h)])
                    else:
                        c,x,y,o=inst[i]
                        pins=[orient(b,c.w,c.h,o) for b in c.pins[p].rect]
                        boxes('P',x,y,pins)
                        if not c.block and len(pins)>1:access.append((i,p,pins,x,y))
            for m,w,x,y,a,b,v in segments.findall(net):
                x=int(x);y=int(y)
                if v:
                    if section=='NETS' and num(v)==1:
                        _,_,hx,hy=d.tech.vias[v]['metal1']
                        for i,p,pins,x0,y0 in access:
                            if any(a<=x-x0<=c and b<=y-y0<=e for _,a,b,c,e in pins):
                                if has_notch(pins,x-x0,y-y0,hx,hy,layers['metal1'].space):
                                    print('Same-pin notch',name,i,p,x,y)
                                    notches+=1
                    nv+=1
                    boxes('R',x,y,via[v])
                else:
                    a=int(a);b=int(b);h=int(w or layers[m].width)//2
                    total+=abs(a-x)+abs(b-y)
                    hx=h if x==a or not w else 0
                    hy=h if y==b or not w else 0
                    line('R',1,num(m),min(a,x)-hx,min(b,y)-hy,max(a,x)+hx,max(b,y)+hy)
        print(section,'segments (um)',total/d.u,'vias',nv,flush=True)


    return notches

if __name__=='__main__':
    with tempfile.TemporaryDirectory() as tmp:
        exe=Path(tmp)/'sweep'
        subprocess.run(['g++','-std=c++17','-O3',tools/'sweep.cpp','-o',exe],check=True)
        p=subprocess.Popen([exe],stdin=subprocess.PIPE,text=True)
        with p.stdin as pipe:
            notches=geometry(Design(sys.argv[1]),Path(sys.argv[2]).read_text(),pipe)
        sys.exit(p.wait() or bool(notches))
