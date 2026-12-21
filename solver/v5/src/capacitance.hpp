// One bounded correction after load splitting. Newly inserted buffers
// can uncover excess input load one gate earlier or leave a wide source
// driving just the buffer pin. Pick a legal strength in a single step.
void balance(double allowance,double target,double margin){
    auto limits=readLimits();
    if(limits.empty()||allowance<=0)return;
    sta.ioFraction=setting("BALANCE_IO",sta.ioFraction);
    sta.analyze(-1);
    double area=d.area(),room=0;
    for(int i:d.logic)room+=allowance*d.cells[i].m->area();
    for(int j:sta.order){
        auto &n=d.nets[j];auto &t=sta.t[j];
        if(n.clk||n.pins.size()<2)continue;
        auto pin=n.pins.front();int i=pin.i;
        auto &c=d.cells[i];
        if(c.io||c.m->seq||c.m->block)continue;
        auto old=c.m;
        if(count_if(old->ports.begin(),old->ports.end(),[](auto &p){return p.out;})!=1)continue;
        auto limit=[&](Master *m){
            auto it=limits.find({m->name,old->ports[pin.p].name});
            return it==limits.end()?0.:it->second.cap;
        };
        double cap=limit(old);
        if(cap<=0)continue;
        bool high=t.cap>cap*target;
        if(high){
            auto next=tr.stronger(i);
            if(next==old||limit(next)<=cap)continue;
            double gain=t.cap/cap-max(target,t.cap/limit(next));
            proposals.push_back({i,next,gain/(.35+max(0.,next->area()-old->area()))});
        }else if(margin>0&&old->drive>1&&t.slack>margin&&t.hslack>.20&&t.len<175){
            auto next=tr.size(i,old->drive/2);
            if(next==old||next->area()>=old->area()||t.cap>.72*limit(next))continue;
            auto save=t;preview(i,next,j);
            bool ok=true;
            for(int p:{0,1}){
                if(t.late[p].s>.105||save.setup[p]<margin+t.late[p].a-save.late[p].a+.6*t.late[p].s)ok=false;
            }
            tr.change(i,old);t=save;
            if(ok)proposals.push_back({i,next,-1.});
        }
    }
    if(proposals.empty())return;
    stable_sort(proposals.begin(),proposals.end(),[](auto &a,auto &b){return a.risk>b.risk;});
    int k=0,smaller=0;
    for(auto p:proposals){
        double cost=p.m->area()-d.cells[p.i].m->area();
        if(cost>room)continue;
        room-=max(0.,cost);
        smaller+=cost<0;
        proposals[k++]=p;
    }
    proposals.resize(k);
    guard.record(sta,setting("BALANCE_GUARD",min(.47,.2*d.period)),.112,.002,.002);
    budget=10;accepted=0;
    double radius=setting("BALANCE_RADIUS",8.);
    prune(4,radius);
    attempt(0,int(proposals.size()),radius);
    cerr<<"Load balance "<<accepted<<"/"<<k<<" offered "<<smaller<<" smaller area delta "<<d.area()-area<<endl;
}
