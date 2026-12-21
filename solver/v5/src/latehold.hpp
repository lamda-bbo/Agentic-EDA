// Included by Delay. Legalization can shorten one of many competing
// early paths. Revisit the limiting pin using the actual clock sites.
// In a deep cone only a side input may have enough setup headroom.
void localHold(Legal &l,double floor,int rounds){
    if(!slow||step<=0||floor<=0)return;
    int accepted=0,attempted=0;
    set<pair<int,int>> rejected;
    sta.analyze(-1);
    if(sta.shorts.empty()||sta.ends.empty())return;
    double initial=sta.shorts.front().slack,wns=sta.ends.front().slack;
    double protect=min(.14,wns+setting("PATCH_SLACK",.23));
    int breadth=48;
    for(int r=0;r<rounds;r++){
        TimingGuard guard;
        guard.record(sta,protect,floor+.006,.005,.003);
        map<pair<int,int>,int> changes;
        for(auto e:sta.shorts){
            if(e.slack>=floor||int(changes.size())>=breadth)break;
            if(d.cells[e.i].io)continue;
            int need=max(1,int(ceil((floor+.006-e.slack)/step)));
            Term t=target(e);
            pair<int,int> best{-1,-1};
            int amount=0,q=2*e.j+e.p;
            double merit=0;
            for(int depth=0;depth<60&&q>=0&&t.i>=0;depth++){
                int j=q/2;
                auto &n=d.nets[j];
                if(n.clk||d.port(t).clk)break;
                auto pin=make_pair(t.i,t.p);
                if(changes.count(pin)){best={-1,-1};break;}
                auto src=n.pins[0];
                auto &c=d.cells[src.i];
                double room=sta.pinSlack[t.i][t.p]-protect-.014;
                if(room>step*1.3&&!rejected.count(pin)){
                    int count=min({int(room/(step*1.3)),need,8});
                    double score=count-.009*depth+(n.pins.size()==2?.38:0)+.1*min(.25,room);
                    if(score>merit)best=pin,merit=score,amount=count;
                    if(count==need&&n.pins.size()==2)break;
                }
                if(c.io||c.m->seq)break;
                q=sta.t[j].early[q%2].prev;
                if(q<0)break;
                int pinIndex=find(c.nets.begin(),c.nets.end(),q/2)-c.nets.begin();
                if(pinIndex==int(c.nets.size()))break;
                t={src.i,pinIndex};
            }
            if(best.first>=0)changes[best]=max(changes[best],amount);
        }
        if(changes.empty())break;
        int start=d.cells.size(),first=d.nets.size(),serial=tr.next;
        vector<tuple<int,int,Term>> undo;
        for(auto [key,count]:changes){
            auto [i,p]=key;
            int j=d.cells[i].nets[p];
            Term pin{i,p},t=pin;
            Pt site=d.pos(t);
            for(int k=0;k<count;k++){
                int id=d.cells.size();
                auto [a,b]=l.vacancy(id,slow,site,setting("PATCH_RADIUS",17));
                if(a<0)break;
                t=chain({t},1,site,false);
                l.assign(id,a,b,0);
                site=d.pos(t);
            }
            if(t.i==i){rejected.insert(key);continue;}
            auto &pins=d.nets[j].pins;
            for(int k=1;k<int(pins.size());k++)if(pins[k].i==i&&pins[k].p==p){
                undo.emplace_back(j,k,pin);
                pins[k]=t;break;
            }
        }
        if(undo.empty())break;
        attempted+=undo.size();
        d.link();sta.analyze(-1);
        if(guard.accepts(sta)&&sta.ends.front().slack>=wns-.004){
            accepted+=tr.next-serial;
            continue;
        }
        for(int i=start;i<int(d.cells.size());i++)fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
        for(auto [j,k,t]:undo)d.nets[j].pins[k]=t;
        d.cells.resize(start);d.nets.resize(first);
        d.logic.resize(d.logic.size()-(tr.next-serial));
        tr.next=serial;d.link();sta.analyze(-1);
        if(undo.size()==1){
            auto [j,k,t]=undo.front();
            rejected.emplace(t.i,t.p);
        }
        breadth=max(1,int(undo.size()/2));
    }
    cerr<<"Late hold "<<accepted<<" cells over "<<attempted<<" pin trials "
        <<initial<<" -> "<<sta.shorts.front().slack<<" setup "<<wns<<" -> "<<sta.ends.front().slack<<endl;
}
