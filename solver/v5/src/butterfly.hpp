#pragma once
#include "factor.hpp"
// Multiple independently decoded rows may share entire mux subtrees.
// Enumerate decoder bit orders and hash pairs of cofactors across all rows.
struct Butterfly:Factor {
    using Factor::Factor;
    using Node=array<int,3>;
    struct Tree {
        int base;
        map<Node,int> cache;
        vector<Node> nodes;
        vector<int> outputs;
        int mux(int a,int b,int x){
            Node v{a,b,x};
            if(a==b)return a;
            auto [it,added]=cache.emplace(v,base+nodes.size());
            if(added)nodes.push_back(v);
            return it->second;
        }
    };
    struct Function {int j;vector<int> ctrl,data;};
    void run(){
        map<vector<int>,vector<Function>> groups;
        map<vector<int>,pair<vector<int>,vector<int>>> decoded;
        int count=0,reduced=0,seen=0;
        double before=d.area();
        for(int j=0;j<int(d.nets.size());j++){
            auto v=args(j);if(v.size()!=4||tt(j)!=0x8000)continue;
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
            if(!decoded.count(sel)){
                vector<int> idx;auto cut=decode(sel,idx);decoded[sel]={cut,idx};
            }
            auto &[cut,idx]=decoded.at(sel);
            if(cut.empty())continue;
            Function f{j,cut,{}};for(int x:idx)f.data.push_back(row.at(x));
            groups[data].push_back(move(f));seen++;
        }
        for(auto &[data,rows]:groups){
            if(rows.size()<4)continue;
            set<int> used;
            for(auto &r:rows)for(int j:r.ctrl)used.insert(j);
            if(used.size()>6)continue;
            vector<int> seq(used.begin(),used.end());
            Tree best;
            do{
                Tree t{int(d.nets.size()),{},{},{}};
                for(auto &r:rows){
                    vector<int> v=r.data;
                    int mask=0;
                    for(int x:seq){
                        int k=find(r.ctrl.begin(),r.ctrl.end(),x)-r.ctrl.begin();
                        if(k>=3)continue;
                        mask|=1<<k;
                        for(int p=0;p<8;p++)if(!(p&mask))v[p]=t.mux(v[p],v[p|(1<<k)],x);
                    }
                    t.outputs.push_back(v[0]);
                }
                if(best.nodes.empty()||t.nodes.size()<best.nodes.size())best=move(t);
                if(best.nodes.size()==3*rows.size())break;
            }while(next_permutation(seq.begin(),seq.end()));
            if(best.nodes.size()>3*rows.size())continue;
            for(auto [a,b,x]:best.nodes)emit(lookup.at({3,202}),{a,b,x});
            for(int k=0;k<int(rows.size());k++)
                emit(lookup.at({1,1}),{best.outputs[k]},rows[k].j);
            vector<int> wires;for(auto &r:rows)wires.push_back(r.j);
            collapse(wires,setting("DEC_MUX",1),true);
            count++;reduced+=rows.size();
        }
        prune();cerr<<"Mux DAGs "<<count<<" rows "<<reduced<<" of "<<seen<<" area change "<<d.area()-before<<endl;
    }
};
