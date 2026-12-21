#!/usr/bin/env python3
"""Reconstruct signal trees from the emitted DEF and estimate Elmore delay.

Usage: python3 tools/rc.py DATA OUT/final.def > routed.tsv
Resistances in kOhm, capacitances in fF, delays in ns. Uses setRC.tcl
per-layer values, LEF cut resistance and Liberty pin loads. NEIGHBOR adds
a uniform per-micron capacitance for each track-pitch parallel span.
This is a screening estimate without switching windows or waveform analysis.
"""
from collections import defaultdict
import os
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'src'))
from design import Design, orient
from emit import match_access
from liberty import read_models
from parallel import scan
from interconnect import read_rc


class Network:
    def __init__(self, root, path):
        self.db = d = Design(root)
        self.models = read_models(d)
        self.rc,self.cut = read_rc(root)
        self.ceiling = float(os.getenv("RC_CEILING","inf"))
        # Concentrate a uniform equivalent share of lateral coupling along
        # each wire. Clock and data activity are not inferred here.
        self.coupling = {}
        cc = float(os.getenv('NEIGHBOR', '.045'))
        if cc:
            items = scan(root,path)
            next(items)
            for n, length, close, *_ in items:
                self.coupling[n] = cc*close/length
        self.inst, self.ap = {}, {}
        s = path.read_text()
        for i,m,x,y,o in re.findall(r'- (\S+) (\S+) \+ (?:PLACED|FIXED) \( (\d+) (\d+) \) (\w+)', s):
            self.inst[i] = m, int(x), int(y), o
        self.nets = s.split('\nNETS ',1)[1].split('END NETS',1)[0]

    def pin(self, i, p):
        d = self.db
        if i == 'PIN':
            t = d.ports[p]
            return (t.layer,t.x,t.y), 0.
        m,x,y,o = self.inst[i]
        cell = d.cells[m]
        if cell.block:
            z,a,b,e,f = orient(cell.pins[p].rect[0],cell.w,cell.h,o)
            pos = (z,x+(a+e)//2,y+(b+f)//2)
        else:
            if m not in self.ap:
                self.ap[m] = match_access(d,cell)
            a,b = self.ap[m][p]
            pos = (1,x+(cell.w-a if o in ('FN','S') else a),y+(cell.h-b if o in ('FS','S') else b))
        data = self.models.get(m,{}).get(p.split('[')[0],{})
        return pos, data.get('cap',1.)

    def delays(self, name, pins, shapes):
        adjacency, cap = defaultdict(list), defaultdict(float)
        lines = defaultdict(list)
        length = 0.
        extra = self.coupling.get(name,0.)
        def link(a,b,r,c):
            adjacency[a].append((b,r))
            adjacency[b].append((a,r))
            cap[a] += c*.5
            cap[b] += c*.5
        terms = [self.pin(i,p) for i,p in pins]
        contacts = []
        for z,x,y,a,b,via in shapes:
            z,x,y = int(z),int(x),int(y)
            if via:
                if z == 1:
                    contacts.append((z,x,y))
                link((z,x,y),(z+1,x,y),self.cut[z],.12)
            else:
                u,v = (z,x,y),(z,int(a),int(b))
                key = z, y if z%2 else x
                lines[key].append(tuple(sorted((u,v))))
        # The DEF writer emits M1 cuts in pin order. A directed access
        # may differ from the default for that master. Verify contact
        # with the actual pin before taking the alternate coordinate.
        k = 0
        for j,(t,load) in enumerate(terms):
            if t[0] != 1:
                continue
            landing = contacts[k]
            k += 1
            if landing == t:
                continue
            i,p = pins[j]
            m,x,y,o = self.inst[i]
            c = self.db.cells[m]
            dx,dy = landing[1]-x,landing[2]-y
            if o in ('FN','S'):
                dx = c.w-dx
            if o in ('FS','S'):
                dy = c.h-dy
            if any(a<=dx<=b and u<=dy<=v for _,a,u,b,v in c.pins[p].rect):
                terms[j] = landing,load
        for t,load in terms[1:]:
            cap[t] += load
        # Tap the distributed wires at every via and pin, including those
        # falling strictly inside an exported collinear union.
        points = defaultdict(list)
        for t in set(adjacency) | {t for t,_ in terms}:
            z,x,y = t
            points[z,y if z%2 else x].append(t)
        for (z,fixed),spans in lines.items():
            r,c = self.rc[z]
            for start,stop in spans:
                a = start
                for b in sorted([t for t in points[z,fixed] if start<t<stop])+[stop]:
                    if a==b:
                        continue
                    dist = (abs(a[1]-b[1])+abs(a[2]-b[2]))/self.db.u
                    link(a,b,dist*r,dist*(min(self.ceiling,c)+extra))
                    length += dist
                    a = b
        root = terms[0][0]
        tree, parent = [root], {root:None}
        for t in tree:
            for u,r in adjacency[t]:
                if u not in parent:
                    tree.append(u)
                    parent[u] = (t,r)
        if len(tree)!=len(adjacency) or any(t not in parent for t,_ in terms):
            raise ValueError(('open net',name))
        for t in reversed(tree[1:]):
            cap[parent[t][0]] += cap[t]
        delay = {root:0.}
        for t in tree[1:]:
            u,r = parent[t]
            delay[t] = delay[u]+r*cap[t]*.001
        return length, cap[root], [delay[t] for t,_ in terms[1:]]

    def report(self):
        shapes = re.compile(r'(?:ROUTED|NEW) metal(\d+) \( (\d+) (\d+) \) (?:\( (\d+) (\d+) \)|(via\d+_\d+))')
        print('net','length_um','total_ff','max_ns','sink_delays_ns_in_DEF_order',sep='\t')
        for item in self.nets.split(';')[1:]:
            if not item.strip():
                continue
            name = item.split(None,2)[1]
            pins = re.findall(r'\( (\S+) (\S+) \)',item.split('+ USE',1)[0])
            if len(pins)<2:
                continue
            length,cap,delays = self.delays(name,pins,shapes.findall(item))
            print(name, round(length,5),round(cap,5),round(max(delays),7),
                  *(round(v,7) for v in delays),sep='\t')


if __name__ == '__main__':
    Network(*map(Path,sys.argv[1:])).report()
