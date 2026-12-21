#pragma once
#include "sta.hpp"

// Prune serial hold buffers only after final placement and sizing.
// The net driving an endpoint can change, so keep timing floors by
// endpoint cell, input pin and transition, not by the old net ID.
struct Trim {
    Circuit &d;
    STA sta;
    struct Removal {int cell,in,out;};
    vector<Removal> plan;
    TimingGuard guard;
    int budget=0,kept=0;
    Trim(Circuit &d,Library &lib):d(d),sta(d,lib){}
    void attempt(int a,int b){
        if(a>=b||budget<=0)return;
        budget--;
        for(int k=a;k<b;k++){
            auto [i,x,j]=plan[k];
            d.nets[x].pins[1]=d.nets[j].pins[1];
            d.nets[j].pins.clear();
        }
        d.link();
        sta.analyze(-1);
        if(guard.accepts(sta)){
            for(int k=a;k<b;k++)d.cells[plan[k].cell].io=true;
            kept+=b-a;
            return;
        }
        for(int k=a;k<b;k++){
            auto [i,x,j]=plan[k];
            d.nets[j].pins={{i,1},d.nets[x].pins[1]};
            d.nets[x].pins[1]={i,0};
        }
        d.link();
        if(b-a==1)return;
        int m=(a+b)/2;
        attempt(a,m);
        attempt(m,b);
    }
    void run(int start,int rounds){
        sta.analyze(-1);
        guard.record(sta,.24,setting("TRIM_HOLD",.168),.005,.002);
        double initial=d.area();
        budget=setting("TRIM_CHECKS",24);
        for(int pass=0;pass<rounds&&budget>0;pass++){
            plan.clear();kept=0;
            vector<int> queue=sta.order;
            stable_sort(queue.begin(),queue.end(),[&](int a,int b){return sta.t[a].slack<sta.t[b].slack;});
            vector<bool> occupied(d.nets.size(),false);
            for(int j:queue){
                auto &n=d.nets[j];auto &t=sta.t[j];
                if(n.clk||n.pins.size()!=2||occupied[j]||t.slack>setting("TRIM_SETUP",.3))continue;
                int i=n.pins[0].i;auto &c=d.cells[i];
                if(i<start||c.io||c.m->ports.size()!=2||n.pins[0].p!=1||
                   c.m->func!=c.m->ports[0].name||d.cells[n.pins[1].i].io)continue;
                int x=c.nets[0];
                if(x<0||occupied[x]||d.nets[x].clk||d.nets[x].pins.size()!=2)continue;
                if(t.hslack<setting("TRIM_HOLD",.168)+setting("TRIM_STEP",.029))continue;
                occupied[x]=occupied[j]=true;
                plan.push_back({i,x,j});
            }
            if(plan.empty())break;
            attempt(0,plan.size());
            d.logic.erase(remove_if(d.logic.begin(),d.logic.end(),[&](int i){return d.cells[i].io;}),d.logic.end());
            sta.analyze(-1);
            cerr<<"Trimmed "<<kept<<"/"<<plan.size()<<" hold pads, area delta "<<d.area()-initial<<endl;
            if(!kept)break;
        }
        d.report("refined");
    }
};
