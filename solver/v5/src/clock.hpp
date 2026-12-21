#pragma once
#include "trees.hpp"
// Build a spatial clock hierarchy bottom-up. Clustering uses pin capacitance
// as well as wire span, so a RAM clock does not count as a tiny FF input.
struct Clock {
    Trees &tr;
    Circuit &d;
    map<int,Master*> inv;
    Clock(Trees &t):tr(t),d(t.d){
        for(auto &[name,m]:d.lib)if(m.ports.size()==2&&m.ports[1].out&&
            m.func=="!"+m.ports[0].name&&!d.forbidden.count(name))inv[m.drive]=&m;
    }
    Pt center(const vector<Term>&v){
        Box b;for(auto t:v)b.add(d.pos(t));
        double mid=setting("MID",.33);
        return tr.median(v)*(1-mid)+b.center()*mid;
    }
    vector<vector<Term>> cluster(vector<Term> v,int k){
        auto groups=tr.split(v,k);
        if(k<=1)return groups;
        for(int it=0;it<int(setting("LLOYD",6));it++){
            vector<Pt> seeds;
            for(auto &g:groups)seeds.push_back(center(g));
            vector<int> nearest(v.size());
            vector<vector<Term>> next(k);
            vector<double> fill(k);
            vector<pair<double,int>> bids;
            for(int i=0;i<int(v.size());i++){
                double a=1e9,b=1e9;
                Pt p=d.pos(v[i]);
                for(int j=0;j<k;j++){
                    double cost=(p-seeds[j]).len();
                    if(cost<a)b=a,a=cost,nearest[i]=j;
                    else if(cost<b)b=cost;
                }
                bids.emplace_back(a-b,i);
            }
            sort(bids.begin(),bids.end());
            int lim=ceil(double(v.size())/k*setting("FLEX",1.28));
            for(auto [delta,i]:bids){
                int l=nearest[i];
                double best=1e20;
                Pt p=d.pos(v[i]);
                for(int j=0;j<k;j++)if(int(next[j].size())<lim){
                    double cost=(p-seeds[j]).len()+fill[j]*.45;
                    if(cost<best)best=cost,l=j;
                }
                next[l].push_back(v[i]);fill[l]+=d.port(v[i]).cap;
            }
            next.erase(remove_if(next.begin(),next.end(),[](auto &g){return g.empty();}),next.end());
            groups=move(next);k=groups.size();
        }
        return groups;
    }
    double load(const vector<Term>&g,Pt p){
        double cap=0,w=0;
        for(Term t:g)cap+=d.port(t).cap;
        for(auto [a,b]:d.mst(g))w+=(d.pos(g[a])-d.pos(g[b])).len();
        double dist=1e6;
        for(auto t:g)dist=min(dist,(d.pos(t)-p).len());
        return cap+.155*(.92*w+dist);
    }
#include "leaf.hpp"
    Term drive(const vector<Term>&g,int stage,Pt p,bool neg){
        double cap=load(g,p),limit=setting("CK_LOAD",13);
        int strength=2;
        while(cap>limit*strength&&strength<16)strength*=2;
        if(stage>=2)strength=max(strength,8);
        auto t=tr.buffer(g,strength,p,true);
        if(neg)d.cells[t.i].m=inv.at(strength);
        return t;
    }
    // Move upper levels toward the root to shorten the most capacitive branches.
    void balance(int root,int levels){
        auto &v=d.nets[root].pins;
        if(levels<=1)return;
        for(int k=1;k<int(v.size());k++){
            auto &c=d.cells[v[k].i];
            double t=levels>2?setting("TRUNK",.4):setting("LEAFSHIFT",.08);
            c.r=c.r*(1-t)+d.pos(v[0])*t;
            balance(c.nets[1],levels-1);
        }
    }
    // A handful of SRAMs can exceed the load of hundreds of nearby
    // register pins. Bound nominal leaf load using a rectilinear tree.
    int leaves(int j){
        auto &pins=d.nets[j].pins;
        int n=int(pins.size())-1;
        if(n<=0)return 0;
        int degree=max(2,int(setting("CLK_FO",26)));
        int byFanout=(n+degree-1)/degree;
        vector<Term> sinks(pins.begin()+1,pins.end());
        double cap=load(sinks,d.pos(pins[0]));
        double budget=setting("LEAF_CAP",135);
        int byLoad=min(n,int(ceil(cap/budget)));
        if(n<=7&&cap<1.5*budget)return 0;
        if(byLoad>byFanout)
            cerr<<"Clock "<<d.nets[j].name<<" load "<<cap<<" fF, leaves "
                <<byFanout<<" -> "<<byLoad<<"\n";
        return max(byFanout,byLoad);
    }
    void build(int j,int leaves){
        auto v=d.nets[j].pins;
        auto src=v.front();v.erase(v.begin());
        bool neg=setting("INVERT",1)&&inv.count(2)&&inv.count(4)&&inv.count(8)&&inv.count(16);
        int depth=1,up=max(2,int(setting("BRANCH",6)));
        for(int m=leaves;m>1;m=(m+up-1)/up)depth++;
        vector<int> leafIds;
        for(int level=0;level<depth;level++){
            int k=level?(int(v.size())+up-1)/up:leaves;
            vector<Term> u;
            auto groups=cluster(v,k);
            for(auto &g:groups){
                Pt p=center(g);
                // Bound the wire directly driven by a weak clock gate.
                if(k==1&&!d.cells[src.i].io){
                    Pt delta=p-d.pos(src);
                    p=d.pos(src)+delta*min(1.,setting("GATE_STUB",18)/max(1.,delta.len()));
                }
                if(level==0)leafIds.push_back(d.nets.size());
                u.push_back(drive(g,level,p,neg&&level<depth/2*2));
            }
            v=move(u);
        }
        v.insert(v.begin(),src);
        d.nets[j].pins=move(v);
        d.link();balance(d.cells[d.nets[j].pins.back().i].nets[1],depth);
        groupRegisters(leafIds,setting("JOIN",0));
    }
    void run(){
        int end=d.nets.size();
        for(int j=0;j<end;j++)if(d.nets[j].clk){
            int k=leaves(j);
            if(k)build(j,k);
        }
        tr.rename();d.link();d.report("clock tree");
    }
};
