"""Technology reader and logical DB. Distances are integer DBU unless marked."""
import json
import re
from pathlib import Path
from collections import defaultdict
from types import SimpleNamespace as Record


def num(s):
    return int(re.search(r'\d+',s)[0])


def read_lef(root, dbu):
    tech = Record(cells={},vias={},layers={},grid=0)
    scale = lambda f: round(float(f)*dbu)
    for path in sorted((root/'lef').glob('*.lef')):
        cell = None
        for line in path.read_text().splitlines():
            t=line.split('#')[0].split()
            if not t:
                continue
            k=t[0]
            if k=='MACRO':
                cell = tech.cells[t[1]] = Record(name=t[1],pins={},obs=[],block=False)
            elif k=='MANUFACTURINGGRID':
                tech.grid=scale(t[1])
            elif cell:
                if k=='CLASS':
                    cell.block = t[1]=='BLOCK'
                    if 'WELLTAP' in t:
                        tech.tap=cell.name
                if k=='SIZE':
                    cell.w,cell.h=scale(t[1]),scale(t[3])
                if k=='PIN':
                    pin=cell.pins[t[1]]=Record(name=t[1],use='SIGNAL',rect=[])
                    rect=pin.rect
                if k=='OBS':
                    rect=cell.obs
                if k=='USE':
                    pin.use=t[1]
                if k=='DIRECTION':
                    pin.direction=t[1]
                if k=='LAYER':
                    layer=num(t[1])
                if k=='RECT':
                    rect.append((layer,*map(scale,t[1:5])))
                if k=='END' and len(t)>1 and t[1]==cell.name:
                    cell=None
        s=path.read_text()
        for name,body in re.findall(r'^LAYER (\w+)\s*\n(.*?)^END \1',s,re.S|re.M):
            if 'TYPE ROUTING' in body or 'TYPE CUT' in body:
                tech.layers[name]=Record(width=scale(re.findall(r'WIDTH\s+(\S+)\s*;',body)[-1]),
                                         space=scale(re.search(r'(?:SPACING|WIDTH\s+0\.0000)\s+(\S+)',body)[1]))
        for name,body in re.findall(r'^VIA (\w+).*?\n(.*?)^END \1',s,re.S|re.M):
            tech.vias[name]={m: tuple(map(scale,r.split())) for m,r in re.findall(r'LAYER (\w+) ;\s+RECT (.*?) ;',body)}
    return tech


def pin_center(p):
    layer,a,b,c,d=max(p.rect,key=lambda r:(r[3]-r[1])*(r[4]-r[2]))
    return (a+c)//2,(b+d)//2


def orient(box,w,h,o):
    z,a,b,c,d=box
    if o in ('S','FN'):
        a,c=w-c,w-a
    if o in ('S','FS'):
        b,d=h-d,h-b
    return z,a,b,c,d


