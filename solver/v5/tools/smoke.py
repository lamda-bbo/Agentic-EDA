#!/usr/bin/env python3
"""Create a small standalone regression design from a stream platform.

Usage: python3 tools/smoke.py DATA NEW_DIR [--banks N] [--gated] [--flip]
Pass --memory 0 1 2 to alternate three memory types by increasing area.
The generated case links only platform data, so retain DATA. Use a fresh
directory. Feed that directory to run_pnr.sh as an independent input.
"""
import argparse
from collections import defaultdict
import json
import math
from pathlib import Path
import re
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'src'))
from design import Design
from liberty import read_models
from functions import truth_table
from liberty import groups, attr
from itertools import permutations


def output_gate(db, models, arity, value):
    """Match a small combinational gate in any input pin order."""
    gates = []
    for path in sorted((db.root/'lib').glob('*.lib')):
        for key, body in groups(path.read_text(), 'cell'):
            if key not in db.cells or models[key]['seq'] or 'three_state' in body:
                continue
            cell = db.cells[key]
            pins = [p for p in cell.pins.values() if p.use not in ('POWER','GROUND')]
            inputs = [p.name for p in pins if p.direction=='INPUT']
            outputs = [p.name for p in pins if p.direction=='OUTPUT']
            if len(inputs)!=arity or len(outputs)!=1:
                continue
            for pin, info in groups(body, 'pin'):
                if pin != outputs[0]:
                    continue
                for order in permutations(inputs):
                    try:
                        bits = truth_table(attr(info,'function'), order)
                    except (SyntaxError, KeyError, ValueError):
                        continue
                    if bits == value:
                        gates.append((cell.w*cell.h,key,*order,pin))
                        break
    if not gates:
        raise ValueError(f'Cannot find a gate for {arity} inputs with truth table {value}')
    return min(gates)[1:]


