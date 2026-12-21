// Banked asynchronous controls can have thousands of removal checks
// sharing just a few input branches. Repair near those branch inputs
// after placement. Check recovery and all other margins on the same
// primary input. All target positions must be legal before committing.
void controls(Legal &l,double target){
    if(!slow||step<=0||target<=0)return;
    STA timing(d,sta.models);
    timing.analyze(-1);
    map<int,double> roots;
    for(auto e:timing.shorts){
        if(e.slack>=target)break;
        auto &c=d.cells[e.i];
        auto &arcs=timing.models.hold[c.m][e.pin];
        if(none_of(arcs.begin(),arcs.end(),[&](auto &a){
            return a.control&&!a.delay[e.p].t.empty();
        }))continue;
        int s=2*e.j+e.p;
        while(s>=0){
            int j=s/2;
            auto &n=d.nets[j];
            if(n.clk||n.pins.empty())break;
            auto &driver=d.cells[n.pins[0].i];
            if(driver.io){
                roots.emplace(j,e.slack);
                break;
            }
            if(driver.m->seq)break;
            s=timing.t[j].early[s%2].prev;
        }
    }
    if(roots.empty())return;
    TimingGuard guard;
    guard.record(timing,min(.58,.23*d.period),.095,.002,.002);
    int start=d.cells.size(),first=d.nets.size(),serial=tr.next;
    vector<tuple<int,int,Term>> undo;
    for(auto [j,hold]:roots){
        double available=timing.t[j].slack-min(.72,.28*d.period);
        int count=min({42,int(ceil((target-hold)/step)),int(floor(available/(1.55*step)))});
        int fan=int(d.nets[j].pins.size())-1;
        if(count<1||fan>32||count*fan+int(d.cells.size())-start>1200)continue;
        for(int k=1;k<=fan;k++){
            auto pin=d.nets[j].pins[k];
            if(d.cells[pin.i].io||timing.pinSlack[pin.i][pin.p]<.38)continue;
            Pt p=d.pos(pin);
            Term t=pin;
            for(int n=0;n<count;n++){
                int i=d.cells.size();
                auto [a,b]=l.vacancy(i,slow,p,12.);
                if(a<0)break;
                t=chain({t},1,p,false);
                l.assign(i,a,b,0);
                p=d.pos(t);
            }
            if(t.i!=pin.i){
                undo.emplace_back(j,k,pin);
                d.nets[j].pins[k]=t;
            }
        }
    }
    if(undo.empty())return;
    d.link();
    timing.analyze(-1);
    if(!guard.accepts(timing)){
        for(int i=start;i<int(d.cells.size());i++)fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
        for(auto [j,k,t]:undo)d.nets[j].pins[k]=t;
        d.cells.resize(start);d.nets.resize(first);
        d.logic.resize(d.logic.size()-(tr.next-serial));
        tr.next=serial;
        d.link();
        cerr<<"Rejected control delay on timing regression"<<endl;
        return;
    }
    cerr<<"Control delay "<<d.cells.size()-start<<" pads on "<<undo.size()<<" branches"<<endl;
    for(auto [j,old]:roots)cerr<<"Removal root "<<d.nets[j].name<<" hold "<<old<<" -> "
        <<timing.t[j].hslack<<" setup "<<timing.t[j].slack<<endl;
}
