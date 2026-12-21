#pragma once
#include "optimize.hpp"

// Long, high-slew nets have a wide error band before actual route extraction.
// Add headroom proportional to output transition. Use a short source stub
// for registers so distant loads cannot dominate their clock-to-Q.
inline void shield(Trees &tr,Library &lib){
    auto &d=tr.d;
    STA sta(d,lib);sta.ideal=true;sta.skew.assign(d.cells.size(),.205);
    sta.analyze(-1);
    int buffers=0,growth=0;
    double limit=setting("EDGE",.19),margin=setting("EXTRA",.21);
    // Screen the logic cone behind a fixed output. A long internal
    // connection can also be highly coupled to neighboring bus signals.
    vector<int> depth(d.nets.size(),1000);
    for(auto it=sta.order.rbegin();it!=sta.order.rend();it++){
        int j=*it;auto &n=d.nets[j];if(n.clk)continue;
        auto src=n.pins[0];auto &c=d.cells[src.i];
        for(auto t:n.pins)if(d.cells[t.i].io)depth[j]=0;
        if(c.io||c.m->seq)continue;
        for(auto &arc:lib.arcs[c.m][src.p]){
            int v=c.nets[arc.input];if(v>=0)depth[v]=min(depth[v],depth[j]+1);
        }
    }
    double before=d.area();
    for(int j:sta.order){
        auto &t=sta.t[j];auto &n=d.nets[j];
        if(n.clk||n.pins.size()<2||t.cap<10)continue;
        auto src=n.pins[0];auto &c=d.cells[src.i];
        if(c.io||c.m->block)continue;
        double s=max(t.late[0].s,t.late[1].s);
        if(c.m->seq){
            if(t.slack>margin+.16||s<setting("REG_SLEW",.13)||t.cap<26)continue;
        }else{
            bool port=any_of(n.pins.begin()+1,n.pins.end(),[&](Term t){return d.cells[t.i].io;});
            double bound=port?setting("PORT_SLEW",.17):limit;
            double budget=port?setting("PORT_LIMIT",.55):margin;
            if(0<depth[j]&&depth[j]<=setting("DEPTH",3)&&c.m->drive==1&&t.len>setting("SPAN",240)){
                bound=min(bound,setting("INNER",.085));budget=max(budget,setting("ALLOW",.42));
            }
            if(s<bound||t.slack>budget+.75*(s-bound))continue;
            int target=min(8,2*c.m->drive);
            Master *m=tr.size(src.i,target);
            if(m->drive>c.m->drive){
                tr.change(src.i,m);growth++;continue;
            }
            if(c.m->drive>=4||s<.22||t.cap<40)continue;
        }
        vector<Term> loads(n.pins.begin()+1,n.pins.end());
        Pt delta=tr.median(loads)-d.pos(src);
        auto pin=tr.buffer(loads,t.cap>85?8:t.cap>36?4:2,
            d.pos(src)+delta*min(.35,7./max(1.,delta.len())));
        d.nets[j].pins={src,pin};buffers++;
    }
    tr.rename();d.link();
    cerr<<"Slew guard "<<growth<<" stronger, "<<buffers<<" new buffers, area "<<d.area()-before<<endl;
}

// Recheck high fanout after pin tuning. Fast upstream transitions guard
// against correlated noise on paths with several long nets in sequence.
inline void reinforce(Trees &tr,Library &lib){
    auto &d=tr.d;STA sta(d,lib);
    sta.ideal=true;sta.skew.assign(d.cells.size(),.205);
    sta.analyze(-1);
    double before=d.area();
    int count=0;
    for(int j:sta.order){
        auto &t=sta.t[j];auto &n=d.nets[j];
        if(n.clk||n.pins.size()<2||t.slack>setting("BUS_MARGIN",.22)||t.cap<12)continue;
        auto out=n.pins[0];auto &c=d.cells[out.i];
        if(c.io||c.m->seq||c.m->block||c.m->drive>=4)continue;
        bool rep=c.m->ports.size()==2;
        if(!rep&&n.pins.size()<3)continue;
        double bound=setting("BUS_SLEW",.078)*(rep?1:1.14);
        if(max(t.late[0].s,t.late[1].s)<bound)continue;
        auto m=tr.size(out.i,rep&&t.cap>42&&setting("STRONG",1)?4:c.m->drive*2);
        if(c.m!=m){tr.change(out.i,m);count++;}
    }
    cerr<<"Reinforced "<<count<<" branches, area delta "<<d.area()-before<<endl;
}

