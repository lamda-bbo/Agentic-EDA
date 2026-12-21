#pragma once
#include "sta.hpp"

// Evaluate one drive change on an unchanged logical graph. Topological
// order and endpoint identities survive a pin-compatible resize. Keep
// waveform data in sync on commit or undo. Backward slacks are stale
// during the sweep and must be recomputed before another candidate list.
struct ConeTiming {
    STA &sta;
    Circuit &d;
    TimingGuard guard;
    vector<double> setup,hold;
    vector<int> rank;
    vector<unsigned char> dirty,marked;
    vector<pair<int,TimingNet>> undo;
    vector<int> sinks;
    double target;
    bool broad;
    ConeTiming(STA &timer,double threshold,bool broad,double floor)
        :sta(timer),d(timer.d),target(threshold),broad(broad){
        if(broad)guard.record(sta,.15,.13,.005,.003);
        else guard.record(sta,.14,floor,.006,.004);
        setup=guard.late;hold=guard.early;
        rank.assign(d.nets.size(),-1);
        for(int k=0;k<int(sta.order.size());k++)rank[sta.order[k]]=k;
        dirty.resize(rank.size());
        marked.resize(d.cells.size());
        accept();
    }
    void accept(){
        for(auto e:sta.ends)setup[guard.key(e)]=e.slack;
        for(auto e:sta.shorts)hold[guard.key(e)]=e.slack;
        undo.clear();
    }
    void reject(){
        for(auto &[j,t]:undo)sta.t[j]=t;
        undo.clear();
    }
    // A resized cell changes the load and location seen at every net
    // attached to it. On subsequent nets only the arrival and slew change.
    bool evaluate(int i,double &gain){
        int start=sta.order.size();
        for(int j:d.cells[i].nets)if(j>=0){
            if(d.nets[j].clk||rank[j]<0)return false;
            start=min(start,rank[j]);
        }
        for(int j:d.cells[i].nets)if(j>=0)dirty[j]=2;
        sinks.clear();
        auto &time=sta.t;
        bool ok=true;
        for(int k=start;k<int(sta.order.size());k++){
            int j=sta.order[k];
            if(!dirty[j])continue;
            auto &net=d.nets[j];
            auto &t=time[j];
            undo.emplace_back(j,t);
            const auto &before=undo.back().second;
            t=TimingNet{};
            if(dirty[j]==2)sta.load(j);
            else{t.len=before.len;t.wire=before.wire;t.cap=before.cap;}
            dirty[j]=0;
            sta.forward(j);
            auto same=[](Time a,Time b){return a.a==b.a&&a.s==b.s;};
            if(same(t.late[0],before.late[0])&&same(t.late[1],before.late[1])&&
               same(t.early[0],before.early[0])&&same(t.early[1],before.early[1]))continue;
            for(size_t n=1;n<net.pins.size();n++){
                int h=net.pins[n].i;
                auto &c=d.cells[h];
                if(c.io||c.m->seq){
                    if(!marked[h]){sinks.push_back(h);marked[h]=1;}
                    if(c.io)continue;
                }
                for(int p=0;p<int(c.nets.size());p++)if(c.m->ports[p].out&&c.nets[p]>=0){
                    // A sequential endpoint can also have a transparent
                    // data arc. Propagate a change across any such arc
                    // just as in full STA. Ordinary flops have only a
                    // clock-to-output dependence.
                    if(c.m->seq){
                        auto &arcs=sta.models.arcs[c.m][p];
                        if(none_of(arcs.begin(),arcs.end(),[&](const auto &a){
                            return a.input==net.pins[n].p;
                        }))continue;
                    }
                    int next=c.nets[p];
                    if(rank[next]<=k||d.nets[next].clk){ok=false;continue;}
                    if(!dirty[next])dirty[next]=1;
                }
            }
        }
        sta.ends.clear();sta.shorts.clear();
        for(int h:sinks){sta.check(h);marked[h]=0;}
        if(!ok||!guard.accepts(sta))return false;
        auto loss=[&](double s){double x=max(0.,target-s);return x*x;};
        gain=0;
        for(auto e:sta.ends){
            double old=setup[guard.key(e)];
            if(broad&&e.slack<min(old-.003,.12))return false;
            gain+=loss(old)-loss(e.slack);
        }
        return true;
    }
    // Verify the entire sweep after recomputing all paths.
    bool verify(){
        sta.analyze(-1);
        for(auto e:sta.ends)if(abs(e.slack-setup[guard.key(e)])>1e-8)return false;
        for(auto e:sta.shorts)if(abs(e.slack-hold[guard.key(e)])>1e-8)return false;
        return guard.accepts(sta);
    }
};
