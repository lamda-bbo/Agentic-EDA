#pragma once
#include "prefix.hpp"
// Vectorless activity screening. Propagate Boolean differences, assuming
// independent fanins. This estimates relative switching, not signoff power.
struct Activity {
    struct Value {double p=.5,alpha=.2;};
    Circuit &d;
    Prefix &map;
    vector<Value> signals;
    Activity(Prefix &map):d(map.d),map(map){}
    static Value propagate(Word t,const vector<Value>& pins){
        double p=0,alpha=0;
        for(int r=0;r<(1<<pins.size());r++){
            double mass=1.,sum=0.;
            bool f=Prefix::bit(t,r);
            for(int k=0;k<int(pins.size());k++){
                auto v=pins[k];
                mass*=r>>k&1?v.p:1-v.p;
                if(Prefix::bit(t,r^(1<<k))!=f)sum+=v.alpha;
            }
            if(f)p+=mass;
            alpha+=mass*sum;
        }
        return {p,max(0.,min({2*p,2-2*p,alpha}))};
    }
    double compute(STA &sta,double exponent){
        signals.assign(d.nets.size(),{});
        double load=0;
        for(int j:sta.order){
            auto &n=d.nets[j];
            if(n.clk)continue;
            auto &c=d.cells[n.pins.front().i];
            if(!c.io&&!c.m->seq&&map.truth.count(c.m)){
                auto &pins=map.inputs[c.m];
                Word t=map.truth[c.m];
                vector<Value> terms;
                for(int k:pins)terms.push_back(c.nets[k]<0?Value{}:signals[c.nets[k]]);
                signals[j]=propagate(t,terms);
            }
            double a=signals[j].alpha;
            load+=sta.t[j].cap*a;
            if(exponent!=0)n.weight*=clamp(pow(.15+4.25*a,exponent),.72,2.6);
        }
        return load;
    }
    void weigh(double exponent){
        if(!exponent)return;
        STA sta(d,map.lib);sta.ideal=true;sta.analyze(-1);
        cerr<<"Activity-weighted capacitance "<<compute(sta,exponent)<<" fF\n";
    }
};
