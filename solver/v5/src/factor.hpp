#pragma once
#include "prefix.hpp"
// Recognize parallel functions linear in their data pins, and compute
// shared control terms once. All truth tables use LEF input order.
struct Factor:Prefix {
    using Prefix::Prefix;
#include "decoders.hpp"
    vector<int> args(int j)const{
        if(j<0||d.nets[j].pins.empty())return {};
        auto &c=d.cells[d.nets[j].pins[0].i];
        if(c.io||c.m->seq||!truth.count(c.m)||!inputs.count(c.m))return {};
        vector<int> v;
        for(int p:inputs.at(c.m))v.push_back(c.nets[p]);
        return v;
    }
    Word tt(int j)const{return truth.at(d.cells[d.nets[j].pins[0].i].m);}
    int fo(int j)const{return d.nets[j].pins.size()-1;}
    int eval(int j,const map<int,int> &values,int depth)const{
        if(values.count(j))return values.at(j);
        if(!depth)return -1;
        auto v=args(j);
        if(v.empty())return -1;
        int k=0;
        for(int i=0;i<int(v.size());i++){
            int b=eval(v[i],values,depth-1);
            if(b<0)return -1;
            k|=b<<i;
        }
        return bit(tt(j),k);
    }
    // Check every input assignment to a local cut. The property tested is
    // f(d,c) = OR_i (d_i AND f(e_i,c)), where e_i is the i-th unit vector.
#include "predecode.hpp"
    void linear(){
        int limit=d.nets.size(),done=0;
        double before=d.area();
        map<pair<vector<int>,Word>,int> terms;
        for(int j=0;j<limit;j++){
            auto fan=args(j);
            if(fan.size()!=4)continue;
            set<int> data,controls;
            bool ok=true;
            for(int x:fan){
                auto pins=args(x);
                if(fo(x)!=1||pins.empty()){ok=false;break;}
                for(int l:pins){
                    if(fo(l)<20)data.insert(l);
                    else{
                        auto a=args(l);
                        if(a.size()==1&&tt(l)==1&&fo(a[0])>=20)l=a[0];
                        controls.insert(l);
                    }
                }
            }
            if(!ok||data.size()!=4||controls.empty()||controls.size()>5)continue;
            vector<int> dvec(data.begin(),data.end()),cvec(controls.begin(),controls.end());
            vector<Word> coef(4);
            map<int,int> tie;
            for(int c=0;c<(1<<cvec.size())&&ok;c++){
                for(int b=0;b<int(cvec.size());b++)tie[cvec[b]]=(c>>b)&1;
                int ones=0;
                for(int r=0;r<16;r++){
                    for(int b=0;b<4;b++)tie[dvec[b]]=(r>>b)&1;
                    int value=eval(j,tie,3);
                    if(!(r&(r-1))&&value)ones|=r;
                    if(value!=int(bool(r&ones))){ok=false;break;}
                }
                for(int b=0;b<4;b++)if(ones>>b&1)coef[b]|=Word(1)<<c;
            }
            if(!ok)continue;
            for(Word q:coef)if(!q||q==full(cvec.size()))ok=false;
            if(!ok)continue;
            vector<pair<int,int>> pairs;
            for(int b=0;b<4;b++){
                auto key=make_pair(cvec,coef[b]);
                if(!terms.count(key))terms[key]=gate(coef[b],cvec);
                pairs.emplace_back(terms.at(key),dvec[b]);
                linearForms[j][terms.at(key)]=dvec[b];
            }
            sort(pairs.begin(),pairs.end());
            vector<int> prod;
            for(int b:{0,2})prod.push_back(gate(0x0777,{pairs[b].first,pairs[b].second,pairs[b+1].first,pairs[b+1].second}));
            emit(lookup.at({2,7}),prod,j);
            done++;
        }
        prune();
        cerr<<"Shared-control reductions "<<done<<" control terms "<<terms.size()<<" area change "<<d.area()-before<<endl;
    }
    // Find a binary cut of a decoded selector. Require exact one-hot
    // coverage for every valuation of the cut, without assuming don't-cares.
    vector<int> decode(const vector<int>&sel,vector<int>&index)const{
        set<int> pool;
        function<void(int,int)> expand=[&](int j,int depth){
            if(!depth)return;
            for(int v:args(j)){
                pool.insert(v);
                expand(v,depth-1);
            }
        };
        for(int x:sel)expand(x,3);
        if(pool.size()>32)return {};
        for(int a:pool)for(int b:pool)if(a<b)for(int c:pool)if(b<c){
            index.clear();
            for(int r=0;r<8;r++){
                map<int,int> fixed={{a,r&1},{b,(r>>1)&1},{c,(r>>2)&1}};
                int idx=-1;
                for(int x:sel){
                    int val=eval(x,fixed,4);
                    if(val<0||(val&&idx!=-1)){idx=-1;break;}
                    if(val)idx=x;
                }
                if(idx<0)break;
                index.push_back(idx);
            }
            if(set<int>(index.begin(),index.end()).size()==8)return {a,b,c};
        }
        return {};
    }
    // Factor a permutation network into three binary stages. A stage is
    // admissible only when its two cofactors select the same predecessor rows
    // for every setting of all previous stage inputs.
    using Row=pair<int,map<int,int>>;
    bool factor(vector<Row> &rows,const vector<int>&cut,const vector<int>&idx){
        int width=rows.size();if(width!=8)return false;
        vector<int> order={0,1,2};
        do{
            int prev=0;
            vector<vector<int>> shuf;
            for(int bit:order){
                vector<int> stage;
                for(auto &[j,row]:rows){
                    for(int k=0;k<width;k++){
                        bool same=true;
                        for(int r=0;r<8;r++)if((r&prev)==r){
                            if(row.at(idx[r|(1<<bit)])!=rows[k].second.at(idx[r])){same=false;break;}
                        }
                        if(same){stage.push_back(k);break;}
                    }
                }
                if(int(stage.size())!=width)break;
                shuf.push_back(move(stage));prev|=1<<bit;
            }
            if(shuf.size()!=3)continue;
            vector<int> val;
            for(auto &[j,row]:rows)val.push_back(row.at(idx[0]));
            for(int step=0;step<3;step++){
                auto before=val;
                for(int i=0;i<width;i++){
                    int a=before[i],b=before[shuf[step][i]];
                    val[i]=emit(lookup.at({3,202}),{a,b,cut[order[step]]},step==2?rows[i].first:-1);
                }
            }
            collapse(val,setting("DEC_PERM",0),false);
            return true;
        
        }while(next_permutation(order.begin(),order.end()));
        return false;
    }
    void permutations(){
        map<pair<vector<int>,vector<int>>,vector<Row>> blocks;
        for(int j=0;j<int(d.nets.size());j++){
            auto v=args(j);if(v.size()!=4||tt(j)!=0x7fff)continue;
            map<int,int> row;
            for(int x:v){
                auto terms=args(x);
                if(terms.size()!=4||fo(x)>1||tt(x)!=0x0777)break;
                for(int b:{0,2}){
                    int p=terms[b],q=terms[b+1];
                    if(fo(p)<fo(q))swap(p,q);
                    if(fo(p)>16&&fo(q)<=16)row[p]=q;
                }
            }
            if(row.size()!=8)continue;
            vector<int> sel,data;
            for(auto [p,q]:row){sel.push_back(p);data.push_back(q);}
            sort(data.begin(),data.end());
            blocks[{sel,data}].push_back({j,row});
        }
        double before=d.area();
        map<vector<int>,pair<vector<int>,vector<int>>> decoded;
        int done=0;
        for(auto &[key,rows]:blocks)if(rows.size()==8){
            auto &sel=key.first;
            if(!decoded.count(sel)){
                vector<int> idx;auto cut=decode(sel,idx);
                decoded[sel]={cut,idx};
            }
            auto &[cut,idx]=decoded.at(sel);
            if(!cut.empty())done+=factor(rows,cut,idx);
        }
        prune();cerr<<"Permutation networks "<<done<<" of "<<blocks.size()<<" area change "<<d.area()-before<<endl;
    }
};
