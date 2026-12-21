def has_notch(rect,x,y,hx,hy,sp,strict=False):
    """Check clearances to same-pin fingers, ignoring space filled by the pin."""
    for _,a,b,e,f in rect:
        lx,rx=max(a,x-hx),min(e,x+hx)
        ly,ry=max(b,y-hy),min(f,y+hy)
        if (0<lx-rx<sp and ly<=ry) or (0<ly-ry<sp and lx<=rx):
            if strict:return True
            if ly==ry or lx==rx:continue
            holes=[(min(lx,rx),min(ly,ry),max(lx,rx),max(ly,ry))]
            for _,l,u,r,v in rect:
                remaining=[]
                for h,j,k,m in holes:
                    if l>=k or r<=h or u>=m or v<=j:
                        remaining.append((h,j,k,m))
                        continue
                    if h<l:remaining.append((h,j,l,m))
                    if r<k:remaining.append((r,j,k,m))
                    if j<u:remaining.append((h,j,k,u))
                    if v<m:remaining.append((h,v,k,m))
                holes=remaining
            if holes:return True
    return False


"""Enumerate design-rule-safe bottom-layer pin access on an NG45 site grid."""
def accesses(db,c):
    tech=db.tech
    x0,dx=db.grid[2,'X']
    x0=(x0-db.cfg.site_origin_x_dbu)%dx
    y0,dy=db.grid[3,'Y']
    y0=(y0-db.cfg.row_origin_y_dbu)%dy
    a,b,hx,hy=tech.vias['via1_4']['metal1']
    sp=tech.layers['metal1'].space
    ret={}
    for name,p in c.pins.items():
        if p.use in ('POWER','GROUND'):
            continue
        obstacles=c.obs+[r for q in c.pins.values() if q!=p for r in q.rect]
        def valid(x,y):
            if not any(a<=x<=e and b<=y<=f for z,a,b,e,f in p.rect):
                return False
            for _,a,b,e,f in obstacles:
                if a-sp-hx<x<e+sp+hx and b-sp-hy<y<f+sp+hy:
                    return False
            return True
        access=[(x,y) for x in range(x0,c.w,dx) for y in range(y0,c.h,dy) if valid(x,y)]
        clean=[pt for pt in access if not has_notch(p.rect,*pt,hx,hy,sp,strict=True)]
        if not clean:clean=[pt for pt in access if not has_notch(p.rect,*pt,hx,hy,sp)]
        if clean:access=clean
        # The router starts at a track intersection above each via.
        # With no legal landing, select another drive variant in synthesis.
        ret[name]=access
    return ret

if __name__=='__main__':
    import sys
    from pathlib import Path
    sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'src'))
    from design import Design
    db=Design(sys.argv[1])
    for m,c in db.cells.items():
        if c.block: continue
        a=accesses(db,c)
        if any(not pts or len(pts)>10 for pts in a.values()):
            print(m,[(p,len(pts)) for p,pts in a.items()], 'used', list(db.inst.values()).count(m))
