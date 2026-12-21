#pragma once
#include "prefix.hpp"

// Multi-output combinational cells have one function per *output*.
// Iterate to a fixed point because deleting an unused sum can leave
// upstream carry gates with only one live result.
inline void reduceOutputs(Prefix &f){
    auto &d=f.d;
    map<Master*,map<int,Word>> functions;
    ifstream in("multi");
    string name,pin; Word t;
    while(in>>name>>pin>>t){
        auto &m=d.lib.at(name);
        functions[&m][m.find(pin)]=t;
    }
    int found=0;
    for(int i:d.logic)found+=functions.count(d.cells[i].m);
    if(!found)return;
    double before=d.area();
    int unused=0,single=0;
    vector<int> revisit=d.logic;
    while(!revisit.empty()){
        int i=revisit.back();revisit.pop_back();
        auto &c=d.cells[i];
        if(c.io||c.m->seq||c.m->block)continue;
        auto it=functions.find(c.m);
        if(it==functions.end()&&!f.truth.count(c.m))continue;
        int live=0,out=-1;
        vector<int> xs;
        bool skip=false;
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];
            if(c.m->ports[p].out){
                if(j<0)continue;
                auto &n=d.nets[j];
                if(n.pins.empty()||n.pins[0].i!=i||n.clk)skip=true;
                if(n.pins.size()>1)live++,out=p;
            }else{
                if(j<0)skip=true;
                xs.push_back(j);
            }
        }
        if(skip||live>1)continue;
        Prefix::Match replacement{};
        if(live){
            if(it==functions.end())continue;
            auto choice=f.lookup.find({int(xs.size()),it->second.at(out)});
            if(choice==f.lookup.end()||choice->second.m->area()>=c.m->area())continue;
            replacement=choice->second;
        }
        int dest=live?c.nets[out]:-1;
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];
            if(j<0||j==dest)continue;
            auto &v=d.nets[j].pins;
            if(c.m->ports[p].out)v.clear();
            else{
                v.erase(remove_if(v.begin(),v.end(),[&](Term t){return t.i==i;}),v.end());
                if(!live&&v.size()<=1&&!v.empty())revisit.push_back(v.front().i);
            }
        }
        if(!live){
            c.io=true;
            unused++;
            continue;
        }
        single++;
        c.m=replacement.m;
        c.nets.assign(c.m->ports.size(),-1);
        for(int k=0;k<int(xs.size());k++){
            int p=f.inputs.at(c.m)[k],j=xs[replacement.perm[k]];
            d.nets[j].pins.push_back({i,p});
            c.nets[p]=j;
        }
        c.nets[replacement.output]=dest;
        d.nets[dest].pins[0]={i,replacement.output};
    }
    d.logic.erase(remove_if(d.logic.begin(),d.logic.end(),[&](int i){return d.cells[i].io;}),d.logic.end());
    d.link();
    cerr<<"Multi-output cells "<<found<<", pruned "<<unused<<", specialized "<<single
        <<", area saved "<<before-d.area()<<endl;
}
