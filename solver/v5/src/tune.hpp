#pragma once
#include "remap.hpp"

// Match equivalent pin orders and strengths with a first-order model of
// load changes on the preceding level. Only accept pin permutations proved
// symmetric by a truth-table comparison over all assignments.
struct Tune:Remap {
    using Remap::Remap;
    map<Master*,vector<Item>> options;
    const vector<Item>& equivalents(int i,int out,Trees &tr){
        auto m=d.cells[i].m;
        auto [it,added]=options.try_emplace(m);
        auto &opts=it->second;
        if(!added)return opts;
        int n=fn.inputs[m].size();
        vector<int> perm(n);iota(perm.begin(),perm.end(),0);
        for(int k:{1,2,4,8}){
            Master* alt=tr.size(i,k);
            if(alt->drive!=k||!fn.truth.count(alt)||fn.inputs[alt].size()!=size_t(n))continue;
            do{
                bool ok=true;
                for(int b=0;b<(1<<n)&&ok;b++){
                    int addr=0;for(int r=0;r<n;r++)addr|=((b>>perm[r])&1)<<r;
                    ok=fn.bit(fn.truth[alt],addr)==fn.bit(fn.truth[m],b);
                }
                if(ok)opts.push_back({{alt,perm,alt->find(m->ports[out].name)},{}});
            }while(next_permutation(perm.begin(),perm.end()));
        }
        return opts;
    }
    int improve(int j,Trees &tr,double price,double threshold,bool fixed=false){
        auto out=d.nets[j].pins[0];
        auto &cell=d.cells[out.i];auto m=cell.m;
        vector<int> xs=fn.args(j);int n=xs.size();
        if(!n||n>6||set<int>(xs.begin(),xs.end()).size()!=xs.size()||*min_element(xs.begin(),xs.end())<0)return 0;
        Signal grad[6];
        double old[6];
        for(int a=0;a<n;a++){
            grad[a]=sensitivity(xs[a]);
            old[a]=m->ports[fn.inputs[m][a]].cap;
        }
        auto &t=sta.t[j];
        const Item *best=nullptr;
        double top=threshold;
        for(auto &opt:equivalents(out.i,out.p,tr)){
            auto &mat=opt.match;Master* alt=mat.m;
            if(fixed&&alt!=m)continue;
            Signal inputs[6];double penalty=0;
            for(int a=0;a<n;a++){
                int r=mat.perm[a];
                double dc=alt->ports[fn.inputs[alt][a]].cap-old[r];
                auto &u=sta.t[xs[r]];
                for(int p:{0,1}){
                    auto &v=inputs[a].edge[p];v=u.late[p];
                    double delta=grad[r].edge[p].a*dc;
                    v.a+=delta;
                    v.s=max(.001,v.s+grad[r].edge[p].s*dc);
                    if(d.nets[xs[r]].pins.size()>2)penalty=max(penalty,delta*.85);
                }
            }
            Signal value;int idx[10];
            for(int a=0;a<n;a++)idx[fn.inputs[alt][a]]=a;
            for(auto &arc:lib.arcs[alt][mat.output]){
                auto &x=inputs[idx[arc.input]];
                for(int p:{0,1})for(int q:{0,1}){
                    if(arc.sense&&(q==p)!=(arc.sense>0))continue;
                    auto &dest=value.edge[p];
                    double arrival=x.edge[q].a+arc.delay[p](x.edge[q].s,t.cap);
                    if(arrival>dest.a)dest={arrival,max(.001,arc.slew[p](x.edge[q].s,t.cap))};
                }
            }
            double gain=1e3;
            for(int p:{0,1}){
                auto &v=value.edge[p];
                double g=t.late[p].a-v.a-t.wire+.3*(t.late[p].s-v.s-.45*t.wire);
                gain=min(gain,g+.9*(t.setup[p]-t.slack));
            }
            gain-=price*max(0.,alt->area()-m->area())+penalty;
            if(gain>top){top=gain;best=&opt;}
        }
        if(!best)return 0;
        auto &mat=best->match;
        tr.change(out.i,mat.m);
        for(int a=0;a<n;a++){
            int j=xs[mat.perm[a]],p=fn.inputs[mat.m][a];
            for(auto &term:d.nets[j].pins)if(term.i==out.i)term.p=p;
            cell.nets[p]=j;
        }
        return 1;
    }
    void run(Trees &tr,int rounds){
        sta.skew.assign(d.cells.size(),.205);
        double before=d.area();
        for(int k=0;k<rounds;k++){
            sta.analyze(0);
            vector<int> queue=sta.order;
            stable_sort(queue.begin(),queue.end(),[&](int a,int b){return sta.t[a].slack<sta.t[b].slack;});
            int count=0;set<int> used;
            for(int j:queue){
                if(sta.t[j].slack>setting("TARGET_LATE",.015))break;
                if(d.nets[j].clk||used.count(j)||fn.fo(j)<1)continue;
                if(improve(j,tr,setting("PRICE",.0045),setting("INC",.0015))){
                    count++;for(int x:fn.args(j))used.insert(x);
                    for(auto t:d.nets[j].pins)if(!d.cells[t.i].io)for(int x:d.cells[t.i].nets)if(x>=0&&d.nets[x].pins[0].i==t.i)used.insert(x);
                }
            }
            cerr<<"Tuned "<<count<<" gates, area delta "<<d.area()-before<<endl;
            if(!count)break;
        }
    }

