// Run after sizing and hold insertion, while there is still a legal site
// map. Ignore fixed clock endpoints and nearly full drivers. Validate the
// whole batch because multiple pin shifts can affect the same load or path.
inline void finishTrees(Trees &opt,Legal &l,Library &models,int passes){
    auto &d=l.d;
    LateSizing sizing(opt,l,models);
    auto limits=sizing.readLimits();
    if(limits.empty())return;
    auto &sta=sizing.sta;
    sta.analyze(-1);
    TimingGuard guard;
    guard.record(sta,min(.465,.20*d.period),.114,.004,.004);
    Exchange sweep(l,models,min(.415,.18*d.period),.145);
    for(int i:d.logic)if(d.cells[i].m->seq)sweep.movable[i]=false;
    vector<pair<int,double>> ceiling;
    double reserve=setting("FINAL_LIMIT",.93);
    for(int j:sta.order){
        auto &n=d.nets[j];
        if(n.pins.size()<2||n.clk)continue;
        auto p=n.pins.front();
        auto &c=d.cells[p.i];
        if(c.io)continue;
        auto it=limits.find({c.m->name,c.m->ports[p.p].name});
        if(it==limits.end()||it->second.cap<=0)continue;
        double cap=it->second.cap;
        ceiling.emplace_back(j,max(cap,sta.t[j].cap));
        if(sta.t[j].cap>reserve*cap)
            for(auto pin:n.pins)sweep.movable[pin.i]=false;
    }
    auto x=l.x,y=l.y;
    vector<int> flip(d.cells.size());
    for(int i:d.logic)flip[i]=d.cells[i].flip;
    // Most batches pass the first check. If a marginal driver exceeded
    // its limit, repeat once in the same order with those pins fixed.
    auto rng=d.rng;
    for(int attempt=0;attempt<2;attempt++){
        d.rng=rng;
        sweep.refineTrees(passes,true);
        sta.analyze(-1);
        int bad=0;
        for(auto [j,lim]:ceiling)if(sta.t[j].cap>lim+1.e-8){
            bad++;
            for(auto pin:d.nets[j].pins)sweep.movable[pin.i]=false;
        }
        bool safe=guard.accepts(sta);
        cerr<<"Final trees timing "<<safe<<" excess loads "<<bad<<endl;
        if(!bad&&safe)return;
        for(int i:d.logic)fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
        for(int i:d.logic)l.assign(i,x[i],y[i],flip[i]);
        cerr<<"Rolled back final movement"<<endl;
        d.report("refined");
        if(!safe)return;
    }
}
