#pragma once
#include "factor.hpp"
// Structural hashing of bounded-fanout logic, canonicalizing pin order by truth table.
inline void common(Factor &fn,int limit){
    auto &d=fn.d;
    STA sta(d,fn.lib);sta.ideal=true;sta.analyze(-1);
    double before=d.area();
    map<pair<vector<int>,Word>,vector<int>> seen;
    int removed=0;
    for(int j:sta.order){
        auto &n=d.nets[j];
        if(n.clk||fn.fo(j)<1||fn.fo(j)>=limit)continue;
        auto xs=fn.args(j);
        if(xs.empty()||find(xs.begin(),xs.end(),-1)!=xs.end())continue;
        vector<int> v=xs;sort(v.begin(),v.end());v.erase(unique(v.begin(),v.end()),v.end());
        vector<int> order;
        for(int x:xs)order.push_back(find(v.begin(),v.end(),x)-v.begin());
        Word w=0,f=fn.tt(j);
        for(int i=0;i<(1<<v.size());i++){
            int r=0;for(int k=0;k<int(order.size());k++)r|=((i>>order[k])&1)<<k;
            w|=Word(fn.bit(f,r))<<i;
        }
        auto &entries=seen[{v,w}];
        int target=-1;
        for(int x:entries)if(fn.fo(x)+fn.fo(j)<=limit){target=x;break;}
        bool boundary=any_of(n.pins.begin(),n.pins.end(),[&](Term t){return d.cells[t.i].io;});
        if(target<0||boundary){entries.push_back(j);continue;}
        for(int k=1;k<int(n.pins.size());k++){
            auto p=n.pins[k];d.cells[p.i].nets[p.p]=target;
            d.nets[target].pins.push_back(p);
        }
        n.pins.resize(1);removed++;
    }
    fn.prune();cerr<<"Shared "<<removed<<" gates saving "<<before-d.area()<<endl;
}
