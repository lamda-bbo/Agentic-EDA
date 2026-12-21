#pragma once
#include "columns.hpp"

// Move a decoded word select past reconvergent logic. Select the
// frontier on long paths only. The original decoder remains available
// to short paths, such as parallel register loads.
struct Advance:Columns {
    using Columns::Columns;
    map<array<int,3>,int> selected;
    vector<int> depends;
    int implement(int lit){
        if(lit<2)return -1-lit;
        if(lit/2<int(depends.size())&&!depends[lit/2]&&representative(lit)>=0)
            return materialize(lit);
        if(built.count(lit))return built[lit];
        if(built.count(lit^1))return built[lit]=f.gate(1,{built.at(lit^1)});
        auto &g=nodes[lit/2];
        if(g.in.empty())throw runtime_error("unknown residual input");
        Args pins;
        for(int a:g.in)pins.push_back(implement(a));
        return built[lit]=f.gate(g.t^((lit&1)?f.full(pins.size()):0),pins);
    }
    int run(const Args& order){
        map<Args,int> supports;
        for(int j:order)if(f.fo(j)>=setting("DEC_FAN",32)&&!d.nets[j].clk&&value[j]>=2)
            for(auto &a:cuts(value[j]&~1,3,3))if(a.size()==3)supports[a]+=f.fo(j);
        int n=nodes.size();
        Args dist(n),dep(n);
        for(int i=1;i<n;i++)for(int a:nodes[i].in)dep[i]=max(dep[i],dep[a/2]+1);
        for(int i=n-1;i>=1;i--)for(int a:nodes[i].in)dist[a/2]=max(dist[a/2],dist[i]+1);
        Args inputs;
        double best=0;
        for(auto &[cut,w]:supports){
            if(w<setting("DEC_MATCH",140))continue;
            int head=INT_MAX,tail=INT_MAX;
            for(int a:cut){head=min(head,dep[a/2]);tail=min(tail,dist[a/2]);}
            if(head<setting("DEC_HEAD",6)||tail<setting("DEC_LENGTH",32))continue;
            double value=tail*min(head,25)*sqrt(w);
            if(value>best)inputs=cut,best=value;
        }
        if(inputs.empty())return 0;
        for(int a:inputs)cerr<<"Lookthrough "<<d.nets[representative(a)].name<<" depth "<<dep[a/2]<<" tail "<<dist[a/2]<<endl;
        int boundary=setting("AHEAD",14);
        int longest=0;
        for(int a:inputs)longest=max(longest,dist[a/2]);
        int threshold=max(5,int(setting("LENGTH_FRAC",.57)*longest));
        depends.assign(n,0);
        Args depth(n,-1000000),roots;
        set<int> chosen;
        vector<array<int,8>> vals(n);
        for(int k=1;k<n;k++){
            int idx=find(inputs.begin(),inputs.end(),2*k)-inputs.begin();
            auto gate=nodes[k];
            if(idx<3){
                for(int r=0;r<8;r++)vals[k][r]=(r>>idx)&1;
                depends[k]=1<<idx;depth[k]=0;
                continue;
            }
            for(int a:gate.in){
                depends[k]|=depends[a/2];
                depth[k]=max(depth[k],depth[a/2]+1);
            }
            if(!depends[k]){vals[k].fill(2*k);continue;}
            if(depth[k]>boundary){
                if(dist[k]<threshold)continue;
                for(int a:gate.in){
                    int i=a/2;
                    if(depth[i]>boundary||depth[i]<setting("MIN_AHEAD",5)||!depends[i])continue;
                    if(chosen.insert(i).second)roots.push_back(i);
                }
                continue;
            }
            for(int r=0;r<8;r++){
                Args args;
                for(int a:gate.in)args.push_back(vals[a/2][r]);
                vals[k][r]=make(gate.t,args);
            }
        }
        if(roots.empty()||roots.size()>size_t(setting("DEC_MAX",80)))return 0;
        vector<pair<int,int>> plan;
        double before=d.area();
        Args ord{0,1,2};
        sort(ord.begin(),ord.end(),[&](int a,int b){
            return make_pair(dep[inputs[a]/2],a)<make_pair(dep[inputs[b]/2],b);
        });
        for(int i:roots){
            array<int,8> x;
            for(int r=0;r<8;r++)x[r]=implement(vals[i][r]);
            int mask=0;
            for(int b:ord){
                int j=inputs[b];
                for(int r=0;r<8;r++)if(!(r&(mask|(1<<b)))){
                    array<int,3> key{x[r],x[r+(1<<b)],representative(j)};
                    if(wire(j)<0)swap(key[0],key[1]);
                    if(!selected.count(key))selected[key]=f.gate(202,{key[0],key[1],key[2]});
                    x[r]=selected[key];
                }
                mask|=1<<b;
            }
            for(int phase:{0,1}){
                int j=wire(2*i+phase);if(j<0||d.nets[j].clk)continue;
                if(any_of(d.nets[j].pins.begin(),d.nets[j].pins.end(),[&](Term p){return d.cells[p.i].io;}))continue;
                int source=phase?f.gate(1,{x[0]}):x[0];
                if(source>=0&&source!=j)plan.emplace_back(j,source);
            }
        }
        cerr<<"Speculation cost "<<d.area()-before<<" stages "<<boundary<<" roots "<<plan.size();
        if(d.area()>before+setting("AHEAD_COST",2300))plan.clear();
        for(auto [j,s]:plan){
            cerr<<" "<<d.nets[j].name;
            replace(j,s);
        }
        f.prune();
        cerr<<" area delta "<<d.area()-before<<endl;
        return plan.size();
    }
};
