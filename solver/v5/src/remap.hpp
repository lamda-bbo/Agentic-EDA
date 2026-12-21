#pragma once
#include "factor.hpp"
#include "trees.hpp"

// Bounded Boolean-cut remapping. Enumerate disjoint-support decompositions
// and match both phases against actual library truth tables.
struct Remap {
    using Match=Prefix::Match;
    using Key=Prefix::Key;
    struct Item {
        Match match;
        vector<int> args;
    };
    struct Plan {Item top,sub,second{};};
    bool paired=false;
    struct Cut {vector<int> internal,leaves;};
    struct Signal {Time edge[2];};
    struct Choice {double gain=0;Plan plan;vector<int> leaves;};
    Factor &fn;
    Circuit &d;
    Library &lib;
    STA sta;
    map<Key,vector<Plan>> cache;
    Remap(Factor &fn):fn(fn),d(fn.d),lib(fn.lib),sta(d,lib){sta.ideal=true;}
    vector<Item> matches(vector<int> vars,Word w){
        auto it=fn.lookup.find({int(vars.size()),w});
        if(it==fn.lookup.end())return {};
        auto mat=it->second;
        vector<Item> v;
        string base=mat.m->base;
        for(int k:{1,2,4}){
            string name=base+"_X"+to_string(k);
            auto p=d.lib.find(name);if(p==d.lib.end())continue;
            Master *m=&p->second;
            if(!fn.truth.count(m)||fn.truth[m]!=fn.truth[it->second.m]||m->ports.size()!=it->second.m->ports.size())continue;
            Match a=it->second;a.m=m;
            a.output=m->find(it->second.m->ports[a.output].name);
            v.push_back({a,vars});
        }
        return v;
    }
    vector<Plan> &plans(int n,Word truth){
        auto [it,added]=cache.try_emplace({n,truth});
        auto &v=it->second;
        if(!added)return v;
        vector<int> all(n);iota(all.begin(),all.end(),0);
        for(auto &m:matches(all,truth))v.push_back({m,{}});
        for(int mask=1;mask<(1<<n)-1;mask++){
            vector<int> a,b;
            for(int i=0;i<n;i++)(mask>>i&1?a:b).push_back(i);
            if(a.size()>4||b.size()>5)continue;
            auto spread=[](int x,const vector<int>&a){
                int k=0;for(int i=0;i<int(a.size());i++)k|=((x>>i)&1)<<a[i];return k;
            };
            Word f=0,g0=0,g1=0;bool two=false,ok=true;
            // Each distinct column in the partition is a cofactor. A one-bit
            // intermediate can distinguish at most two different cofactors.
            for(int i=0;i<(1<<a.size());i++){
                Word w=0;
                for(int j=0;j<(1<<b.size());j++)
                    w|=Word(Prefix::bit(truth,spread(i,a)|spread(j,b)))<<j;
                if(!i)g0=w;
                if(w!=g0){
                    if(two&&w!=g1){ok=false;break;}
                    g1=w;two=true;f|=Word(1)<<i;
                }
            }
            if(!ok||!two)continue;
            // When both partitions have just two distinct cofactors,
            // each can be reduced to one bit. Try all intermediate phases
            // and both child drive strengths under a two-input root.
            if(paired&&(mask&1)&&a.size()>=2&&b.size()>=2&&b.size()<=4){
                int code=-1,other=-1;
                Word h=0;
                bool valid=true;
                for(int j=0;j<(1<<b.size());j++){
                    int pair=Prefix::bit(g0,j)+2*Prefix::bit(g1,j);
                    if(!j)code=pair;
                    if(pair==code)continue;
                    if(other<0)other=pair;
                    if(pair!=other){valid=false;break;}
                    h|=Word(1)<<j;
                }
                if(valid&&other>=0)for(int phase=0;phase<4;phase++){
                    Word root=0;
                    for(int row=0;row<4;row++)
                        root|=Word(((row&2?other:code)>>(row&1))&1)<<(row^phase);
                    auto left=matches(a,phase&1?Prefix::full(a.size())^f:f);
                    auto right=matches(b,phase&2?Prefix::full(b.size())^h:h);
                    for(auto &m:matches({n,n+1},root))
                        for(auto &l:left)for(auto &r:right)v.push_back({m,l,r});
                }
            }
            int shift=1<<b.size();b.push_back(n);
            for(int phase:{0,1}){
                Word inner=phase?Prefix::full(a.size())^f:f;
                if(a.size()==1&&inner==2)continue;
                Word outer=phase?(g1|(g0<<shift)):(g0|(g1<<shift));
                auto top=matches(b,outer),sub=matches(a,inner);
                for(auto &t:top)for(auto &s:sub)v.push_back({t,s});
            }
        }
        return v;
    }
    // Local linear load sensitivity for the immediate fanin gates.
    Signal sensitivity(int j){
        Signal r;
        auto &m=sta.t[j];auto src=d.nets[j].pins[0];auto &c=d.cells[src.i];
        for(int p:{0,1}){
            auto &s=r.edge[p];s.a=s.s=0;
            if(c.io||m.late[p].prev<0)continue;
            int a=m.late[p].prev;double slew=sta.t[a/2].late[a%2].s;
            for(auto &arc:lib.arcs[c.m][src.p])if(c.nets[arc.input]==a/2){
                s.a=arc.delay[p](slew,m.cap+1)-arc.delay[p](slew,m.cap);
                s.s=arc.slew[p](slew,m.cap+1)-arc.slew[p](slew,m.cap);break;
            }
        }
        return r;
    }
    template<class F>void terminals(const Item &item,F f){
        auto &m=item.match;
        for(int k=0;k<int(m.perm.size());k++)
            f(fn.inputs.at(m.m)[k],item.args[m.perm[k]]);
    }
    Signal forward(const Item &item,Signal *inputs,double cap){
        Signal out;auto &mat=item.match;
        int idx[10];
        terminals(item,[&](int p,int i){idx[p]=i;});
        for(auto &a:lib.arcs[mat.m][mat.output]){
            auto &s=inputs[idx[a.input]];
            for(int p:{0,1})for(int q:{0,1}){
                if(a.sense&&(q==p)!=(a.sense>0))continue;
                auto &t=s.edge[q];double v=t.a+a.delay[p](t.s,cap);
                if(v>out.edge[p].a)out.edge[p]={v,max(.001,a.slew[p](t.s,cap))};
            }
        }
        return out;
    }
    void measure(int j,Cut &cut,Choice &best){
        int n=cut.leaves.size();
        if(n<2||n>6)return;
        map<int,Word> bits;
        double oldcap[7]={},oldarea=0;
        Signal grad[7];
        for(int k=0;k<n;k++){
            int x=cut.leaves[k];grad[k]=sensitivity(x);
            Word w=0;for(int b=0;b<(1<<n);b++)if(b>>k&1)w|=Word(1)<<b;
            bits[x]=w;
        }
        for(auto it=cut.internal.rbegin();it!=cut.internal.rend();it++){
            int k=*it;auto &c=d.cells[d.nets[k].pins[0].i];
            oldarea+=c.m->area();
            vector<Word> args;
            for(int p:fn.inputs.at(c.m)){
                int l=c.nets[p];if(!bits.count(l))return;
                auto z=find(cut.leaves.begin(),cut.leaves.end(),l);
                if(z!=cut.leaves.end())oldcap[z-cut.leaves.begin()]+=c.m->ports[p].cap;
                args.push_back(bits[l]);
            }
            Word value=0,w=fn.truth[c.m];
            for(int r=0;r<(1<<args.size());r++)if(w>>r&1){
                Word a=Prefix::full(n);
                for(int l=0;l<int(args.size());l++)a&=r>>l&1?args[l]:~args[l];
                value|=a;
            }
            bits[k]=value;
        }
        auto &m=sta.t[j];
        for(auto &plan:plans(n,bits[j])){
            double cap[8]={},area=0;
            for(auto item:{&plan.top,&plan.sub,&plan.second})if(item->match.m){
                terminals(*item,[&](int p,int i){cap[i]+=item->match.m->ports[p].cap;});
                area+=item->match.m->area();
            }
            Signal sig[8];
            double penalty=0;
            for(int k=0;k<n;k++){
                int l=cut.leaves[k];
                auto &v=sta.t[l];
                double dc=cap[k]-oldcap[k];
                if(cut.internal.size()>1)dc+=.12;
                for(int p:{0,1}){
                    auto &u=sig[k].edge[p];u=v.late[p];
                    u.a+=grad[k].edge[p].a*dc;
                    u.s=max(.001,u.s+grad[k].edge[p].s*dc);
                    if(dc>0&&d.nets[l].pins.size()>2)
                        penalty=max(penalty,grad[k].edge[p].a*dc*.6);
                }
            }
            if(plan.sub.match.m)sig[n]=forward(plan.sub,sig,cap[n]+.95);
            if(plan.second.match.m)sig[n+1]=forward(plan.second,sig,cap[n+1]+.95);
            Signal out=forward(plan.top,sig,m.cap);
            double gain=1e6;
            for(int p:{0,1}){
                auto &v=out.edge[p];
                double adj=m.late[p].a-v.a-m.wire+.24*(m.late[p].s-v.s-m.wire*.45);
                gain=min(gain,adj+.8*(m.setup[p]-m.slack));
            }
            gain-=penalty+setting("AREA_COST",.003)*(area-oldarea);
            if(gain>best.gain)best={gain,plan,cut.leaves};
        }
    }
    void cuts(int j,Cut cut,Choice &best){
        measure(j,cut,best);
        if(cut.internal.size()>=3||cut.leaves.size()>6)return;
        for(int x:cut.leaves){
            auto in=fn.args(x);
            if(d.nets[x].clk)continue;
            if(fn.fo(x)>1||in.empty())continue;
            auto next=cut;next.internal.push_back(x);
            set<int> a(cut.leaves.begin(),cut.leaves.end());a.erase(x);
            a.insert(in.begin(),in.end());if(a.count(-1))continue;
            next.leaves.assign(a.begin(),a.end());
            cuts(j,next,best);
        }
    }
    void apply(int j,Choice &best){
        auto origin=d.pos(d.nets[j].pins[0]);
        auto build=[&](Item &a,int out){
            vector<int> v;for(int k:a.args)v.push_back(best.leaves[k]);
            int x=fn.emit(a.match,v,out);
            d.cells[d.nets[x].pins[0].i].r=origin;
            return x;
        };
        if(best.plan.sub.match.m)best.leaves.push_back(build(best.plan.sub,-1));
        if(best.plan.second.match.m)best.leaves.push_back(build(best.plan.second,-1));
        build(best.plan.top,j);
    }
    void run(int rounds,bool postClock=false){
        paired=postClock;
        if(postClock)sta.ideal=false;
        double limit=postClock?setting("CUT_MARGIN",.16):setting("REMAP_MARGIN",-.05);
        double gain=postClock?setting("CUT_GAIN",.014):setting("MIN_SAVE",.009);
        for(int r=0;r<rounds;r++){
            sta.analyze(0);
            int changes=0;vector<pair<int,Choice>> batch;
            set<int> locked;
            vector<int> queue=sta.order;
            stable_sort(queue.begin(),queue.end(),[&](int a,int b){return sta.t[a].slack<sta.t[b].slack;});
            for(int j:queue){
                if(sta.t[j].slack>limit)break;
                if(locked.count(j)||d.nets[j].clk||fn.fo(j)<1)continue;
                auto v=fn.args(j);if(v.empty())continue;
                if(postClock&&int(v.size())<setting("WIDE",5))continue;
                set<int> leaves(v.begin(),v.end());
                if(leaves.count(-1))continue;
                Choice best;cuts(j,{{j},{leaves.begin(),leaves.end()}},best);
                if(best.gain<gain)continue;
                batch.emplace_back(j,best);changes++;
                locked.insert(j);
                for(int k:v)locked.insert(k);
                for(int k:best.leaves)locked.insert(k);
            }
            for(auto &[j,best]:batch)apply(j,best);
            fn.prune();
            cerr<<"Mapped "<<changes<<" gates area "<<d.area()<<endl;
            if(!changes)break;
        }
    }
};
