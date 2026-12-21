#pragma once
#include "trees.hpp"
#include "sta.hpp"

// Physical synthesis on the placed graph. Split noncritical loads away from
// the critical fanout and use actual pin slacks for the residual tree.
struct Optimize {
    Trees &tr;
    Circuit &d;
    STA sta;
    Optimize(Trees &tr,Library &lib):tr(tr),d(tr.d),sta(d,lib){sta.ideal=true;}
    void weights(double amount){
        sta.analyze(0);
        double wns=sta.ends.empty()?0:sta.ends.front().slack;
        int cnt=0;
        for(int j:sta.order){
            auto &n=d.nets[j];
            if(n.clk)continue;
            auto &m=sta.t[j];
            double crit=clamp((.14-m.slack)/max(.48,.14-wns),0.,1.);
            double scale=1./sqrt(max(1,d.cells[n.pins[0].i].m->drive));
            n.weight=1+amount*crit*crit*scale;
            cnt+=n.weight>2;
        }
        cerr<<"Strong timing weights "<<cnt<<"\n";
    }
    void isolate(){
        sta.analyze(-1);
        int created=0;
        double threshold=setting("SPLIT",.16);
        for(int j:sta.order){
            auto &n=d.nets[j];auto &m=sta.t[j];
            if(n.clk||m.slack>threshold||m.cap<18||n.pins.size()<2)continue;
            auto src=n.pins.front();Cell &c=d.cells[src.i];
            if(c.io||c.m->block)continue;
            bool buf=c.m==d.buf[c.m->drive];
            double slow=max(m.late[0].s,m.late[1].s);
            if(buf&&m.cap<210)continue;
            Pt p=d.pos(src);
            vector<Term> local{src},far;
            for(int k=1;k<int(n.pins.size());k++){
                auto t=n.pins[k];
                double dist=(d.pos(t)-p).len();
                double gap=sta.pinSlack[t.i][t.p]-m.slack;
                if(dist>90&&gap>.13)far.push_back(t);
                else if(dist>35&&gap>.20&&slow>.073)far.push_back(t);
                else local.push_back(t);
            }
            if(far.empty()||local.size()==1){
                if(buf||m.cap<62||slow<.19)continue;
                if(m.cap<115&&!c.m->seq&&tr.size(src.i,2)!=c.m)continue;
                far.assign(n.pins.begin()+1,n.pins.end());
                local.resize(1);
            }
            Pt delta=tr.median(far)-p;
            double dist=local.size()==1?15.:26.;
            Pt loc=p+delta*min(.68,dist/max(1.,delta.len()));
            int drive=m.cap>145?8:m.cap>55?4:2;
            auto leaf=tr.buffer(far,drive,loc);
            local.push_back(leaf);d.nets[j].pins=move(local);created++;
        }
        tr.rename();d.link();cerr<<"Isolated "<<created<<" groups\n";
    }
    void resize(double margin,double target,int rounds){
        for(int k=0;k<rounds;k++){
            sta.analyze(0);int cnt=0;
            for(int j:sta.order){
                auto &n=d.nets[j];auto &m=sta.t[j];
                if(n.clk||m.slack>=margin||n.pins.size()<2)continue;
                auto src=n.pins[0];Cell &c=d.cells[src.i];
                if(c.io||c.m->block||c.m->seq)continue;
                double slow=max(m.late[0].s,m.late[1].s);
                double crit=clamp((margin-m.slack)/.52,0.,1.);
                double bound=target/(.36+.64*crit);
                if(slow<bound||m.cap<4.)continue;
                Master *next=tr.size(src.i,2*c.m->drive);
                if(next==c.m&&c.m->drive==1&&slow>2*bound)next=tr.size(src.i,4);
                if(next==c.m||next->drive>8)continue;
                tr.change(src.i,next);cnt++;
            }
            cerr<<"Resized "<<cnt<<" gates area "<<d.area()<<"\n";
            if(!cnt)break;
        }
    }
    // After relaxation, break any remaining critical branches that connect
    // a short local path and a distant, less urgent set of loads.
    void branch(){
        sta.analyze(-1);
        int count=0;
        for(int j:sta.order){
            auto &n=d.nets[j];auto &m=sta.t[j];
            if(n.clk||m.slack>setting("URGENT",-.22)||m.cap<13||n.pins.size()<3)continue;
            auto src=n.pins.front();Cell &c=d.cells[src.i];
            if(c.io||c.m->block||c.m==d.buf[c.m->drive])continue;
            Pt p=d.pos(src);
            vector<Term> local{src},far;
            Box box;box.add(p);
            double cap=0;
            for(int k=1;k<int(n.pins.size());k++){
                auto t=n.pins[k];
                double gap=sta.pinSlack[t.i][t.p]-m.slack;
                if(gap>setting("OFFLOAD",.14))far.push_back(t);
                else {local.push_back(t);cap+=d.port(t).cap;box.add(d.pos(t));}
            }
            double saved=m.cap-cap-box.hp()*.175;
            if(local.size()==1||far.empty()||saved<setting("BENEFIT",10))continue;
            Pt delta=tr.median(far)-p;
            Pt loc=p+delta*min(.75,4./max(1.,delta.len()));
            auto leaf=tr.buffer(far,saved>95?4:2,loc);
            local.push_back(leaf);d.nets[j].pins=move(local);count++;
        }
        tr.rename();d.link();cerr<<"Late split "<<count<<" branches\n";
    }
    void improve(){
        isolate();
        resize(setting("MARGIN",.10),setting("SLEW",.088),2);
        weights(setting("TIMING",4.));
    }
};
