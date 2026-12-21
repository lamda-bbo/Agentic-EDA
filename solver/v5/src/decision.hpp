#pragma once
#include "factor.hpp"

// Defer a late shared decision. Compute each selected cone only as far
// as its cut points, with the decision fixed to both possible values.
// Merge at a boundary net and keep all other observations unchanged.
struct Decision {
    Factor &f;
    Circuit &d;
    STA sta;
    Decision(Factor& f):f(f),d(f.d),sta(d,f.lib){
        sta.wirecap=sta.wireR=0;
    }
    double at(int j)const{return max(sta.t[j].late[0].a,sta.t[j].late[1].a);}
    // Conditions on row inputs can reconverge near a common enable. Stop
    // there if the remaining logic is sufficiently shallow.
    vector<int> frontier(int pivot,int limit,double goal){
        vector<int> depth(d.nets.size()),dist(d.nets.size()),boundary(d.nets.size());
        depth[pivot]=1;
        int visits=0;
        for(int j:sta.order)if(j!=pivot){
            auto args=f.args(j);if(args.empty())continue;
            for(int x:args)if(x>=0&&depth[x])depth[j]=max(depth[j],depth[x]+1);
            if(!depth[j])continue;
            if(++visits>limit)return {};
            auto &pins=d.nets[j].pins;
            for(size_t i=1;i<pins.size();i++){
                auto &c=d.cells[pins[i].i];
                if(c.m->seq||c.io||!f.truth.count(c.m))boundary[j]=1;
            }
        }
        vector<int> roots;
        for(auto it=sta.order.rbegin();it!=sta.order.rend();it++){
            int j=*it;
            if(!depth[j]||j==pivot)continue;
            if(boundary[j])dist[j]=max(dist[j],1);
            // Keep dependencies outside the chosen cone below the split.
            if(!dist[j])continue;
            bool split=depth[j]+dist[j]>int(setting("DEC_DEPTH",10))&&
                    (dist[j]>=setting("DEC_TAIL",5)||depth[j]<=3||
                     f.fo(j)>=setting("DEC_FO",7));
            if(split&&depth[j]>=int(setting("DEC_MIN",4))&&sta.t[j].slack<goal){
                roots.push_back(j);
                continue;
            }
            for(int x:f.args(j))if(x>=0&&depth[x])dist[x]=max(dist[x],dist[j]+1);
        }
        return roots;
    }
    // Perform a simultaneous substitution. The new branches use only
    // original independent inputs and previously computed cofactors.
    bool apply(int pivot,const vector<int>& roots,int limit){
        if(roots.empty())return false;
        int n=d.nets.size();
        vector<char> keep(n),affected(n);
        vector<int> fixed(n,-1);
        fixed[pivot]=0;
        // The netlist may contain opposite phases of a control as
        // separate gates on identical inputs. Substitute both phases.
        auto xs=f.args(pivot);
        if(!xs.empty()){
            auto a=xs;sort(a.begin(),a.end());
            for(int j:sta.order)if(j!=pivot&&!d.nets[j].clk){
                auto v=f.args(j);
                if(v.size()!=a.size())continue;
                sort(v.begin(),v.end());if(v!=a)continue;
                int invert=-1;
                for(int k=0;k<(1<<a.size());k++){
                    map<int,int> values;
                    for(int b=0;b<int(a.size());b++)values[a[b]]=(k>>b)&1;
                    int phase=f.eval(j,values,1)^f.eval(pivot,values,1);
                    if(k==0)invert=phase;
                    else if(invert!=phase){invert=-1;break;}
                }
                fixed[j]=invert;
            }
        }
        for(int j:sta.order)if(fixed[j]>=0)affected[j]=1;
        for(int j:sta.order)if(j!=pivot){
            auto &c=d.cells[d.nets[j].pins[0].i];
            if(!c.io&&!c.m->seq&&f.truth.count(c.m))
                for(int p:f.inputs[c.m])if(c.nets[p]>=0&&affected[c.nets[p]])affected[j]=1;
        }
        for(int j:roots)keep[j]=1;
        int count=0;
        for(auto it=sta.order.rbegin();it!=sta.order.rend();it++){
            int j=*it;
            if(!keep[j]||fixed[j]>=0)continue;
            if(++count>limit)return false;
            for(int x:f.args(j))if(x>=0&&affected[x])keep[x]=1;
        }
        double before=d.area();
        vector<array<int,2>> cof(n);
        for(int j:sta.order)if(fixed[j]>=0)cof[j]={-1-fixed[j],-2+fixed[j]};
        map<pair<Word,vector<int>>,int> cache;
        auto build=[&](Word t,vector<int> args){
            auto key=make_pair(t,args);
            auto it=cache.find(key);
            if(it!=cache.end())return it->second;
            return cache[key]=f.gate(t,move(args));
        };
        for(int j:sta.order)if(keep[j]&&fixed[j]<0){
            auto args=f.args(j);
            if(args.empty()||*min_element(args.begin(),args.end())<0){f.prune();return false;}
            for(int b:{0,1}){
                auto v=args;
                for(int &x:v)if(affected[x])x=cof[x][b];
                cof[j][b]=build(f.tt(j),v);
            }
        }
        int changed=0;
        for(int j:roots){
            auto [a,b]=cof[j];
            int z=build(202,{a,b,pivot});
            if(z<0)continue;
            auto &pins=d.nets[j].pins;
            if(any_of(pins.begin()+1,pins.end(),[&](Term t){return d.cells[t.i].io;})){
                f.emit(f.lookup.at({1,2}),{z},j);
            }else{
                for(size_t i=1;i<pins.size();i++){
                    auto t=pins[i];d.nets[z].pins.push_back(t);d.cells[t.i].nets[t.p]=z;
                }
                pins.resize(1);
            }
            changed++;
        }
        f.prune();
        cerr<<"Decision "<<d.nets[pivot].name<<" cone "<<count<<" roots "<<changed<<" area "<<d.area()-before<<endl;
        return changed;
    }
    // Locate repeated uses of a high fanout condition on long paths, and
    // close the expansion where those branches reconverge.
    void internal(int rounds){
        set<int> tried;
        for(int r=0;r<rounds;r++){
            sta.analyze(-1);
            double goal=setting("DIV_GOAL",.34)*d.period;
            if(sta.ends.empty()||sta.ends[0].slack>=goal)break;
            vector<pair<double,int>> options;
            for(int j:sta.order){
                if(tried.count(j)||f.fo(j)<setting("DIV_MIN",9)||d.nets[j].clk||
                   sta.t[j].slack>goal||at(j)<setting("DIV_LATE",.21)*d.period||f.args(j).empty())continue;
                options.emplace_back(sta.t[j].slack-.02*log(f.fo(j)),j);
            }
            sort(options.begin(),options.end());
            vector<int> selected;
            double score=0;
            int pivot=-1,scanned=0;
            for(auto [slack,x]:options){
                if(++scanned>32)break;
                auto &pins=d.nets[x].pins;
                vector<unsigned long long> mask(d.nets.size());
                vector<int> dist(mask.size()),roots;
                double quality=0;
                for(size_t k=1;k<pins.size();k++){
                    auto [i,p]=pins[k];
                    auto &c=d.cells[i];
                    if(c.io||c.m->seq||!f.truth.count(c.m))continue;
                    for(int q=0;q<int(c.nets.size());q++)if(c.m->ports[q].out&&c.nets[q]>=0){
                        int j=c.nets[q];mask[j]|=1ULL<<(k%64);dist[j]=1;
                    }
                }
                int visited=0;
                for(int j:sta.order){
                    if(sta.t[j].slack>goal||j==x)continue;
                    auto &c=d.cells[d.nets[j].pins[0].i];
                    if(c.io||c.m->seq||!f.truth.count(c.m))continue;
                    for(int p:f.inputs[c.m]){
                        int y=c.nets[p];
                        if(y>=0&&mask[y]){
                            mask[j]|=mask[y];dist[j]=max(dist[j],dist[y]+1);
                        }
                    }
                    if(!mask[j])continue;
                    if(++visited>setting("DIV_VISIT",3200))break;
                    int spread=__builtin_popcountll(mask[j]);
                    if(spread<setting("DIV_SPREAD",5)||dist[j]<5)continue;
                    bool end=false;
                    for(auto p:d.nets[j].pins)if(d.cells[p.i].io||d.cells[p.i].m->seq)end=true;
                    if(!end&&f.fo(j)<setting("DIV_OUT",5))continue;
                    double gain=min(at(x)-.15,at(j)-at(x)-.06);
                    double value=(goal-sta.t[j].slack)*gain*sqrt(spread);
                    if(value<=0)continue;
                    if(roots.empty()||value>.15*quality){
                        roots.push_back(j);quality=max(quality,value);mask[j]=0;
                    }
                    if(int(roots.size())>=int(setting("DIV_ROWS",5)))break;
                }
                if(quality>score){selected=roots;pivot=x;score=quality;}
            }
            if(pivot<0)return;
            tried.insert(pivot);
            cerr<<"Expansion choice "<<d.nets[pivot].name<<" score "<<score<<" targets";
            for(int j:selected)cerr<<" "<<d.nets[j].name;
            cerr<<endl;
            apply(pivot,selected,setting("DIV_LIMIT",570));
        }
    }
    void inputs(){
        vector<int> pivots;
        for(int j=0;j<int(d.nets.size());j++)if(!d.nets[j].clk&&f.fo(j)>setting("PI_FAN",24)){
            auto &c=d.cells[d.nets[j].pins.front().i];
            if(c.io&&c.delay>d.period*.25)pivots.push_back(j);
        }
        for(int x:pivots){
            sta.analyze(-1);
            if(sta.t[x].slack>.10*d.period)continue;
            auto v=frontier(x,30000,setting("PI_SLACK",.32)*d.period);
            apply(x,v,setting("PI_LIMIT",12000));
        }
    }
};
