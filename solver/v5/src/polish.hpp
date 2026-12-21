    // Final hard-blockage pass. Rip up just one net. Every proposal
    // must route completely with all other signal shapes left in place.
    // Score actual parallel spans, not only the heuristic search cost.
    double merit(const Route &r,double coupled,double cuts)const{
        long span=0;
        for(auto [v,w]:r.edges){
            if(abs(v-w)!=1)continue;
            auto a=nodes[v],b=nodes[w];
            auto &g=layer[a.z];int stride=(a.z&1)?g.nx:g.ny;
            int length=b.distance(a.x,a.y);
            if(v>=g.start+stride&&state[v-stride].used&&state[w-stride].used)span+=length;
            if(v+stride<g.start+g.nx*g.ny&&state[v+stride].used&&state[w+stride].used)span+=length;
        }
        return r.length+coupled*span+cuts*r.vias.size();
    }
    void polish(int pass){
        expanded=0;
        polishing=true;hard=true;pressure=0;
        via_cost=int(u*setting("CUT_COST",1.35));
        double base=setting("COUPLING",.12);
        double slope=setting("SWITCH_COST",0);
        double cost=setting("VIA_LENGTH",1.)*u;
        mult=setting("WEIGHT",1.23);
        int quota=setting("QUOTA",10000);
        vector<int> queue;
        for(int i=0;i<int(nets.size());i++){
            auto &r=nets[i];
            if(r.clk||r.pins.size()<2)continue;
            // The bounding-box length is a lower bound. Avoid spending
            // time on almost-straight two-pin connections with few cuts.
            if(r.pins.size()==2&&r.length-r.hp<u/3&&r.vias.size()<=2)continue;
            queue.push_back(i);
        }
        stable_sort(queue.begin(),queue.end(),[&](int a,int b){
            return nets[a].length-nets[a].hp>nets[b].length-nets[b].hp;
        });
        improveBatch(queue,quota,pass,false,base,slope,cost);
        polishing=false;hard=false;
    }
    // Final coupling-aware cleanup on nets with little setup headroom.
    // Hold-sensitive nets are excluded when reading the timing metadata.
    void protect(int pass){
        vector<int> work;
        for(int i=0;i<int(nets.size());i++)if(priority[i]>0&&nets[i].pins.size()>=2&&!nets[i].clk)
            work.push_back(i);
        stable_sort(work.begin(),work.end(),[&](int a,int b){return priority[a]>priority[b];});
        expanded=0;
        polishing=true;hard=true;pressure=0;
        mult=setting("PROTECT_ASTAR",1.39);
        double factor=setting("AVOID",.64),cut=u*setting("PROTECT_CUT",1.35);
        via_cost=int(cut);
        int quota=setting("PROTECT_QUOTA",45000);
        improveBatch(work,quota,pass,true,.12,factor,cut);
        hard=false;polishing=false;
    }