// Large compound output gates load every upstream branch, including
// shared controls. Isolate the external wire with a small repeater and
// lower the logic input capacitances when that pair fits the area budget.
inline void boundaryLoad(Trees &tr,Library &lib){
    auto &d=tr.d;STA sta(d,lib);
    sta.ideal=true;sta.skew.assign(d.cells.size(),.205);sta.analyze(-1);
    int n=0;
    double before=d.area();
    for(int j:sta.order){
        auto &m=sta.t[j];auto &net=d.nets[j];
        if(net.clk||net.pins.size()!=2||!d.cells[net.pins.back().i].io)continue;
        Term src=net.pins.front(),port=net.pins.back();
        auto &c=d.cells[src.i];
        if(c.io||c.m->seq||c.m->block||c.m->ports.size()<3)continue;
        if(m.len<setting("PAD_WIRE",150))continue;
        auto light=tr.size(src.i,1);
        int drive=m.cap>=setting("PAD_LOAD",90)?4:2;
        if(light->area()+d.buf.at(drive)->area()-c.m->area()>setting("PAD_COST",1.2))continue;
        Pt delta=d.pos(port)-d.pos(src);
        Pt site=d.pos(src)+delta*min(.32,setting("PAD_STUB",6)/max(1.,delta.len()));
        tr.change(src.i,light);
        auto pin=tr.buffer({port},drive,site);
        d.nets[j].pins[1]=pin;n++;
    }
    tr.rename();d.link();
    cerr<<"Output isolation "<<n<<" ports, area delta "<<d.area()-before<<endl;
}

// A tall transistor stack can have no stronger equivalent in the library.
// Compare the loaded driver and a short stub plus buffer, under nominal
// and elevated interconnect load. Keep both timing polarities in the score.
inline void decouple(Trees &tr,Library &lib){
    Circuit &d=tr.d;
    STA sta(d,lib);sta.analyze(-1);
    double before=d.area();
    int changed=0;
    double margin=setting("ISLAND_MARGIN",.17),minimum=setting("GAIN",.018);
    for(int j:sta.order){
        auto &net=d.nets[j];auto &t=sta.t[j];
        if(net.clk||net.pins.size()<2||t.slack>margin||t.cap<5)continue;
        Term out=net.pins.front();
        auto &c=d.cells[out.i];
        if(c.io||c.m->seq||c.m->block||c.m->ports.size()<3)continue;
        if(max(t.late[0].s,t.late[1].s)<setting("DRIVER_SLEW",.056))continue;
        auto &arcs=lib.arcs[c.m][out.p];
        if(arcs.empty())continue;
        double best=minimum;
        int size=0;
        auto eval=[&](int p,double cap){
            Time value;
            for(auto &a:arcs){
                int prev=c.nets[a.input];
                if(prev<0||prev>=int(sta.t.size()))continue;
                for(int q:{0,1}){
                    if(a.sense&&(q==p)!=(a.sense>0))continue;
                    auto &v=sta.t[prev].late[q];
                    double arrival=v.a+a.delay[p](v.s,cap);
                    if(arrival>value.a)value={arrival,max(.001,a.slew[p](v.s,cap))};
                }
            }
            return value;
        };
        for(int k:{1,2,4,8}){
            auto m=d.buf.at(k);
            auto &driver=lib.arcs[m][1];
            if(driver.empty())continue;
            double gain=0;
            for(double load:{t.cap,t.cap+setting("RISK_CAP",.06)*t.len}){
                double worst=1e6;
                for(int p:{0,1}){
                    auto old=eval(p,load),stub=eval(p,m->ports[0].cap+.84);
                    double arrival=stub.a+driver[0].delay[p](stub.s,load);
                    double slew=driver[0].slew[p](stub.s,load);
                    worst=min(worst,old.a-arrival+.3*(old.s-slew)+.8*(t.setup[p]-t.slack));
                }
                gain+=.5*worst;
            }
            gain-=.003*m->area();
            if(gain>best)best=gain,size=k;
        }
        if(!size)continue;
        vector<Term> loads(net.pins.begin()+1,net.pins.end());
        Pt delta=tr.median(loads)-d.pos(out);
        auto pin=tr.buffer(loads,size,d.pos(out)+delta*min(.25,2./max(1.,delta.len())));
        d.nets[j].pins={out,pin};
        changed++;
    }
    tr.rename();d.link();
    cerr<<"Decoupled "<<changed<<" drivers, area delta "<<d.area()-before<<endl;
}

