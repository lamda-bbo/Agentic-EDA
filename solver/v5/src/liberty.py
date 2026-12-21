"""Read Liberty groups without binding to a particular cell catalog."""
import re

def groups(body,group):
    for m in re.finditer(r'\b(?:'+group+r')\s*\(\s*"?([^"\s)]*)"?\s*\)\s*\{',body):
        level=1
        for b in re.compile(r'[{}]').finditer(body,m.end()):
            level += 1 if b[0]=='{' else -1
            if not level:
                yield m[1],body[m.end():b.start()]
                break

def attr(s,key,default=''):
    m=re.search(r'\b'+key+r'\s*:\s*"?([^";]+)',s)
    return m[1].strip() if m else default

def read_models(db):
    models={}
    for path in sorted((db.root/'lib').glob('*.lib')):
        text=path.read_text()
        default_transition=attr(text,'default_max_transition','0')
        for m,body in groups(text,'cell'):
            info=models[m]={'seq':bool(re.search(r'\b(ff|latch|memory)\s*\(|clock_gating_integrated_cell',body))}
            funcs=[]
            for p,pb in groups(body,'pin|bus'):
                info[p]=dict(cap=float(attr(pb,'capacitance','1')),clk=attr(pb,'clock')=='true' or
                             attr(pb,'clock_gate_clock_pin')=='true',
                             gated=attr(pb,'clock_gate_out_pin')=='true')
                if attr(pb,'direction')=='output':
                    funcs.append(attr(pb,'function'))
                    info[p]['limit']=float(attr(pb,'max_capacitance','0'))
                    info[p]['transition']=float(attr(pb,'max_transition',default_transition))
            if len(funcs)==1 and funcs[0]:
                info['func']=''.join(funcs[0].split()).strip('()') or '-'
    return models

def read_lut(body,key):
    for template,t in groups(body,key):
        def numbers(field):
            m=re.search(field+r'\s*\((.*?)\)',t,re.S)
            return re.findall(r'[-+]?\d*\.?\d+(?:[Ee][-+]?\d+)?',m[1]) if m else []
        a=numbers('index_1') or ['0']
        b=numbers('index_2') or ['0']
        values=numbers('values')
        if len(values)==len(a)*len(b):
            return [len(a),len(b),*a,*b,*values]
    return [0,0]


def timing_tables(db,file,controls):
    """Normalize NLDM tables. Keep asynchronous checks for the final timing pass."""
    used = set(db.inst.values())
    for path in sorted((db.root/'lib').glob('*.lib')):
        for m,cell in groups(path.read_text(),'cell'):
            if m not in db.cells:continue
            for p,pin in groups(cell,'pin|bus'):
                for _,arc in groups(pin,'timing'):
                    typ=attr(arc,'timing_type','combinational')
                    rel=attr(arc,'related_pin')
                    sense=attr(arc,'timing_sense')
                    if not rel:continue
                    dest = file
                    if typ in ('removal_rising', 'recovery_rising') and m in used:
                        dest = controls
                        typ = 'hold_removal' if typ == 'removal_rising' else 'setup_recovery'
                        keys=['rise_constraint','fall_constraint']
                    elif typ.startswith(('setup','hold')):
                        keys=['rise_constraint','fall_constraint']
                    elif typ in ('combinational','rising_edge','falling_edge'):
                        keys=['cell_rise','cell_fall','rise_transition','fall_transition']
                    else:continue
                    print(m,p,rel,typ,sense or 'non_unate',file=dest)
                    for key in keys: print(*read_lut(arc,key),file=dest)
