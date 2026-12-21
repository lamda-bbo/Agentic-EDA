#pragma once
#include "factor.hpp"

// Identify wide banks of masked data selections. Match all input
// combinations on a two-level cut and amortize each control product
// across the lanes. In particular we cannot drop an idle code.
inline int products(Factor &f){
    auto &d=f.d;
    struct Lane {int j,a,b;};
    using Key=tuple<vector<int>,Word,Word>;
    map<Key,vector<Lane>> lanes;
    int limit=setting("MIN_BANK",16);
    for(int j=0;j<int(d.nets.size());j++){
        auto top=f.args(j);
        if(top.size()<3||top.size()>5)continue;
        set<int> data,ctrl;
        int internal=0;
        auto leaf=[&](int a){(f.fo(a)>=limit?ctrl:data).insert(a);};
        for(int a:top){
            auto v=f.args(a);
            if(f.fo(a)<limit&&((v.size()==1&&f.tt(a)==1)||
               (v.size()==2&&f.fo(a)==1&&(f.fo(v[0])>=limit||f.fo(v[1])>=limit)))){
                for(int x:v)leaf(x);
                internal+=f.fo(a)==1;
            }else leaf(a);
        }
        if(!internal||data.size()!=2||ctrl.size()<2||ctrl.size()>4)continue;
        int a=*data.begin(),b=*data.rbegin();
        bool ok=true;
        Word x=0,y=0;
        vector<int> sel(ctrl.begin(),ctrl.end());
        for(int k=0;ok&&k<(1<<sel.size());k++){
            map<int,int> fixed;
            for(int q=0;q<int(sel.size());q++)fixed[sel[q]]=k>>q&1;
            int w=0;
            for(int r=0;r<4;r++){
                fixed[a]=r&1;fixed[b]=r>>1;
                int z=f.eval(j,fixed,2);
                if(z<0){ok=false;break;}
                w|=z<<r;
            }
            if(w!=0&&w!=10&&w!=12&&w!=14)ok=false;
            if(w&2)x|=Word(1)<<k;
            if(w&4)y|=Word(1)<<k;
        }
        if(!ok||!x||!y||x==y||max(x,y)==f.full(sel.size()))continue;
        if(x>y)swap(x,y),swap(a,b);
        lanes[{sel,x,y}].push_back({j,a,b});
    }
    double area=d.area();
    int count=0;
    for(auto &[key,v]:lanes){
        if(int(v.size())<limit)continue;
        auto [sel,x,y]=key;
        int u=f.gate(x,sel),w=f.gate(y,sel);
        for(auto [j,a,b]:v){
            int q=f.gate(0x0777,{a,u,b,w});
            f.emit(f.lookup.at({1,1}),{q},j);
            count++;
        }
    }
    f.prune();cerr<<"Shared data products "<<count<<" area delta "<<d.area()-area<<endl;
    return count;
}
