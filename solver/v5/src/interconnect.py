"""Routing RC in kOhm and fF, with wire parameters per micron."""
import re


def read_rc(root):
    wire = {int(z): (float(r), float(c)) for z, r, c in re.findall(
        r'set_layer_rc\s+-layer\s+metal(\d+)\s+-resistance\s+(\S+)\s+-capacitance\s+(\S+)',
        (root / 'setRC.tcl').read_text())}
    cut = {}
    for path in sorted((root / 'lef').glob('*.lef')):
        for z, layer in re.findall(r'^LAYER via(\d+)[ \t]*\n(.*?)^END via\1\b',
                                   path.read_text(), re.M | re.S):
            r = re.search(r'RESISTANCE\s+([\d.]+)',layer)
            if r:
                cut[int(z)] = float(r[1])*.001
    return wire, cut


def emit_rc(root, records, stream):
    if not records:
        return
    wire, cut = read_rc(root)
    if not all(z in wire and z-1 in cut for z in range(2,11)):
        return
    print(len(records), file=stream)
    for z in range(2,11):
        print(*wire[z],cut[z-1],file=stream)
    for row in records:
        print(row,file=stream)


def write_model(db, path):
    """Serialize platform data for the compiled post-route RC checker."""
    from liberty import read_models
    from os import getenv
    models = read_models(db)
    wire, cut = read_rc(db.root)
    with open(path, 'w') as out:
        def line(*items):
            print(*items, file=out)
        line(db.u, float(getenv('NEIGHBOR', '.045')), .18)
        for z in range(1, 11):
            line(*wire.get(z, (0, 0)), cut.get(z, 0),
                 *(db.grid.get((z, axis), (0, 0))[1] for axis in 'XY'))
        line(len(db.ports))
        for name, p in db.ports.items():
            line(name, p.layer, p.x, p.y)
        line(len(db.cells))
        for name, c in db.cells.items():
            signals = [p for p in c.pins.values() if p.use not in ('POWER', 'GROUND')]
            line(name, c.w, c.h, int(c.block), len(signals))
            for p in signals:
                model = models.get(name, {}).get(p.name.split('[')[0], {})
                line(p.name, model.get('cap', 1.), len(p.rect))
                for box in p.rect:
                    line(*box)
