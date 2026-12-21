"""Translate from the internal legal database to DEF, structural Verilog and routing tasks."""
import sys
from pathlib import Path
from collections import defaultdict
import re
from design import Design,orient,num
from pdn import network
from interconnect import emit_rc
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from access import accesses
from placement import validate


def signal(n):
    # DEF escapes literal brackets individually. In Verilog the first
    # backslash quotes the entire identifier up to the next whitespace.
    # Only a genuine bus bit should retain an unescaped bit selection.
    if re.fullmatch(r'[A-Za-z_]\w*(?:\[\d+\])?',n):
        return n
    name = n.replace(r'\[','[').replace(r'\]',']')
    return '\\'+name+' '


def write_verilog(d,inst,netlist,f):
    first=re.search(r'^\s*\w+\s+\S+\s*\(\s*\.',d.verilog,re.M)
    f.write(d.verilog[:first.start()]+'\n')
    connections=defaultdict(dict)
    names=set()
    for n,clk,pins in netlist:
        ident=signal(n)
        if ident in names:
            raise ValueError(f'Duplicate Verilog net {ident}')
        names.add(ident)
        if n not in d.nets:
            f.write(f' wire {signal(n)};\n')
        for i,p in pins:
            if i!='PIN': connections[i][p]=signal(n)
    for i,(m,x,y,o) in inst.items():
        c=d.cells[m]
        if m==d.tech.tap:continue
        pins=connections[i]
        fields=[]
        for name in sorted({p.split('[')[0] for p in pins}):
            if name in pins:v=pins[name]
            else:
                bus=sorted((p for p in c.pins if p.startswith(name+'[')),
                           key=lambda p:int(p.split('[')[1][:-1]),reverse=True)
                v='{'+', '.join(pins[p] for p in bus)+'}'
            fields.append(f'.{name}({v})')
        f.write(f' {m} {signal(i)} ('+', '.join(fields)+');\n')
    f.write('endmodule\n')


