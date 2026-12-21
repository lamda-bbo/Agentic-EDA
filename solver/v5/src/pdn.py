"""Generate a connected follow-pin network and upper-level mesh, plus routing keepouts."""
from collections import defaultdict
import re
from design import orient


def merged(intervals, gap=0):
    out=[]
    for a,b in sorted(intervals):
        if not out or a>out[-1][1]+gap:
            out.append((a,b))
        else:
            out[-1]=(out[-1][0],max(out[-1][1],b))
    return out


def alternating_columns(seed, rails, left, right, site, space):
    """Cover short rails on interleaved sets of legal supply columns.

    Every fragment with at least two strides contains a site for each
    polarity. The legalizer drops shorter remnants. Pick only the columns
    needed for connectivity and those closest to the nominal mesh.
    """
    step=(space+site-1)//site*site
    cols=set()
    for k in range(2):
        choices=range(left+site//2+k*step,right,2*step)
        for x,i in sorted(seed):
            if i==k and choices:
                cols.add((min(choices,key=lambda p: abs(p-x)),k))
        for lo,hi,row in rails:
            if row%2!=k or any(lo<=x<hi and i==k for x,i in cols):
                continue
            pts=[x for x in choices if lo<=x<hi]
            if not pts:
                raise ValueError(('fragment too short for supply pair',lo,hi,row))
            cols.add((min(pts,key=lambda x: abs(2*x-lo-hi)),k))
    return cols


def network(db,rows,inst):
    cfg=db.cfg
    u=db.u
    du=lambda x:round(x*u)
    x0,y0,x1,y1=cfg.core_dbu
    sy,sx=cfg.row_height_dbu,cfg.site_width_dbu
    special=defaultdict(list)
    pins=[]
    obs=[]
    supplies={p.use:p.name for p in db.cells[db.tech.tap].pins.values()}
    labels=[supplies['GROUND'],supplies['POWER']]
    if db.rows[0][3]=='FS':
        labels.reverse()
    def wire(k,z,w,x,y,a,b):
        assert (x==a) != (y==b)
        shape='FOLLOWPIN' if z==1 else 'STRIPE'
        special[k].append(f'metal{z} {w} + SHAPE {shape} ( {x} {y} ) ( {a} {b} )')
        if z>1:
            obs.append((z,min(x,a)-(x==a)*w//2,min(y,b)-(y==b)*w//2,
                          max(x,a)+(x==a)*w//2,max(y,b)+(y==b)*w//2))
    def via(k,x,y,lo,hi):
        for z in range(lo,hi):
            name={1:'via1_4',2:'via2_5',3:'via3_2'}.get(z,f'via{z}_0')
            special[k].append(f'metal{z} 0 + SHAPE STRIPE ( {x} {y} ) {name}')
            for layer,(a,b,c,d) in db.tech.vias[name].items():
                if layer=='metal1': continue
                j=int(re.search(r'\d+',layer)[0])
                obs.append((-j if layer.startswith('via') else j,x+a,y+b,x+c,y+d))
    # Generate non-overlapping rail rectangles shared by adjacent rows.
    spans=defaultdict(list)
    for l,h,b in rows:
        for j in (b,b+1):
            spans[j].append((x0+l*sx,x0+h*sx))
    rails=[(l,h,j) for j,r in spans.items() for l,h in merged(r)]
    pdn=(db.root/'pdn.tcl').read_text()
    pitch=du(float(re.search(r'layer \{metal4\}.*?-pitch \{([\d.]+)',pdn)[1]))
    # Place paired columns on site centers. Insert columns at otherwise isolated fragments.
    columns=set()
    for x in range(x0+pitch//3,x1-du(3),pitch):
        a=x0+((x-x0)//sx)*sx+sx//2
        columns.add((a,0))
        columns.add((a+12*sx,1))
    # Try the nominal pitch first. A centered stripe on a narrow
    # fragment can exclude all positions for the other polarity.
    seed=columns.copy()
    clearance=du(.9)
    short_first=sorted(rails,key=lambda t:t[1]-t[0])
    for l,h,j in short_first:
        k=j%2
        if any(k==i and l+sx//2<=x<=h-sx//2 for x,i in columns):
            continue
        spots=[a for a in range(l+sx//2,h,sx)
               if all(abs(a-x)>=clearance for x,_ in columns)]
        if not spots:
            columns=alternating_columns(seed,short_first,x0,x1,sx,clearance)
            break
        x=max(spots,key=lambda a:min([abs(a-x) for x,i in columns]+[2*(a-l),2*(h-a)]))
        columns.add((x,k))
    branches=defaultdict(list)
    for l,h,j in rails:
        k=j%2
        y=y0+j*sy
        wire(k,1,du(.17),l,y,h,y)
        for x,i in sorted(columns):
            if k!=i or x<l+sx//2 or x>h-sx//2:continue
            via(k,x,y,1,4)
            branches[x,k].append((y,y))
    for (x,k),intervals in branches.items():
        wire(k,8,du(.48),x,y0,x,y1)
        for a,b in merged(intervals,2*sy):
            wire(k,4,du(.24),x,a-du(.14),x,b+du(.14))
            # Inter-layer feeds avoid long resistive trunks.
            n=(b-a)//du(44)+1
            for j in range(n):
                y=a+round((b-a)*(j+.5)/(n*sy))*sy
                y=min(y1-du(.35),max(y0+du(.35),y))
                via(k,x,y,4,8)
    # Pick mesh tracks away from the feed vias. Each SRAM supply bar
    # connects directly to horizontal stripes on the next routing layer.
    mesh=defaultdict(set)
    feed={q[2]+du(.2) for q in obs if q[0]==-7}
    def collector(k,ideal,lo,hi):
        def good(y):
            return all(abs(v-y)>=du(1.6) for v in feed|mesh[0]|mesh[1])
        reuse=[y for y in mesh[k] if lo<=y<=hi and abs(y-ideal)<du(6)]
        if reuse:return min(reuse,key=lambda y:abs(y-ideal))
        for t in range(1000):
            for sign in (1,-1):
                y=round(ideal/db.tech.grid)*db.tech.grid+sign*t*du(.1)
                if lo<=y<=hi and good(y):
                    mesh[k].add(y)
                    return y
        raise ValueError(('no PDN collector',k,lo,hi))
    for name,(master,x,y,o) in inst.items():
        c=db.cells[master]
        if not c.block:continue
        for k,supply in enumerate(labels):
            bars=[orient(q,c.w,c.h,o) for q in c.pins[supply].rect]
            assert all(r[0]==4 for r in bars)
            lo=y+max(r[2] for r in bars)+du(.3)
            hi=y+min(r[4] for r in bars)-du(.3)
            xs=sorted(x+(a+c1)//2 for z,a,b,c1,d in bars)
            n=1+(hi-lo)//du(39)
            for j in range(n):
                v=collector(k,lo+(hi-lo)*(j+.35+.30*k)/n,lo,hi)
                wire(k,5,du(.24),xs[0]-du(.14),v,xs[-1]+du(.14),v)
                for a in xs:via(k,a,v,4,5)
                for a in xs[::8]:via(k,a,v,5,7)
    for k,name in enumerate(labels):
        if not mesh[k]:
            collector(k,(y0+y1)//2+k*du(4),y0,y1)
        for y in sorted(mesh[k]):
            wire(k,7,du(.48),x0,y,x1,y)
            for x,i in sorted(branches):
                if i==k:via(k,x,y,7,8)
        use='POWER' if name==supplies['POWER'] else 'GROUND'
        v=min(mesh[k])
        pins.append(f'- {name} + NET {name} + SPECIAL + DIRECTION INOUT + USE {use}\n'
                    f'  + PORT + LAYER metal7 ( 0 {-du(.24)} ) ( {x1-x0} {du(.24)} ) + FIXED ( {x0} {v} ) N ;\n')
    text='SPECIALNETS 2 ;\n'
    for k,name in enumerate(labels):
        use='POWER' if name==supplies['POWER'] else 'GROUND'
        text+=f'- {name} ( PIN {name} ) ( * {name} ) + USE {use}\n  + ROUTED '
        text+='\n    NEW '.join(special[k])+' ;\n'
    return ''.join(pins), text+'END SPECIALNETS\n',obs
