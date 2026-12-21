#pragma once
#include "sta.hpp"

// A setup path with original slack s allows
// lag[launch] + target - s <= lag[capture]. Collect the binding
// inequalities from timed paths, recomputing after the winning launch
// changes. No need to enumerate every register pair.
struct ClockBudget {
    STA &sta;
    Circuit &d;
    int n;
    ClockBudget(STA &sta):sta(sta),d(sta.d),n(d.cells.size()){}
    map<pair<int,int>,double> edges;
    vector<double> cap,lag;
    double maxCost;
    bool feasible(double target){
        lag.assign(n,0);
        for(int step=0;step<16;step++){
            bool changed=false;
            for(auto &[key,s]:edges){
                auto [u,v]=key;
                double need=lag[u]+target-s;
                if(need<=lag[v]+1e-6)continue;
                if(need>cap[v]+1e-6)return false;
                lag[v]=need;
                changed=true;
            }
            if(!changed)return accumulate(lag.begin(),lag.end(),0.)<=maxCost;
        }
        return false;
    }
    map<int,double> run(int rounds,double goal,double limit){
        cap.resize(n);
        for(int i=0;i<n;i++){
            auto &c=d.cells[i];
            if(!c.io&&c.m->seq&&!c.m->block){
                int count=0;
                for(int j:c.nets)count+=j>=0&&d.nets[j].clk;
                if(count==1)cap[i]=limit;
            }
        }
        maxCost=setting("LAG_BUDGET",.002)*d.logic.size();
        sta.skew.assign(n,0);
        double initial=sta.ioFraction;
        sta.ioFraction=setting("LAG_LATENCY",.32);
        double best=goal;
        for(int pass=0;pass<rounds;pass++){
            sta.analyze(-1);
            bool changed=false;
            double worst=1e4;
            for(auto e:sta.ends){
                int v=e.i;
                if(e.slack>best+limit+.001)break;
                int u=-1;
                for(int q=2*e.j+e.p;q>=0;q=sta.t[q/2].late[q%2].prev){
                    u=d.nets[q/2].pins.front().i;
                    if(d.cells[u].io||d.cells[u].m->seq)break;
                }
                if(u<0||u==v||(!cap[u]&&!cap[v]))continue;
                worst=min(worst,e.slack);
                double s=e.slack+sta.skew[u]-sta.skew[v];
                // For a fixed capture protect its original setup when it
                // limits the other paths, without dragging the target down.
                if(!cap[v])s=max(s,goal);
                auto [it,added]=edges.emplace(make_pair(u,v),s);
                if(added||it->second>s+1e-6)changed=true,it->second=s;
            }
            if(!changed)break;
            if(!feasible(best)){
                double low=min(worst-.001,best-1e-6),high=best;
                while(high-low>.001){
                    double mid=(low+high)/2;
                    if(feasible(mid))low=mid;else high=mid;
                }
                best=low;
                feasible(best);
            }
            sta.skew=lag;
            cerr<<"Clock budget pass "<<pass<<" arcs "<<edges.size()<<" target "<<best
                <<" cost "<<accumulate(lag.begin(),lag.end(),0.)<<" worst "<<worst<<endl;
        }
        map<int,double> request;
        for(int i=0;i<n;i++)if(sta.skew[i]>setting("LAG_MIN",.017))
            request[i]=sta.skew[i]*setting("LAG_SCALE",.94);
        sta.skew.clear();
        sta.ioFraction=initial;
        return request;
    }
};