def timing_constraints(text, interface=None, minimum=None):
    """Read explicit single-clock constraints without evaluating Tcl.

    Accept get_ports lists, escaped bus bits, simple * and ? globs,
    continued lines, and a numeric delay before or after clock options.
    Track separate early and late arrival constraints when supplied.
    """
    scalar = r'[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?'
    period = re.compile(r'(?:^|\s)-period\s+(' + scalar + r')(?=\s|$)')
    delay = re.compile(r'set_(?:input|output)_delay\s+')
    number = re.compile(r'(?:^|\s)(' + scalar + r')(?=\s|$)')
    ports = re.compile(r'\[\s*get_ports\s+(?:-quiet\s+)?(?:\{([^}]*)\}|"([^"]*)"|([^\s]+?))\s*\](?=\s|;|$)')
    # Avoid mistaking a numeric clock name for a delay.
    options = re.compile(r'(?:^|\s)-(?:clock|reference_pin)\s+(?:\[[^\n]*?\](?=\s|$)|\{[^}]*\}|"[^"]*"|\S+)')
    cycle, clocks, delays = None, [], {}
    expanded = {}
    early = {}

    def targets(pattern):
        name = pattern.replace(r'\[', '[').replace(r'\]', ']')
        if interface is None or name in interface or not ('*' in name or '?' in name):
            return (name,)
        if name not in expanded:
            # Brackets in DEF port names denote actual bus bits.
            match = re.compile(re.escape(name).replace(r'\*','.*').replace(r'\?','.'))
            expanded[name] = tuple(k for k in interface if match.fullmatch(k))
        return expanded[name]

    for raw in text.replace('\\\n', ' ').splitlines():
        line = raw.strip()
        if not line or line.startswith('#'):
            continue
        line = re.split(r'\s+?#|;', line, maxsplit=1)[0].strip()
        clock = re.match(r'create_clock\s', line)
        command = delay.match(line)
        if not (clock or command):
            continue
        if clock and cycle is None:
            match = period.search(line)
            if match:
                cycle = float(match[1])
        if command:
            args = options.sub(' ', line[command.end():])
            value = number.search(ports.sub(' ', args))
            if not value:
                continue
            amount = float(value[1])
        for group in ports.finditer(args if command else line):
            for pattern in next(v for v in group.groups() if v is not None).split():
                for name in targets(pattern):
                    if clock:
                        clocks.append(name)
                    else:
                        if '-min' not in args.split():
                            delays[name] = amount
                        if '-max' not in args.split():
                            early[name] = amount
    if cycle is None or cycle <= 0:
        raise ValueError('Missing positive SDC clock period')
    if minimum is not None:
        minimum.update(early)
    for name, amount in early.items():
        delays.setdefault(name, amount)
    return cycle, clocks, delays


