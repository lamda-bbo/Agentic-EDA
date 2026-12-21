#pragma once
#include "columns.hpp"
#include "select.hpp"

// Enumerate all valuations of a small, possibly redundant decoder cut.
// For each valuation require the entire read tree to reduce to a
// positive data literal or zero. In particular the two outputs of a
// register are independent at this cut.
struct ReadTable:SelectTrees {
    using Bits=bitset<256>;
    struct Tree {V gates,code,data; double area=0;};
    vector<V> inputs;
    vector<int> slot;
    vector<char> bad;
    map<pair<V,string>,int> masks;
    ReadTable(Factor &f,int fan):SelectTrees(f,fan),inputs(d.nets.size()),slot(inputs.size()),bad(inputs.size()){}
    bool collect(Tree &p,int j,int depth){
        if(j<0||depth>17||p.data.size()>8||p.gates.size()>22)return false;
        if(depth&&f.fo(j)>=fan){
            if(bad[j])return false;
            for(int x:inputs[j])if(find(p.code.begin(),p.code.end(),x)==p.code.end())p.code.push_back(x);
            return p.code.size()<=8;
        }
        auto v=f.args(j);
        if(v.empty()||(depth&&f.fo(j)>1&&v.size()!=1)){
            p.data.push_back(j);return true;
        }
        for(int a:v)if(!collect(p,a,depth+1))return false;
        p.gates.push_back(j);
        if(!depth||f.fo(j)==1)p.area+=d.cells[d.nets[j].pins.front().i].m->area();
        return true;
    }
    // Simplification in the literal DAG is exact. Failure to recognize
    // a valid literal merely rejects that candidate.
    bool table(Tree &p,vector<Bits> &decode){
        sort(p.code.begin(),p.code.end());
        sort(p.data.begin(),p.data.end());
        if(adjacent_find(p.data.begin(),p.data.end())!=p.data.end())return false;
        for(int a:p.code)if(binary_search(p.data.begin(),p.data.end(),a))return false;
        V control;
        set<int> marked;
        bool stale=false;
        function<void(int)> dfs=[&](int j){
            if(j<0||j>=int(slot.size())){stale=true;return;}
            if(!marked.insert(j).second||binary_search(p.code.begin(),p.code.end(),j))return;
            for(int x:f.args(j))dfs(x);
            control.push_back(j);
        };
        for(int j:p.gates)for(int x:f.args(j))if(f.fo(x)>=fan)dfs(x);
        if(stale||control.size()>60)return false;
        for(int j:p.gates)for(int x:f.args(j))if(x<0||x>=int(slot.size()))return false;
        int n=p.data.size();
        for(int k=0;k<n;k++)slot[p.data[k]]=2*k+2;
        decode.resize(n);
        BooleanDag dag(f,{});
        dag.nodes.resize(n+1);
        for(int b=0;b<(1<<p.code.size());b++){
            for(int k=0;k<int(p.code.size());k++)slot[p.code[k]]=b>>k&1;
            for(int x:control){
                int t=0;
                auto a=f.args(x);
                for(int i=0;i<int(a.size());i++)t|=slot[a[i]]<<i;
                slot[x]=f.bit(f.tt(x),t);
            }
            for(int x:p.gates){
                V a=f.args(x);
                for(int &y:a)y=slot[y];
                slot[x]=dag.make(f.tt(x),a);
            }
            int y=slot[p.gates.back()];
            if((y&1)||y>2*n)return false;
            if(y)decode[y/2-1].set(b);
        }
        return all_of(decode.begin(),decode.end(),[](auto &v){return v.any();});
    }
    // Greedily enlarge on-set cubes. Only absorb a don't-care variable
    // if every newly covered assignment still selects this exact bit.
    int synth(const V &code,Bits bits){
        auto key=make_pair(code,bits.to_string());
        if(masks.count(key))return masks[key];
        int n=code.size();
        Bits left=bits;
        V out;
        while(left.any()){
            int b=0;while(!left[b])b++;
            int best=-1;Bits chosen;int free=0;
            for(int order=0;order<n;order++){
                int skip=0;Bits covered;covered.set(b);
                for(int t=0;t<n;t++){
                    int i=(t+order)%n;
                    Bits w=covered|(b>>i&1?covered>>(1<<i):covered<<(1<<i));
                    if((w&~bits).none())covered=w,skip|=1<<i;
                }
                int score=12*(covered&left).count()+__builtin_popcount(skip);
                if(score>best)best=score,free=skip,chosen=covered;
            }
            V factors;
            for(int i=0;i<n;i++)if(!(free>>i&1))factors.push_back(b>>i&1?code[i]:make(1,{code[i]}));
            out.push_back(reduce(factors,true));left&=~chosen;
        }
        return masks[key]=reduce(out,false);
    }
    void run(){
        STA s(d,f.lib);s.ideal=true;s.wirecap=s.wireR=0;s.analyze(-1);
        map<pair<V,int>,vector<Tree>> groups;
        for(int j:s.order){
            V u=f.args(j);
            if(u.empty())inputs[j]={j};
            for(int x:u){
                if(x<0||bad[x]){bad[j]=1;break;}
                for(int a:inputs[x])if(find(inputs[j].begin(),inputs[j].end(),a)==inputs[j].end())
                    inputs[j].push_back(a);
                if(inputs[j].size()>8){bad[j]=1;break;}
            }
            if(!bad[j]||f.fo(j)<1||d.nets[j].clk)continue;
            Tree p;
            if(!collect(p,j,0)||p.code.size()<2||p.data.size()<4||p.data.size()>8||
                p.area<1.13*p.data.size())continue;
            sort(p.code.begin(),p.code.end());
            groups[{p.code,-int(p.data.size())}].push_back(move(p));
        }
        double start=d.area();
        set<int> used;
        for(auto &[k,trees]:groups){
            if(trees.size()<14)continue;
            int count=0;
            for(auto &p:trees){
                if(any_of(p.gates.begin(),p.gates.end(),[&](int j){return used.count(j);}))continue;
                vector<Bits> bits;
                if(!table(p,bits))continue;
                vector<pair<int,int>> data;
                for(int i=0;i<int(bits.size());i++)data.emplace_back(synth(p.code,bits[i]),p.data[i]);
                sort(data.begin(),data.end());
                V partial;
                for(int i=0;i<int(data.size());){
                    V a;
                    while(i<int(data.size())&&a.size()<4){
                        auto [sel,x]=data[i++];a.push_back(sel);a.push_back(x);
                    }
                    partial.push_back(make(a.size()==4?0x0777:7,a));
                }
                int n=partial.size();
                f.emit(f.lookup.at({n,(Word(1)<<((1<<n)-1))-1}),partial,p.gates.back());
                used.insert(p.gates.begin(),p.gates.end());count++;
            }
            if(count)cerr<<"Decoded reads "<<count<<" width "<<-k.second<<" control pins "<<k.first.size()<<endl;
        }
        f.prune();
        cerr<<"Shared decoder masks "<<masks.size()<<" area saved "<<start-d.area()<<endl;
    }
};
