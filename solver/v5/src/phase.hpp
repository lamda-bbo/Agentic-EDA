#pragma once
#include "factor.hpp"
// For a self-dual multi-output gate, inverting all inputs inverts every
// output. Optimize these choices jointly. Each graph edge represents a
// direct connection or a uniquely owned inverter. An open boundary has
// fixed phase and an unshared driver may implement the opposite truth table.
inline void choosePhase(Factor &f){
    auto &d=f.d;
    ifstream input("multi");string name,pin;Word t;
    map<Master*,int> cnt;
    while(input>>name>>pin>>t){
        auto m=&d.lib.at(name);
        int n=count_if(m->ports.begin(),m->ports.end(),[](Port p){return !p.out;});
        bool ok=true;
        for(int i=0;i<1<<n;i++)if(f.bit(t,i)==f.bit(t,((1<<n)-1)^i))ok=false;
        cnt[m]+=ok;
    }
    if(!f.lookup.count({1,1}))return;
    auto inv=[&](int i){
        auto m=d.cells[i].m;
        return f.truth.count(m)&&f.truth.at(m)==1&&f.inputs[m].size()==1;
    };
    auto onward=[&](int i){
        auto &c=d.cells[i];
        for(int p=0;p<int(c.nets.size());p++)if(c.m->ports[p].out)return c.nets[p];
        return -1;
    };
    auto single=[&](int j){
        return j>=0&&f.fo(j)==1&&!d.nets[j].clk&&!d.cells[d.nets[j].pins[1].i].io;
    };
    vector<int> index(d.cells.size()),ids{-1};
    for(int i:d.logic){
        auto &c=d.cells[i];auto m=c.m;
        if(!cnt.count(m)||m->seq||m->block)continue;
        int outputs=0;bool ok=true;
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];
            if(!m->ports[p].out){if(j<0||d.nets[j].clk)ok=false;continue;}
            outputs++;
            if(j<0||f.fo(j)==0)continue;
            if(!single(j)){ok=false;break;}
            int k=d.nets[j].pins[1].i;
            if(inv(k)){
                int h=onward(k);
                if(!single(h)||inv(d.nets[h].pins[1].i)){ok=false;break;}
            }
        }
        if(ok&&cnt[m]==outputs)index[i]=ids.size(),ids.push_back(i);
    }
    if(ids.size()<2)return;
    struct Edge {int a,b,base,tail;Term sink;double cost;bool change;};
    double weight=f.lookup.at({1,1}).m->area()*1.4;
    vector<vector<int>> adj(ids.size());
    vector<Edge> edges;
    auto edge=[&](int base,int tail,Term sink){
        int src=d.nets[base].pins.front().i;
        int a=index[src],b=index[sink.i];
        bool change=false;
        double cost=base==tail?weight:-weight;
        if(!a&&single(base)&&!inv(src)){
            auto v=f.args(base);
            if(!v.empty()&&find(v.begin(),v.end(),-1)==v.end()){
                auto it=f.lookup.find({int(v.size()),f.full(v.size())^f.tt(base)});
                if(it!=f.lookup.end()){
                    double delta=it->second.m->area()-d.cells[src].m->area();
                    if(delta<=weight&&base==tail)cost=delta,change=true;
                }
            }
        }
        if(a)adj[a].push_back(edges.size());
        if(b)adj[b].push_back(edges.size());
        edges.push_back({a,b,base,tail,sink,cost,change});
    };
    for(int a=1;a<int(ids.size());a++){
        int i=ids[a];auto &c=d.cells[i];
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];
            if(!c.m->ports[p].out){
                int k=d.nets[j].pins[0].i,base=j;
                if(inv(k)&&single(j))base=f.args(j)[0];
                if(!index[d.nets[base].pins[0].i])edge(base,j,{i,p});
            }else if(j>=0&&f.fo(j)>0){
                int k=d.nets[j].pins[1].i,tail=inv(k)?onward(k):j;
                edge(j,tail,d.nets[tail].pins[1]);
            }
        }
    }
    vector<int> state(ids.size()),best=state,order(ids.size()-1);
    mt19937 gen(870);
    iota(order.begin(),order.end(),1);
    double score=0,bestScore=0;
    for(int it=0;it<135;it++){
        shuffle(order.begin(),order.end(),gen);
        double temp=it<115?weight*1.75*pow(.965,it):0;
        for(int k:order){
            double delta=0;
            for(int h:adj[k]){
                auto &e=edges[h];
                delta+=(state[e.a]!=state[e.b]?-1:1)*e.cost;
            }
            if(delta<0||delta<=-temp*log((gen()+.5)/4294967296.)){
                state[k]^=1;score+=delta;
            }
        }
        if(score<bestScore)bestScore=score,best=state;
    }
    int added=0,removed=0,mapped=0;
    double area=d.area();
    map<int,int> remapped;
    for(auto e:edges)if(best[e.a]!=best[e.b]){
        // A complemented predecessor can itself be the sink on another
        // edge. Locate its input in the replacement pin permutation.
        if(auto pos=remapped.find(e.sink.i);pos!=remapped.end()){
            auto &c=d.cells[pos->second];
            int p=find(c.nets.begin(),c.nets.end(),e.tail)-c.nets.begin();
            if(p==int(c.nets.size()))throw runtime_error("Missing phase sink");
            e.sink={pos->second,p};
        }
        if(e.change){
            auto v=f.args(e.base);
            remapped[d.nets[e.base].pins[0].i]=d.cells.size();
            f.emit(f.lookup.at({int(v.size()),f.full(v.size())^f.tt(e.base)}),v,e.base);
            mapped++;continue;
        }
        int x=e.base;
        if(e.base==e.tail)x=f.gate(1,{e.base}),added++;
        else removed++;
        auto &v=d.nets[e.tail].pins;
        auto it=find_if(v.begin()+1,v.end(),[&](Term t){return t.i==e.sink.i&&t.p==e.sink.p;});
        if(it==v.end())throw runtime_error("Self-dual phase edge mismatch");
        v.erase(it);
        d.nets[x].pins.push_back(e.sink);
        d.cells[e.sink.i].nets[e.sink.p]=x;
    }
    f.prune();
    cerr<<"Self-dual gates "<<ids.size()-1<<" complemented "<<accumulate(best.begin(),best.end(),0)
        <<", "<<removed<<" inversions removed "<<added<<" added, "<<mapped
        <<" drivers remapped, area saved "<<area-d.area()<<endl;
}