class Design:
    def __init__(self,root):
        self.root=Path(root)
        self.cfg=cfg=Record(**json.loads((self.root/'case.json').read_text()))
        self.u=cfg.dbu_per_micron
        self.tech=read_lef(self.root,self.u)
        self.cells=self.tech.cells
        self.sdc=(self.root/'timing.sdc').read_text()
        s=(self.root/'input.def').read_text()
        self.header=s[:s.index('ROW ')]
        self.rows=re.findall(r'^ROW \S+ (\S+) (\d+) (\d+) (\w+) DO (\d+)',s,re.M)
        self.tracks=''.join(re.findall(r'^TRACKS .*?\n',s,re.M))
        self.grid={(num(m),axis):(int(a),int(b)) for axis,a,b,m in re.findall(
            r'TRACKS (\w) (\d+) DO \d+ STEP (\d+) LAYER (\w+)',self.tracks)}
        self.inst=dict(re.findall(r'- (\S+) (\S+) \+',s.split('COMPONENTS ',1)[1].split('END COMPONENTS')[0]))
        self.pintext=s.split('PINS ',1)[1].split('END PINS')[0].split(';',1)[1]
        self.ports={}
        for line in self.pintext.split(';'):
            if not line.strip():
                continue
            t=line.split()
            self.ports[t[1]]=Record(direction=t[t.index('DIRECTION')+1],layer=num(t[t.index('LAYER')+1]),
                                   x=int(t[-4]),y=int(t[-3]),net=t[t.index('NET')+1])
        self.io_min = {}
        self.period,self.clocks,self.io_delay=timing_constraints(self.sdc,self.ports,self.io_min)
        self.clocks=[self.ports[c].net if c in self.ports else c for c in self.clocks]
        self.nets={}
        for line in s.split('\nNETS ',1)[1].split('END NETS')[0].split(';')[1:]:
            if line.strip():
                self.nets[line.split()[1]]=re.findall(r'\( (\S+) (\S+) \)',line)
        files = sorted(self.root.glob('*.v'))
        module = re.compile(r'\bmodule\s+'+re.escape(cfg.design_name)+r'(?=\s|\()')
        self.verilog = next(s for s in (p.read_text() for p in files) if module.search(s))
        self.vcells={i.lstrip('\\'):m for m,i in re.findall(r'^\s*(\w+)\s+(\S+)\s*\(\s*\.',self.verilog,re.M)}
        # DEF quotes individual literal brackets. Preserve the original
        # component spellings in all DEF-related tables.
        canonical={i.replace(r'\[','[').replace(r'\]',']'):m for i,m in self.inst.items()}
        assert len(canonical)==len(self.inst) and canonical==self.vcells, (len(self.vcells),len(self.inst),list(canonical.keys()-self.vcells.keys())[:5])
        assert len(self.inst)==cfg.instance_count and len(self.ports)==cfg.port_count

    def clock_network(self,models):
        """Follow the SDC clock through Liberty clock gates and repeaters.

        Retain only connections leading to a clock terminal. A data
        output of a sequential element starts a new timing path.
        """
        feeds, outputs = defaultdict(set), defaultdict(set)
        endpoints = set()
        for n, pins in self.nets.items():
            for i,p in pins:
                if i == 'PIN':
                    continue
                model = models.get(self.inst[i],{})
                pin = model.get(p.split('[')[0],{})
                if pin.get('clk'):
                    endpoints.add(n)
                    feeds[i].add(n)
                if pin.get('gated'):
                    outputs[i].add(n)
                    continue
                f = model.get('func','')
                if model.get('seq') or not f:
                    continue
                if f in (p, '!'+p):
                    feeds[i].add(n)
                elif self.cells[self.inst[i]].pins[p].direction == 'OUTPUT':
                    outputs[i].add(n)
        upstream = defaultdict(set)
        for i, pins in feeds.items():
            for out in outputs[i]:
                upstream[out].update(pins)
        clocks = set(self.clocks)
        reaching = set()
        pending = list(endpoints)
        while pending:
            n = pending.pop()
            if n in reaching:
                continue
            reaching.add(n)
            pending.extend(upstream[n])
        downstream = defaultdict(set)
        for out in reaching:
            for source in upstream[out]:
                downstream[source].add(out)
        pending = list(clocks)
        while pending:
            n = pending.pop()
            for out in downstream[n] - clocks:
                clocks.add(out)
                pending.append(out)
        return clocks

    def logic(self,folder):
        """Write compact connectivity model for placement and optimization."""
        from functions import tables
        tables(self,folder/"truth")
        from liberty import read_models
        models=read_models(self)
        clocks=self.clock_network(models)
        import sys
        sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
        from access import accesses
        bad=[m for m,c in self.cells.items() if not c.block and not all(accesses(self,c).values())]
        from liberty import timing_tables
        with open(folder/"timing","w") as f, open(folder/"controls","w") as controls:
            timing_tables(self,f,controls)
        # Keep the optional library limits separate from the timing arcs.
        with open(folder/'limits','w') as f:
            for m,c in self.cells.items():
                if c.block:continue
                for name,pin in c.pins.items():
                    if pin.direction!='OUTPUT':continue
                    model=models.get(m,{}).get(name,{})
                    cap=model.get('limit',0)
                    slew=model.get('transition',0)
                    if cap>0 or slew>0:print(m,name,cap,slew,file=f)
        cfg=self.cfg
        with open(folder/'logic','w') as f:
            def out(*args):
                print(*args,file=f)
            out(self.u,self.period,*cfg.core_dbu,cfg.site_width_dbu,cfg.row_height_dbu,cfg.macro_halo_dbu)
            out(len(self.cells))
            for m,c in self.cells.items():
                pins=[p for p in c.pins.values() if p.use not in ('POWER','GROUND')]
                info=models.get(m,{})
                out(m,c.w,c.h,int(c.block),int(info.get('seq',False)),info.get('func','-'),len(pins))
                for p in pins:
                    a=info.get(p.name.split('[')[0],{})
                    out(p.name,int(p.direction=='OUTPUT'),*pin_center(p),a.get('cap',1.),int(a.get('clk',False)))
            out(len(bad),*bad)
            out(len(self.inst),len(self.ports),len(self.nets))
            for i,m in self.inst.items():
                out(i,m)
            for i,p in self.ports.items():
                late = self.io_delay.get(i,0)
                out(i,int(p.direction=='INPUT'),p.x,p.y,late,self.io_min.get(i,late))
            for n,pins in self.nets.items():
                out(n,int(n in clocks),len(pins),*(s for i,p in pins for s in ((i,p) if i!='PIN' else (p,'@'))))
