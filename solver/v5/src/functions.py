"""Map small Liberty functions to truth tables in LEF signal-input order."""
import ast
import re


def truth_table(expression,names):
    rows=1<<len(names)
    full=(1<<rows)-1
    values={name:sum(1<<k for k in range(rows) if k>>i&1) for i,name in enumerate(names)}
    def mask(t):
        if isinstance(t,ast.Constant) and t.value in (0,1):return full*t.value
        if isinstance(t,ast.Name):return values[t.id]
        if isinstance(t,ast.UnaryOp) and isinstance(t.op,ast.Invert):return full^mask(t.operand)
        if isinstance(t,ast.BinOp):
            a,b=mask(t.left),mask(t.right)
            if isinstance(t.op,ast.BitAnd):return a&b
            if isinstance(t.op,ast.BitOr):return a|b
            if isinstance(t.op,ast.BitXor):return a^b
        raise ValueError(expression)
    return mask(ast.parse(expression.replace('!','~'),mode='eval').body)


def tables(d,path):
    from liberty import groups,attr
    with path.open('w') as f, path.with_name('multi').open('w') as multi:
        for p in sorted((d.root/'lib').glob('*.lib')):
            for name,cell in groups(p.read_text(),'cell'):
                if name not in d.cells or re.search(r'\b(ff|latch|memory)\s*\(|clock_gating_integrated_cell|three_state\s*:',cell):
                    continue
                m=d.cells[name]
                pins=[v for v in m.pins.values() if v.use not in ('POWER','GROUND')]
                names=[q.name for q in pins if q.direction=='INPUT']
                outputs=[q.name for q in pins if q.direction=='OUTPUT']
                if not outputs or len(names)>6:continue
                found = {}
                for pin,body in groups(cell,'pin'):
                    if pin in outputs:
                        expr=attr(body,'function')
                        if not expr:continue
                        try:
                            bits=truth_table(expr,names)
                        except (SyntaxError,KeyError,ValueError):continue
                        found[pin] = bits
                if len(found) != len(outputs):
                    continue
                if len(outputs) == 1:
                    print(name, found[outputs[0]], file=f)
                else:
                    for pin in outputs:
                        print(name, pin, found[pin], file=multi)
