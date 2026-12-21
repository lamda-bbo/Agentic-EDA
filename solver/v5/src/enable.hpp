#pragma once
#include "factor.hpp"

inline int earlyBound(Factor &f,STA &sta,int x,bool upper,double threshold){
    // For late controls, keep an early necessary condition for
    // enable. Bound unate arguments in the safe direction. A
    // non-unate late gate contributes no useful bound.
    map<pair<int,bool>,int> cache;
    function<int(int,bool)> bound=[&](int j,bool upper){
        auto &m=sta.t[j];
        if(max(m.late[0].a,m.late[1].a)<=threshold)return j;
        auto key=make_pair(j,upper);
        if(cache.count(key))return cache[key];
        auto v=f.args(j);
        int loose=upper?-2:-1;
        if(v.empty())return loose;
        for(int &a:v){
            int sign=f.direction(j,a);
            if(!sign)return cache[key]=loose;
            a=bound(a,sign>0?upper:!upper);
        }
        return cache[key]=f.gate(f.tt(j),v);
    };
    return bound(x,upper);
}