def match_access(d,c):
    options=accesses(d,c)
    taken=[]
    ret={}
    def assign(todo):
        if not todo:return True
        p=todo[0]
        for x,y in sorted(options[p],key=lambda r:(sum(a==r[0] for a,b in taken),abs(c.h//2-r[1]))):
            if any(x==a and abs(y-b)<d.grid[3,'Y'][1]*2 for a,b in taken):continue
            ret[p]=(x,y)
            taken.append((x,y))
            if assign(todo[1:]):return True
            taken.pop()
        return False
    if not assign(sorted(options,key=lambda p:len(options[p]))):
        raise ValueError(f'No legal pin access assignment for {c.name}: {options}')
    return ret


def route_db(d,inst,netlist,obs,file,flex=False):
    cfg=d.cfg
    u=d.u
    def out(*args):print(*args,file=file)
    out(u,*(round(z*u) for z in cfg.die_um),*d.grid[2,'X'],*d.grid[3,'Y'],*d.grid[4,'X'],*d.grid[5,'Y'])
    for z in range(1,11):
        for typ in ('metal','via'):
            l=d.tech.layers[typ+str(min(z,9) if typ=='via' else z)]
            out(l.width,l.space)
    ap={}
    for i,(m,x,y,o) in inst.items():
        c=d.cells[m]
        if c.block:
            for z in range(2,5):obs.append((z,x,y,x+c.w,y+c.h))
        elif m not in ap:
            ap[m]=match_access(d,c)
    adjusted={}
    if flex:
        from access_choice import directed
        adjusted=directed(d,inst,netlist,ap)
    out(len(obs))
    for r in obs:out(*r)
    out(len(netlist))
    for n,clk,pins in netlist:
        out(n,clk,len(pins))
        for i,p in pins:
            if i=='PIN':
                t=d.ports[p]
                out(t.layer,t.x,t.y,0)
            else:
                m,x,y,o=inst[i];c=d.cells[m]
                if c.block:
                    z,a,b,e,f=orient(c.pins[p].rect[0],c.w,c.h,o)
                    assert z==3 and (a==0 or e==c.w)
                    out(z,x+(a+e)//2,y+(b+f)//2,-1 if a==0 else 1)
                else:
                    a,b=adjusted.get(i,ap[m])[p]
                    out(1,x+(c.w-a if o in ('FN','S') else a),y+(c.h-b if o in ('FS','S') else b),0)


def emit(d,work,flex=False):
    cfg=d.cfg
    ori=['N','FN','FS','S']
    x0,y0,_,_=cfg.core_dbu
    sx,sy=cfg.site_width_dbu,cfg.row_height_dbu
    rows=[];inst={};nets=[];ntap=0
    metadata = {k: [] for k in ('Q', 'A', 'L')}
    # Keep each metadata stream in file order during the layout scan.
    for line in (work/'layout').read_text().splitlines():
        if line[:1] in metadata and line[1:2]==' ':
            metadata[line[0]].append(line[2:])
            continue
        k,*s=line.split()
        if k=='R':rows.append(tuple(map(int,s)))
        if k=='T':
            a,b=map(int,s)
            inst['pnr_tap_'+str(ntap)]=(d.tech.tap,x0+a*sx,y0+b*sy,d.rows[b][3])
            ntap+=1
        if k=='C':
            i,m,x,y,o=s
            flip=int(o)
            if not d.cells[m].block:
                polarity=d.rows[(int(y)-y0)//sy][3]
                flip=(flip&1)+(2 if polarity=="FS" else 0)
            if i in inst:raise ValueError(("duplicate instance",i))
            inst[i]=(m,int(x),int(y),ori[flip])
        if k=='N':
            n,clk,*terms=s
            nets.append((n,clk,list(zip(terms[::2],terms[1::2]))))
    assert {p:n for n,_,pins in nets for i,p in pins if i=='PIN'}=={i:p.net for i,p in d.ports.items()}
    print(validate(d,rows,inst),file=sys.stderr)
    pins,special,obs=network(d,rows,inst)
    with (work/'netlist.v').open('w') as f:
        write_verilog(d,inst,nets,f)
    with (work/'prefix').open('w') as f:
        f.write(d.header)
        for j,(l,h,b) in enumerate(rows):
            site,_,_,ori,_=d.rows[b]
            f.write(f'ROW ROW_{j} {site} {x0+l*sx} {y0+b*sy} {ori} DO {h-l} BY 1 STEP {sx} 0 ;\n')
        f.write(d.tracks+f'COMPONENTS {len(inst)} ;\n')
        for i,(m,x,y,o) in inst.items():
            status='FIXED' if d.cells[m].block or m==d.tech.tap else 'PLACED'
            f.write(f' - {i} {m} + {status} ( {x} {y} ) {o} ;\n')
        f.write(f'END COMPONENTS\nPINS {len(d.ports)+2} ;'+d.pintext+pins+'END PINS\n')
        f.write(special+f'NETS {len(nets)} ;\n')
    with (work/'terms').open('w') as f:
        for n,clk,pins in nets:
            f.write(' - '+n+' '+ ' '.join(f'( {i} {p} )' for i,p in pins)+' + USE SIGNAL\n')
    with (work/'route.db').open('w') as f:
        route_db(d,inst,nets,obs,f,flex)
        for kind in ('Q','A'):
            print(len(metadata[kind]),file=f)
            for line in metadata[kind]:
                print(line,file=f)
        emit_rc(d.root,metadata['L'],f)


def profile(d):
    """Use standard-cell area as a fraction of core not occupied by RAMs."""
    x0, y0, x1, y1 = d.cfg.core_dbu
    available = (x1-x0) * (y1-y0)
    active = 0
    for master in d.inst.values():
        cell = d.cells[master]
        if cell.block:
            available -= cell.w * cell.h
        else:
            active += cell.w * cell.h
    rho = active / max(1, available)
    print(f'Standard cell utilization outside blocks {rho:.3f}', file=sys.stderr)
    return int(rho >= .20)


if __name__=='__main__':
    d=Design(sys.argv[1])
    folder=Path(sys.argv[2])
    if sys.argv[3]=='logic':
        d.logic(folder)
        (folder / 'profile').write_text(f'{profile(d)}\n')
    else:
        emit(d,folder)
