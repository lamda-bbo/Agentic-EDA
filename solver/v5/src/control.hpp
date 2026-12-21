#pragma once
#include "power.hpp"
#include "factor.hpp"
// A reconvergent term can excite multiple branches of a wide decoder.
// Evaluate two constant-propagated cones, then select once at the root.
// Bound duplication and require a reduction in estimated switching.
inline void simplifyControls(Factor &f){
    auto &d=f.d;
    STA sta(d,f.lib);sta.wirecap=sta.wireR=0;sta.analyze(-1);
    Activity power(f);power.compute(sta,0);
    using Value=Activity::Value;
    int done=0;
    double before=d.area(),drop=0;
    // Downstream first so every cut still refers to the input timing graph.
    reverse(sta.order.begin(),sta.order.end());
    for(int j:sta.order){
        if(f.fo(j)<8||d.nets[j].clk||f.args(j).empty())continue;
        int pins=0;
        for(auto t:d.nets[j].pins)if(d.cells[t.i].m->block&&!d.port(t).out)pins++;
        if(pins<8||power.signals[j].alpha<.13)continue;
        map<int,int> reach;
        function<void(int,int,int)> walk=[&](int a,int level,int path){
            if(a<0||reach[a]&path)return;
            reach[a]|=path;
            if(level)for(int k:f.args(a))walk(k,level-1,path);
        };
        int depth=setting("CONTROL_DEPTH",4),path=1;
        for(int a:f.args(j)){walk(a,depth-1,path);path*=2;}
        int select=-1;
        double gain=.025;
        for(auto [x,mask]:reach){
            if(__builtin_popcount(unsigned(mask))<2||x<0)continue;
            int work=0;
            function<Value(int,int,int)> estimate=[&](int y,int b,int level)->Value{
                if(y==x)return {double(b),0};
                if(!level)return power.signals[y];
                auto v=f.args(y);if(v.empty())return power.signals[y];
                vector<Value> args;
                for(int z:v)args.push_back(estimate(z,b,level-1));
                work++;
                return power.propagate(f.tt(y),args);
            };
            auto val=power.propagate(202,{estimate(j,0,depth),estimate(j,1,depth),power.signals[x]});
            double save=power.signals[j].alpha-val.alpha-.0005*work;
            if(save>gain)select=x,gain=save;
        }
        if(select<0)continue;
        function<int(int,int,int)> cofactor=[&](int y,int b,int level)->int{
            if(y==select)return -1-b;
            if(!level)return y;
            auto v=f.args(y);
            bool changes=false;
            for(int &z:v){
                int q=cofactor(z,b,level-1);
                if(q!=z)z=q,changes=true;
            }
            return changes?f.gate(f.tt(y),v):y;
        };
        int lo=cofactor(j,0,depth),hi=cofactor(j,1,depth);
        if(lo<0||hi<0||lo==hi)continue;
        f.emit(f.lookup.at({3,202}),{lo,hi,select},j);
        done++;drop+=gain*pins;
        if(done>=128)break;
    }
    f.prune();
    cerr<<"Rebuilt "<<done<<" controls; activity delta "<<-drop<<" area delta "<<d.area()-before<<endl;
}
