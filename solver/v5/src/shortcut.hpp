#pragma once
#include "factor.hpp"
// Isolate critical branches of a fanout tree. Collapse positive buffers on the
// branch, or duplicate the one necessary inversion close to the critical sink.
struct Shortcut {
    Factor &fn; Circuit &d;
    STA sta;
    Shortcut(Factor &f):fn(f),d(f.d),sta(d,f.lib){sta.ideal=true;}
    void run(double margin){
        sta.skew.assign(d.cells.size(),.205);sta.analyze(-1);
        vector<tuple<double,int,int,int,int,bool,Pt>> candidates;
        for(int j:sta.order){
            auto &n=d.nets[j];
            if(n.clk||n.pins.size()<2||sta.t[j].slack>margin)continue;
            int root=j;bool phase=false;int depth=0;
            while(true){
                auto v=fn.args(root);
                if(v.size()!=1||v[0]<0)break;
                auto t=fn.tt(root);
                if(t!=1&&t!=2)break;
                phase^=t==1;depth++;root=v[0];
            }
            if(!depth||d.nets[root].clk)continue;
            if(depth==1&&phase)continue;
            auto src=d.nets[root].pins.front();
            for(int k=1;k<int(n.pins.size());k++){
                auto t=n.pins[k];auto &c=d.cells[t.i];
                double slack=sta.pinSlack[t.i][t.p];
                if(c.io||slack>margin||c.m->ports.size()==2)continue;
                if(slack>sta.t[j].slack+.10)continue;
                Pt a=d.pos(src),b=d.pos(t);
                double dist=(a-b).len();
                double budget=max(0.,sta.t[j].late[0].a-sta.t[root].late[0].a);
                if(budget<.05||dist>min(setting("MAX_SKIP",125.),budget*410))continue;
                double gain=budget-((phase?.027:0.)+dist*.0013/max(1,d.cells[src.i].m->drive));
                if(gain<.04)continue;
                candidates.emplace_back(slack,j,t.i,t.p,root,phase,b);
            }
        }
        stable_sort(candidates.begin(),candidates.end(),[](auto &a,auto &b){return get<0>(a)<get<0>(b);});
        map<int,int> counts;
        int changed=0;
        for(auto [slack,j,i,p,root,phase,b]:candidates){
            if(++counts[root]>int(setting("MAX_TAPS",3)))continue;
            auto &v=d.nets[j].pins;
            v.erase(remove_if(v.begin(),v.end(),[&](Term t){return t.i==i&&t.p==p;}),v.end());
            if(phase){
                root=fn.gate(1,{root});
                d.cells[d.nets[root].pins[0].i].r=b;
            }
            d.nets[root].pins.push_back({i,p});
            changed++;
        }
        d.link();fn.prune();cerr<<"Critical shortcuts "<<changed<<endl;
    }
};
