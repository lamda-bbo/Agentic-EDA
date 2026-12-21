#!/usr/bin/env python3
"""Bit-parallel differential simulation at independent state cut points.

Run with DATA and a retained layout file. Compares every sequential input and
every primary output. This is a fast regression screen, not a proof.
"""
from collections import defaultdict
import random
import sys
from pathlib import Path
import tempfile
src=Path(__file__).resolve().parents[1]/'src'
sys.path.insert(0,str(src))
from design import Design
from functions import tables


def partitions(d,inst,nets,truth):
    out={};inputs=defaultdict(dict);observations={}
    for n,terms in nets.items():
        for i,p in terms:
            if i=='PIN':
                driver=d.ports[p].direction=='INPUT'
            else:
                driver=d.cells[inst[i]].pins[p].direction=='OUTPUT'
            if driver:
                assert n not in out,n
                out[n]=(i,p)
            elif i=='PIN' or inst[i] not in truth:
                observations[i,p]=n
            else:
                inputs[i][p]=n
    return out,inputs,observations


def simulate(d,inst,nets,truth,stim,mask):
    out,inputs,obs=partitions(d,inst,nets,truth)
    cache={}
    visiting = set()
    # Explicit postorder stack also handles cones deeper than Python's
    # recursion limit. Skip unobserved combinational logic.
    for target in obs.values():
        stack = [(target,False)]
        while stack:
            n,ready = stack.pop()
            if n in cache:
                continue
            i,p = out[n]
            if i == 'PIN' or inst[i] not in truth:
                cache[n] = stim[i,p]
                continue
            m = inst[i]
            sources = [inputs[i][pin.name] for pin in d.cells[m].pins.values()
                       if pin.direction == 'INPUT']
            if not ready:
                if n in visiting:
                    raise ValueError(('combinational cycle at',n))
                visiting.add(n)
                stack.append((n,True))
                stack.extend((q,False) for q in reversed(sources) if q not in cache)
                continue
            visiting.remove(n)
            args = [cache[q] for q in sources]
            t = truth[m][p] if isinstance(truth[m],dict) else truth[m]
            value = 0
            while t:
                bit = (t&-t).bit_length()-1
                t &= t-1
                s = mask
                for k,a in enumerate(args):
                    s &= a if (bit>>k)&1 else ~a
                value |= s
            cache[n] = value
    return {key:cache[n] for key,n in obs.items()}


def check(d,layout,npat=2048,truth_path=None):
    # The entrypoint has already generated the matching truth tables
    # inside this job. Standalone checks rebuild them from the library.
    if truth_path is None:
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/'functions'
            tables(d,path)
            return check(d,layout,npat,path)
    truth={m:int(v) for m,v in map(str.split,truth_path.read_text().splitlines())}
    multi = truth_path.with_name('multi')
    if multi.exists():
        for m, p, v in map(str.split, multi.read_text().splitlines()):
            truth.setdefault(m, {})[p] = int(v)
    inst={};nets={}
    for k,*a in map(str.split,Path(layout).read_text().splitlines()):
        if k=='C':inst[a[0]]=a[1]
        if k=='N':nets[a[0]]=list(zip(a[2::2],a[3::2]))
    rng=random.Random(131)
    stim=defaultdict(lambda:rng.getrandbits(npat))
    mask=(1<<npat)-1
    ref=simulate(d,d.inst,d.nets,truth,stim,mask)
    test=simulate(d,inst,nets,truth,stim,mask)
    assert ref.keys()==test.keys(),'observation set changed'
    errors=[key for key in ref if ref[key]!=test[key]]
    print(f'{len(errors)} differing observations of {len(ref)}, {npat} random vectors',errors[:5])
    return not errors


if __name__=='__main__':
    sys.exit(not check(Design(sys.argv[1]),sys.argv[2]))