// On long wires a small compound gate and a strong repeater can use
// less area than a single high-drive gate. Check both output transitions
// at estimated and elevated load, with a separate budget for slew.
inline void reduceDrivers(Trees &tr,Library &lib){
    auto &d=tr.d;
    STA sta(d,lib);sta.analyze(-1);
    int count=0;
    double area=d.area();
    for(int j:sta.order){
        auto &net=d.nets[j];auto &t=sta.t[j];
        if(net.clk||net.pins.size()!=2||t.len<setting("BOOST_SPAN",90))continue;
        Term src=net.pins[0],sink=net.pins[1];
        auto &cell=d.cells[src.i];
        auto heavy=cell.m;
        if(cell.io||heavy->seq||heavy->block||heavy->drive<2||heavy->ports.size()<3)continue;
        auto light=tr.size(src.i,1);
        if(light==heavy||light->drive!=1)continue;
        auto when=[&](Master *m,int p,double cap){
            Time t;
            for(auto &a:lib.arcs[m][m->find(heavy->ports[src.p].name)]){
                int x=cell.nets[heavy->find(m->ports[a.input].name)];
                if(x<0)continue;
                for(int q:{0,1}){
                    if(a.sense&&(q==p)!=(a.sense>0))continue;
                    auto v=sta.t[x].late[q];double y=v.a+a.delay[p](v.s,cap);
                    if(y>t.a)t={y,max(.001,a.slew[p](v.s,cap))};
                }
            }
            return t;
        };
        int best=0;
        double reward=0;
        double extra=clamp((t.slack-.04)*.42,0.,setting("BOOST_SLACK",.046));
        for(int k:{2,4,8}){
            auto buf=d.buf.at(k);
            double save=heavy->area()-light->area()-buf->area();
            if(save<=0||lib.arcs[buf][1].empty())continue;
            auto &arc=lib.arcs[buf][1].front();
            double worst=-1;
            for(int p:{0,1})for(double cap:{t.cap,t.cap+.055*t.len}){
                auto ref=when(heavy,p,cap),mid=when(light,p,buf->ports[0].cap+1.);
                double a=mid.a+arc.delay[p](mid.s,cap),s=arc.slew[p](mid.s,cap);
                double delta=a-ref.a+max(0.,s-ref.s)*.6-.85*(t.setup[p]-t.slack);
                if(s>max(.13,ref.s*1.15))delta=1.;
                worst=max(worst,delta);
            }
            double score=save*.026-worst;
            if(worst<extra&&score>reward)best=k,reward=score;
        }
        if(!best)continue;
        tr.change(src.i,light);
        Pt origin=d.pos(d.nets[j].pins[0]);
        Pt delta=d.pos(sink)-origin;
        auto pin=tr.buffer({sink},best,origin+delta*min(.25,4./max(1.,delta.len())));
        d.nets[j].pins[1]=pin;count++;
    }
    tr.rename();d.link();
    cerr<<"Compound drivers split "<<count<<" area delta "<<d.area()-area<<endl;
}
