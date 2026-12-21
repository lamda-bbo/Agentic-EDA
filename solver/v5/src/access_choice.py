"""Choose among LEF-legal M1 via sites using nearby connected pins."""
from access import accesses


def directed(db, inst, nets, default):
    choices = {m: accesses(db, db.cells[m]) for m in default}
    pitch = db.grid[3, 'Y'][1]
    points = {}
    count = 0
    saving = 0
    for _, clk, pins in nets:
        if int(clk) or len(pins) < 2 or len(pins) > 34:
            continue
        coords = []
        for i, p in pins:
            if i == 'PIN' or inst[i][0] not in default:
                break
            m, x, y, o = inst[i]
            c = db.cells[m]
            dx, dy = points.get(i, default[m])[p]
            coords.append((x+(c.w-dx if o in ('FN','S') else dx),
                           y+(c.h-dy if o in ('FS','S') else dy)))
        if len(coords) < len(pins):
            continue
        for k,(i,p) in enumerate(pins):
            m, x, y, o = inst[i]
            legal = choices[m][p]
            if len(legal) == 1:
                continue
            c = db.cells[m]
            ap = points.get(i, default[m])
            ax, ay = coords[k]
            # Improve the shortest incident branch. This can save M2 turns on
            # nearby two-pin nets. Avoid sharing a vertical escape track.
            bx, by = min((pt for j,pt in enumerate(coords) if j != k),
                         key=lambda pt: abs(pt[0]-ax)+abs(pt[1]-ay))
            cost = abs(ax-bx)+abs(ay-by)
            best = cost
            choice = None
            for dx, dy in legal:
                if (dx,dy) == ap[p] or dy < pitch or dy > c.h-pitch:
                    continue
                if any(a == dx and q != p for q,(a,b) in ap.items()):
                    continue
                u = x+(c.w-dx if o in ('FN','S') else dx)
                v = y+(c.h-dy if o in ('FS','S') else dy)
                value = abs(u-bx)+abs(v-by)
                if value < best:
                    best = value
                    choice = dx,dy,u,v
            if choice:
                dx,dy,u,v = choice
                if i not in points:
                    points[i] = dict(ap)
                points[i][p] = dx,dy
                coords[k] = u,v
                count += 1
                saving += cost-best
    import sys
    print(f'Directed access moved {count} landings, local delta {saving/db.u:.2f} um', file=sys.stderr)
    return points