    // Revisit the pin orders with actual launch and capture clocks.
    // Restrict to the already placed master, and preserve hold floors.
    void finish(Trees &tr,int rounds){
        sta.ideal=false;
        sta.analyze(-1);
        if(sta.ends.empty()||sta.shorts.empty())return;
        const double margin=setting("PIN_MARGIN",.18);
        TimingGuard guard;
        guard.record(sta,margin,.14,.008,.006);
        double gain=setting("PIN_GAIN",.002);
        for(int k=0;k<rounds;k++){
            vector<pair<int,vector<int>>> undo;
            set<int> used;
            double before=sta.ends.front().slack;
            vector<int> queue=sta.order;
            stable_sort(queue.begin(),queue.end(),[&](int a,int b){return sta.t[a].slack<sta.t[b].slack;});
            for(int j:queue){
                if(sta.t[j].slack>margin)break;
                if(d.nets[j].clk||used.count(j)||fn.fo(j)<1)continue;
                int i=d.nets[j].pins[0].i;
                auto &c=d.cells[i];
                if(!fn.truth.count(c.m)||fn.inputs[c.m].size()<2)continue;
                auto pins=c.nets;
                if(improve(j,tr,0,gain,true)&&c.nets!=pins){
                    undo.emplace_back(i,move(pins));
                    for(int x:fn.args(j))used.insert(x);
                    for(auto t:d.nets[j].pins)if(!d.cells[t.i].io)
                        for(int x:d.cells[t.i].nets)if(x>=0&&d.nets[x].pins[0].i==t.i)used.insert(x);
                }
            }
            if(undo.empty())break;
            sta.analyze(-1);
            bool accept=sta.ends.front().slack>=before-.001&&guard.accepts(sta);
            cerr<<"Pin refinement "<<undo.size()<<" setup "<<sta.ends.front().slack
                <<" hold "<<sta.shorts.front().slack<<(accept?" accepted":" reverted")<<endl;
            if(accept)continue;
            // The inputs on each modified gate are distinct by construction.
            for(auto &[i,pins]:undo){
                auto &c=d.cells[i];
                for(int p:fn.inputs[c.m])
                    for(auto &t:d.nets[pins[p]].pins)if(t.i==i)t.p=p;
                c.nets=move(pins);
            }
            sta.analyze(-1);
            gain*=1.8;
        }
        d.report("refined");
    }
};
