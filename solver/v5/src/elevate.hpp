// Replace a long two-terminal run on resistive layers by a route with
// shorter lower-level segments. Demand hard legality and keep the length
// and cut count close to the original solution.
double resistanceCost(const Route &r,double emphasis){
    double weighted=merit(r,.72,1.6*u);
    for(auto [v,w]:r.edges){
        auto p=nodes[v],q=nodes[w];
        if(p.z!=q.z)continue;
        double factor=p.z<4?1.7:p.z<7?1.:p.z==10?.45:0.;
        weighted+=emphasis*p.distance(q.x,q.y)*factor;
    }
    return weighted;
}
void elevate(int pass){
    int tried=0,kept=0;
    expanded=0;polishing=hard=true;pressure=0;
    via_cost=int(1.45*u);mult=1.42;
    boost=setting("ELEVATE_COST",.89);
    proximity=int(256*.72);
    long initial=total,cuts=via_count;
    for(int i:fastLines){
        if(expired())break;
        auto &r=nets[i];
        if(r.pins.size()!=2||r.clk)continue;
        tried++;
        stamp(r,-1);
        Route alt;alt.name=r.name;alt.hp=r.hp;alt.pins=r.pins;
        if(route(alt,120000,pass%2)){
            bool ok=!conflict(alt,false);
            stamp(alt,-1);
            if(ok&&alt.length<=r.length*1.02+u&&alt.vias.size()<=r.vias.size()+12&&
               resistanceCost(alt,boost)+5*u<resistanceCost(r,boost)){
                r=move(alt);kept++;
            }
        }
        stamp(r,1);
    }
    boost=0;polishing=hard=false;
    cerr<<"Elevated "<<kept<<"/"<<tried<<" t="<<seconds()<<" expanded="<<expanded
        <<" length delta "<<double(total-initial)/u<<" cuts "<<via_count-cuts
        <<" wl="<<total/u<<" via="<<via_count<<endl;
}
