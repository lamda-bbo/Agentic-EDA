// Inside Delay. Compensate residual setup errors after legal placement.
// Only small positive clock delays are allowed. Check the slack of the
// register's own fanout and leave room for early repair on side inputs.
void capture(Legal &l,double goal,int budget){
    if(!slow||step<=0||!budget)return;
    sta.ioFraction=setting("LAG_LATENCY",.32);
    sta.analyze(-1);
    if(sta.ends.empty()){sta.ioFraction=0;return;}
    double launchLimit=goal-setting("LAG_OUT",0);
    double wns=sta.ends.front().slack;
    double floor=setting("LAG_HOLD",.086);
    double protect=min(.14,wns+setting("PATCH_SLACK",.23));
    vector<double> available(d.cells.size(),setting("LAG_RESIDUAL",.105));
    for(auto e:sta.shorts){
        if(e.slack>floor+setting("LAG_RESIDUAL",.105))break;
        if(d.cells[e.i].io||d.cells[e.i].m->block)continue;
        int x=e.j*2+e.p;
        Term t=target(e);
        double room=0;
        bool feedback=false;
        while(x>=0&&t.i>=0){
            int i=d.nets[x/2].pins[0].i;
            auto &c=d.cells[i];
            room=max(room,.66*(sta.pinSlack[t.i][t.p]-protect-.055));
            if(c.io||c.m->seq){feedback=i==e.i;break;}
            x=sta.t[x/2].early[x%2].prev;
            if(x<0)break;
            int k=find(c.nets.begin(),c.nets.end(),x/2)-c.nets.begin();
            if(k==int(c.nets.size()))break;
            t={i,k};
        }
        if(!feedback)available[e.i]=min(available[e.i],e.slack-floor+room);
    }
    int count=0,first=tr.next;
    set<int> seen;
    for(auto e:sta.ends){
        if(count>=budget||e.slack>goal-.012)break;
        int i=e.i;
        if(!seen.insert(i).second||d.cells[i].io||d.cells[i].m->block)continue;
        auto &c=d.cells[i];int clk=-1;
        double cap=available[i];
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];if(j<0)continue;
            if(c.m->ports[p].out)cap=min(cap,sta.t[j].slack-launchLimit-.018);
            else if(d.nets[j].clk&&c.m->ports[p].clk){
                if(clk>=0){clk=-1;break;}
                clk=p;
            }
        }
        if(clk<0||cap<step*1.2)continue;
        int num=min({4,int(cap/(step*1.16)),int(round((goal-e.slack)/(step*1.21)))});
        if(num<1)continue;
        int j=c.nets[clk];Term pin{i,clk},in=pin;
        Pt p=d.pos(pin);
        for(int k=0;k<num;k++){
            int id=d.cells.size();
            auto [a,b]=l.vacancy(id,slow,p,setting("LAG_RADIUS",7.));
            if(a<0)break;
            in=chain({in},1,p,true);l.assign(id,a,b,0);p=d.pos(in);
        }
        if(in.i==i)continue;
        for(auto &s:d.nets[j].pins)if(s.i==i&&s.p==clk){s=in;break;}
        count++;
    }
    d.link();sta.analyze(-1);
    cerr<<"Capture adjustment "<<count<<" sinks "<<tr.next-first<<" buffers setup "<<wns
        <<" -> "<<sta.ends.front().slack<<" hold "<<sta.shorts.front().slack<<endl;
    sta.ioFraction=0;
}
