// Initial placement of logic combining signals from a bank. Propagate
// the locations through combinational cones with two or more data
// inputs in the same channel. Pull on the pins during coarse spreading,
// then allow refinement with the standard wirelength forces.
struct LocalPoint {int i;Pt goal;double force;};
vector<LocalPoint> localPoints(){
    vector<LocalPoint> plan;
    vector<int> depth(d.cells.size());
    vector<Pt> pos(d.cells.size());
    int hops=setting("FACE_STAGES",3);
    for(int pass=1;pass<=hops;pass++){
        for(int i:d.logic){
            auto &c=d.cells[i];
            if(depth[i]||c.m->seq)continue;
            Box b;int count=0;
            for(int p=0;p<int(c.nets.size());p++){
                int j=c.nets[p];
                if(j<0||c.m->ports[p].out||d.nets[j].clk)continue;
                auto &net=d.nets[j];
                if(net.pins.size()>13)continue;
                auto t=net.pins[0];auto &src=d.cells[t.i];
                if(src.m->block){
                    auto r=d.pos(t);
                    double extra=d.halo+setting("FACE_MARGIN",10.);
                    r.x+=src.offset(t.p).x>0?extra:-extra;
                    b.add(r);count++;
                }else if(depth[t.i]&&depth[t.i]<pass){
                    b.add(pos[t.i]);count++;
                }
            }
            if(count<(pass==1?setting("FACE_MIN",2):2))continue;
            if(b.w()>setting("FACE_REACH",85))continue;
            depth[i]=pass;
            pos[i]=d.core.clip(b.center());
            plan.push_back({i,pos[i],min(count,3)/sqrt(pass)});
        }
    }
    cerr<<"Memory face targets "<<plan.size()<<endl;
    return plan;
}
