#pragma once
#include "factor.hpp"
// Fold repeated-control cones before timing synthesis. Enumerate small,
// single-fanout cuts and evaluate all rows, counting each distinct
// signal only once. Test simple-cell matches in both phases.
struct Compact {
    Factor& f;
    Circuit& d;
    using V=vector<int>;
    struct Plan {
        Word t=0;
        V pins;
        double gain=0;
    };
    Compact(Factor& f):f(f),d(f.d){}
    double cost(Word t,int n){
        auto it=f.lookup.find({n,t});
        if(it!=f.lookup.end())return it->second.m->area();
        it=f.lookup.find({n,t^f.full(n)});
        if(it==f.lookup.end())return 1e9;
        return it->second.m->area()+f.lookup.at({1,1}).m->area();
    }
    double area(int j){
        return d.cells[d.nets[j].pins.front().i].m->area();
    }
    void findCut(int j,const V& pins,double old,int depth,Plan &best){
        // A shared input can occur in two different gates in this cone.
        if(depth>=1&&pins.size()<=4){
            map<int,int> v;
            Word t=0;
            int n=pins.size();
            for(int i=0;i<1<<n;i++){
                for(int k=0;k<n;k++)v[pins[k]]=i>>k&1;
                int z=f.eval(j,v,6);if(z<0)return;
                if(z)t|=Word(1)<<i;
            }
            double gain=old-cost(t,n)+.055*depth;
            if(gain>best.gain)best={t,pins,gain};
        }
        if(depth>=3)return;
        for(int q:pins)if(f.fo(q)==1){
            auto args=f.args(q);
            if(args.empty()||find(args.begin(),args.end(),-1)!=args.end())continue;
            for(int k:pins)if(k!=q)args.push_back(k);
            sort(args.begin(),args.end());
            args.erase(unique(args.begin(),args.end()),args.end());
            if(args.size()<=5)findCut(j,args,old+area(q),depth+1,best);
        }
    }
    // If many slices combine a single data wire with the same wide
    // controls, decompose their truth table into a shared qualifier
    // and a two-input operation. Try either phase of both factors.
    void qualifier(int fan){
        STA sta(d,f.lib);sta.ideal=true;sta.analyze(-1);
        double start=d.area();
        map<pair<V,Word>,int> shared;
        int merged=0,reduced=0;
        for(int j:sta.order){
            auto a=f.args(j);
            if(a.empty()||a.size()>6||find(a.begin(),a.end(),-1)!=a.end())continue;
            auto &w=d.nets[j];
            if(w.clk||w.pins.size()<2||any_of(w.pins.begin()+1,w.pins.end(),
                [&](Term t){return d.cells[t.i].io;}))continue;
            if(a.size()==1){
                auto v=f.args(a[0]);
                if(v.size()!=1||v[0]<0||f.tt(j)!=1||f.tt(a[0])!=1)continue;
                for(size_t k=1;k<w.pins.size();k++){
                    auto t=w.pins[k];
                    d.nets[v[0]].pins.push_back(t);
                    d.cells[t.i].nets[t.p]=v[0];
                }
                w.pins.resize(1);merged++;
                continue;
            }
            int data=-1;V group;
            for(int i=0;i<int(a.size());i++){
                if(f.fo(a[i])>=fan)group.push_back(a[i]);
                else data=i;
            }
            if(data<0||group.size()+1!=a.size()||group.size()<2)continue;
            sort(group.begin(),group.end());
            auto in=f.args(a[data]);
            bool inv=in.size()==1&&in[0]>=0&&f.tt(a[data])==1;
            int size=group.size();
            int p=-1,q=-1; Word ctrl=0;
            bool ok=true;
            for(int mask=0;mask<1<<size;mask++){
                int z=0;
                for(int k=0;k<int(a.size());k++)if(k!=data){
                    int t=find(group.begin(),group.end(),a[k])-group.begin();
                    z|=((mask>>t)&1)<<k;
                }
                int val=f.bit(f.tt(j),z)+2*f.bit(f.tt(j),z|(1<<data));
                if(p<0)p=val;
                if(val==p)continue;
                if(q<0)q=val;
                if(val!=q){ok=false;break;}
                ctrl|=Word(1)<<mask;
            }
            if(!ok||q<0)continue;
            int sel=-1,wire=-1;Word best=0;double limit=area(j)-.04;
            for(int phase=inv;phase>=0;phase--)for(int reverse:{0,1}){
                Word t=0,u=reverse?ctrl^f.full(size):ctrl;
                for(int i=0;i<4;i++){
                    int v=i^phase^(reverse*2);
                    t|=Word(f.bit(v&2?q:p,v&1))<<i;
                }
                auto it=f.lookup.find({2,t});
                if(it==f.lookup.end())continue;
                double x=it->second.m->area()+cost(u,size)/fan;
                if(phase)x-=.21;
                if(x<limit)sel=phase,wire=t,best=u,limit=x;
            }
            if(sel<0)continue;
            pair<V,Word> key{group,best};
            if(!shared.count(key))shared[key]=f.gate(best,group);
            if(shared[key]<0)continue;
            f.emit(f.lookup.at({2,wire}),{sel?in[0]:a[data],shared[key]},j);
            reduced++;
        }
        f.prune();
        cerr<<"Shared "<<shared.size()<<" qualifiers on "<<reduced<<" wires; merged "<<merged
            <<" inversions saving "<<start-d.area()<<endl;
    }
    void run(int rounds){
        if(!f.lookup.count({1,1}))return;
        int fan=setting("FOLD_CTRL",38);
        for(int pass=0;pass<rounds;pass++){
            double start=d.area();int count=0;
            STA s(d,f.lib);s.ideal=true;s.analyze(-1);
            for(auto it=s.order.rbegin();it!=s.order.rend();++it){
                int j=*it;
                auto a=f.args(j);
                if(a.empty()||a.size()>5||find(a.begin(),a.end(),-1)!=a.end())continue;
                if(!any_of(a.begin(),a.end(),[&](int x){return f.fo(x)>=fan;}))continue;
                auto &n=d.nets[j];
                if(n.clk||n.pins.size()<2||any_of(n.pins.begin()+1,n.pins.end(),
                    [&](Term t){return d.cells[t.i].io;}))continue;
                Plan best;
                findCut(j,a,area(j),0,best);
                if(best.gain<.048)continue;
                int b=f.gate(best.t,best.pins);
                if(b<0)continue;
                auto &pins=d.nets[j].pins;
                for(size_t k=1;k<pins.size();k++){
                    auto t=pins[k];
                    d.nets[b].pins.push_back(t);
                    d.cells[t.i].nets[t.p]=b;
                }
                pins.resize(1);count++;
            }
            f.prune();
            cerr<<"Folded control cones "<<count<<" saving "<<start-d.area()<<endl;
            if(!count)break;
            qualifier(fan);
        }
    }
};
