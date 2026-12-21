#pragma once
#include "optimize.hpp"
// Recover area on noncritical gates, with a slew guard on long wires.
struct Sizing {
    Trees &tr;
    Circuit &d;
    STA sta;
    Sizing(Trees &t,Library &m):tr(t),d(t.d),sta(d,m){}
    void run(){
        sta.ideal=true;sta.skew.assign(d.cells.size(),.22);sta.analyze(0);
        double before=d.area();
        int smaller=0,bigger=0;
        for(int j:sta.order){
            auto &n=d.nets[j];auto &t=sta.t[j];
            if(n.clk||n.pins.size()<2||t.slack<.10)continue;
            auto out=n.pins[0];auto &c=d.cells[out.i];
            if(c.m->block||c.m->seq||c.io)continue;
            double guard=t.len>setting("LONG",190.)?setting("FAR_SLEW",.17):setting("NEAR_SLEW",.21);
            if(t.slack>.65)guard*=1.48;
            double old=max(t.late[0].s,t.late[1].s);
            int drive=c.m->drive;
            for(int k:{1,2,4,8}){
                auto m=tr.size(out.i,k);
                if(m->drive!=k)continue;
                if(k==drive){
                    if(old<=guard||t.len<setting("LONG",190.))break;
                    continue;
                }
                if(k<drive&&t.slack<setting("HEADROOM",.32))continue;
                double slew=0,delta=-1;
                for(auto &a:sta.models.arcs[m][m->find(c.m->ports[out.p].name)]){
                    int x=c.nets[c.m->find(m->ports[a.input].name)];if(x<0)continue;
                    for(int p:{0,1})for(int q:{0,1}){
                        if(a.sense&&(q==p)!=(a.sense>0))continue;
                        auto &u=sta.t[x].late[q];
                        delta=max(delta,u.a+a.delay[p](u.s,t.cap)+t.wire-t.late[p].a);
                        slew=max(slew,a.slew[p](u.s,t.cap)+.45*t.wire);
                    }
                }
                if(delta<-.5||slew>guard||(k<drive&&t.slack<setting("HEADROOM",.32)+delta*1.7))continue;
                smaller+=k<drive;bigger+=k>drive;
                tr.change(out.i,m);break;
            }
        }
        cerr<<"Recovery downsized "<<smaller<<" strengthened "<<bigger<<" area delta "<<d.area()-before<<endl;
    }
};

// After clock synthesis, recover slack on overdriven data paths.
// STA is traversed in topological order. Recompute arrivals with each
// accepted drive, but conservatively retain the larger input capacitances.
inline void reclaim(Trees &tr,Library &lib){
    Circuit &d=tr.d;
    STA sta(d,lib);
    sta.analyze(-1);
    auto base=sta.t;
    double reserve=setting("KEEP",.30),limit=setting("REC_SLEW",.135);
    int count=0;
    double initial=d.area();
    for(int j:sta.order){
        auto &net=d.nets[j];
        auto pin=net.pins[0];auto &c=d.cells[pin.i];
        if(c.io||c.m->seq||c.m->block||net.clk)continue;
        auto &t=sta.t[j];const auto &ref=base[j];
        auto refresh=[&](){
            for(int p:{0,1}){t.late[p]=Time{};t.early[p]=Time{1e6,.01,-1};}
            sta.forward(j);
        };
        auto orig=c.m;
        if(orig->drive>1&&net.pins.size()>1&&t.slack>reserve&&
           count_if(orig->ports.begin(),orig->ports.end(),[](auto &p){return p.out;})==1){
            for(int k:{1,2,4,8}){
                if(k>=orig->drive)break;
                auto next=tr.size(pin.i,k);
                if(next==orig||next->area()>=orig->area())continue;
                tr.change(pin.i,next);refresh();
                bool accept=true;
                for(int p:{0,1}){
                    double extra=t.late[p].a-ref.late[p].a;
                    double transition=t.late[p].s;
                    double allowance=ref.setup[p]-reserve;
                    // Protect long, coupling-prone wires and downstream slew.
                    if(transition>limit||extra+transition*.70+.00015*t.len>allowance)
                        accept=false;
                }
                if(accept){count++;break;}
                tr.change(pin.i,orig);
            }
        }
        if(orig==c.m)refresh();
    }
    cerr<<"Post-CTS recovery "<<count<<" area delta "<<d.area()-initial<<endl;
}