def generate(args):
    db = Design(args.data)
    models = read_models(db)
    cfg = db.cfg
    gates, flops, memories = [], [], []
    for key,c in db.cells.items():
        if c.block:
            memories.append((c.w*c.h,key))
            continue
        info = models.get(key,{})
        if not info.get('seq'):
            continue
        terms = [p for p in c.pins.values() if p.use not in ('POWER','GROUND')]
        clocks = [p.name for p in terms if info.get(p.name,{}).get('clk')]
        data = [p.name for p in terms if p.direction == 'INPUT' and p.name not in clocks]
        outputs = [p.name for p in terms if p.direction == 'OUTPUT']
        if len(clocks)!=1 or len(data)!=1 or not outputs:
            continue
        if info[outputs[0]].get('gated'):
            gates.append((c.w,key,clocks[0],data[0],outputs[0]))
        elif len(outputs)==2:
            flops.append((c.w,key,clocks[0],data[0],outputs[0]))
    types = [sorted(memories)[rank][1] for rank in args.memory]
    _,ff,clock,din,q = min(flops)
    count = args.banks
    if args.input_group < 0:
        raise ValueError('Need a nonnegative input group size')
    if args.stages < 1:
        raise ValueError("Need one or more read pipeline stages")
    if count<1:
        raise ValueError('Need one or more RAM banks')
    top = 'MemoryGrid'+str(count)
    cells = {}
    ins,outs = ['pulse'],[]
    if args.mask_delay is not None:
        if not 0<=args.mask_delay<1:
            raise ValueError('Mask delay must be a fraction in [0,1)')
        mask,a,b,y = output_gate(db,models,2,8)
        ins.append('read_enable')
    if args.inverted_select:
        if args.stages < 3:
            raise ValueError('Selecting between two pipeline taps requires at least three stages')
        mux,ma,mb,ms,my = output_gate(db,models,3,202)
        inv,ia,iy = output_gate(db,models,1,1)
        ins.append('select_tap')
    nets = defaultdict(list)
    def connect(master, inst, pins):
        cells[inst] = (master,pins)
        for pin,n in pins.items():
            nets[n].append((inst,pin))
    # Share control and write ports between banks to exercise high fanout.
    banks = [types[k % len(types)] for k in range(count)]
    for k,ram in enumerate(banks):
        macro = db.cells[ram]
        capture = ins[0]
        if args.gated:
            _,gate,ck,en,gout = min(gates)
            capture = 'local_clk_'+str(k)
            enable = 'enable_'+str(k)
            ins.append(enable)
            connect(gate,'gate_'+str(k),{ck:ins[0],en:enable,gout:capture})
        pins = {}
        index = 0
        for p in macro.pins.values():
            if p.use in ('POWER','GROUND'):
                continue
            pin = p.name
            if p.direction == 'OUTPUT':
                tag = str(len(outs))
                wire,port = 'read_'+tag,'value_'+tag
                if args.literal_indices:
                    wire = 'read_bus\\['+tag+'\\]'
                outs.append(port)
                pins[pin] = wire
                dest = 'raw_'+tag if args.mask_delay is not None else port
                for stage in range(args.stages):
                    suffix = tag if stage == 0 else f'{tag}_{stage}'
                    output = dest if stage+1 == args.stages else 'stage_'+suffix
                    if args.inverted_select and stage+1 == args.stages:
                        mid = 'selected_'+tag
                        connect(mux, 'mux_'+tag, {ma:prev,mb:wire,ms:'select_tap',my:mid})
                        wire = 'inverted_'+tag
                        connect(inv, 'inv_'+tag, {ia:mid,iy:wire})
                    connect(ff,'capture_'+suffix,{clock:capture,din:wire,q:output})
                    prev,wire = wire,output
                if args.mask_delay is not None:
                    connect(mask,'mask_'+tag,{a:wire,b:'read_enable',y:port})
            elif models[ram][pin.split('[')[0]].get('clk'):
                pins[pin] = ins[0]
            else:
                name = 'write_'+str(index)
                if args.input_group:
                    name += '_group_'+str(k//args.input_group)
                index += 1
                pins[pin] = name
                if name not in nets:
                    ins.append(name)
        connect(ram,'bank_'+str(k),pins)
    ports = ins+outs
    for p in ports:
        nets[p].append(('PIN',p))

    # Allow for the halo, a placement channel and two tracks per port.
    left,bottom = cfg.core_dbu[:2]
    sx,sy = cfg.site_width_dbu,cfg.row_height_dbu
    halo = cfg.macro_halo_dbu
    cols = args.columns or math.ceil(math.sqrt(count))
    if cols<1:
        raise ValueError("Need one or more columns")
    # Size each row for its tallest bank and each column for its widest.
    # Retain the requested number of columns in single-type tests.
    rows = math.ceil(count/cols)
    widths = [max((db.cells[m].w for m in banks[i::cols]),default=db.cells[banks[0]].w)
              for i in range(cols)]
    heights = [max(db.cells[m].h for m in banks[i:i+cols])
               for i in range(0,count,cols)]
    first,pitch = db.grid[6,'X']
    half = db.tech.layers['metal6'].width//2
    width = max(sum(widths)+cols*3*halo+2*halo,2*pitch*(max(len(ins),len(outs))+2))
    if not 1 <= args.width_scale <= 10:
        raise ValueError('Width scale must be in [1,10]')
    width = math.ceil(args.width_scale*width)
    height = sum(heights)+rows*3*halo+2*halo
    nx,ny = math.ceil(width/sx),math.ceil(height/sy)
    dx,dy = left*2+sx*nx,bottom*2+sy*ny
    du,dv = dx/db.u,dy/db.u
    dest = args.directory
    dest.mkdir(parents=True)
    for p in ('lef','lib','tapcell.tcl','pdn.tcl','rcx_patterns.rules','setRC.tcl'):
        (dest/p).symlink_to((args.data/p).resolve())
    data = dict(design_name=top, slug=top, period_ns=args.period, freq_mhz=1000/args.period,
                dbu_per_micron=db.u, macro_halo_dbu=halo, row_height_dbu=sy, site_width_dbu=sx,
                row_origin_y_dbu=bottom, site_origin_x_dbu=left, die_um=[0,0,du,dv],
                die_um2=du*dv, core_dbu=[left,bottom,dx-left,dy-bottom], macro_count=count,
                instance_count=len(cells), port_count=len(ports), net_count=len(nets),
                state_instances=count*(1+int(args.gated))+args.stages*len(outs))
    (dest/'case.json').write_text(json.dumps(data,indent=2))
    with (dest/'timing.sdc').open('w') as f:
        print('current_design',top,file=f)
        print('create_clock -name test -period',args.period,'[get_ports {pulse}]',file=f)
        for p in ports[1:]:
            command = 'set_input_delay' if p in ins else 'set_output_delay'
            delay = args.mask_delay if p=='read_enable' else .15
            print(command,args.period*delay,'-clock [get_clocks {test}] [get_ports {'+p+'}]',file=f)
    def identifier(name):
        if args.literal_indices and name.startswith('read_bus'):
            return '\\'+name.replace('\\','')+' '
        return name
    with (dest/(top+'.v')).open('w') as f:
        print(f'module {top} ('+', '.join(ports)+');',file=f)
        print('input '+', '.join(ins)+';',file=f)
        print('output '+', '.join(outs)+';',file=f)
        print('wire '+', '.join(map(identifier,sorted(set(nets)-set(ports))))+';',file=f)
        for i,(m,pins) in cells.items():
            fields = []
            grouped = defaultdict(list)
            for p,n in pins.items():
                tag,*bit = p.rstrip(']').split('[')
                grouped[tag].append((int(bit[0]) if bit else 0,n))
            for p,bus in grouped.items():
                v = ', '.join(identifier(n) for _,n in sorted(bus,reverse=True))
                fields.append('.'+p+'('+('{'+v+'}' if len(bus)>1 else v)+')')
            print(m,i,'('+', '.join(fields)+');',file=f)
        print('endmodule',file=f)
    with (dest/'input.def').open('w') as f:
        def line(*s):
            print(*s,file=f)
        line('VERSION 5.8 ;\nDIVIDERCHAR "/" ;\nBUSBITCHARS "[]" ;')
        line('DESIGN',top,';\nUNITS DISTANCE MICRONS',db.u,';')
        line('DIEAREA ( 0 0 ) (',dx,dy,') ;')
        for j in range(ny):
            ori = 'FS' if (j+args.flip)%2 else 'N'
            line('ROW row_'+str(j),db.rows[0][0],left,bottom+j*sy,ori,'DO',nx,'BY 1 STEP',sx,'0 ;')
        for (z,axis),(a,b) in db.grid.items():
            bound = dx if axis=='X' else dy
            line('TRACKS',axis,a,'DO',(bound-a)//b,'STEP',b,'LAYER metal'+str(z),';')
        line('COMPONENTS',len(cells),';')
        for i,(m,_) in cells.items():
            line('-',i,m,'+ UNPLACED ;')
        line('END COMPONENTS\nPINS',len(ports),';')
        for group,direction,y in ((ins,'INPUT',half),(outs,'OUTPUT',dy-half)):
            for k,p in enumerate(group):
                x = first+pitch*round(((k+1)*dx/(len(group)+1)-first)/pitch)
                line('-',p,'+ NET',p,'+ DIRECTION',direction,'+ USE SIGNAL + PORT + LAYER metal6',
                     '(', -half,-half,') (',half,half,') + FIXED (',x,y,') N ;')
        line('END PINS\nNETS',len(nets),';')
        for name,terms in nets.items():
            line('-',name,*['( '+i+' '+p+' )' for i,p in terms],'+ USE SIGNAL ;')
        line('END NETS\nEND DESIGN')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('data',type=Path)
    parser.add_argument('directory',type=Path)
    parser.add_argument('--banks',type=int,default=4)
    parser.add_argument('--columns',type=int)
    parser.add_argument('--width-scale',type=float,default=1,help='widen core for channels')
    parser.add_argument('--input-group',type=int,default=0,
                        help='share non-clock RAM inputs within each group of N banks')
    parser.add_argument('--memory',type=int,nargs='+',default=[0],
                        help='cycle through RAM ranks by increasing area, starting at zero')
    parser.add_argument('--stages',type=int,default=1,help='registers per memory output')
    parser.add_argument('--period',type=float,default=1.25)
    parser.add_argument('--mask-delay',type=float,
                        help='add an output enable with this input delay as a fraction of the period')
    parser.add_argument('--inverted-select',action='store_true',
                        help='select and invert either of the two stages before the final register')
    parser.add_argument('--literal-indices',action='store_true',
                        help='use escaped literal brackets on internal read wires')
    parser.add_argument('--gated',action='store_true')
    parser.add_argument('--flip',action='store_true')
    generate(parser.parse_args())
