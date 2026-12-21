#pragma once
#include "factor.hpp"

// Extract parallel masked data functions from disjoint fanout-free cones.
// A local reduced ordered decision diagram enumerates every control
// cofactor symbolically. Only accept ORs of literals with consistent data
// polarity. The constant-one case is an explicit shared extra term.
struct Masked {
    Factor &f;
    Circuit &d;
    struct BDD {
        struct Node{int x,l,h;};
        vector<Node> nodes{{100,0,0},{100,1,1}};
        map<array<int,3>,int> unique;
        map<pair<Word,vector<int>>,int> memo;
        int join(int x,int l,int h){
            if(l==h)return l;
            if(nodes.size()>2400)throw overflow_error("Wide cone");
            auto [it,newnode]=unique.emplace(array<int,3>{x,l,h},nodes.size());
            if(newnode)nodes.push_back({x,l,h});
            return it->second;
        }
        int build(Word t,vector<int> args){
            int x=100,k=0;
            for(int i=0;i<int(args.size());i++){
                x=min(x,nodes[args[i]].x);k|=(args[i]==1)<<i;
            }
            if(x==100)return Prefix::bit(t,k);
            auto [it,fresh]=memo.emplace(make_pair(t,args),-1);
            if(fresh){
                auto b=args;
                for(int i=0;i<int(args.size());i++){
                    auto v=nodes[args[i]];
                    if(v.x==x)args[i]=v.l,b[i]=v.h;
                }
                int l=build(t,args),h=build(t,b);
                it->second=join(x,l,h);
            }
            return it->second;
        }
    };
    using Args=vector<int>;
    struct Lane{
        int root;
        double area;
        Args data;
        // Negative index is the complemented phase, encoded by ~.
        bool invert;
    };
    using Truth=vector<Word>;
    using Key=tuple<Args,vector<Truth>,bool>;
    map<Key,vector<Lane>> groups;
    int fan;
    bool phases=setting("POLARITY",0);
    Masked(Factor& f):f(f),d(f.d),fan(setting("MASK_FAN",20)){}
    void scan(int j){
        if(d.nets[j].clk||f.fo(j)<1)return;
        auto &pins=d.nets[j].pins;
        if(any_of(pins.begin(),pins.end(),[&](Term p){return d.cells[p.i].io;}))return;
        if(pins.size()==2&& !d.cells[pins[1].i].m->seq&&f.truth.count(d.cells[pins[1].i].m))return;
        set<int> ctrl,data;
        Args internal;
        double area=0;
        function<bool(int,int)> collect=[&](int x,int depth){
            if(x<0||depth>12||d.nets[x].clk)return false;
            if(x!=j&&f.fo(x)>=fan){
                // Normalize a control and its explicit inverter to one
                // variable, without assuming complementary state outputs.
                if(phases){
                    auto in=f.args(x);
                    if(in.size()==1&&in[0]>=0&&f.tt(x)==1&&f.fo(in[0])>=fan){
                        ctrl.insert(in[0]);internal.push_back(x);
                        return ctrl.size()<=10;
                    }
                }
                ctrl.insert(x);return ctrl.size()<=10;
            }
            auto v=f.args(x);
            if((x!=j&&f.fo(x)>1)||v.empty()){
                data.insert(x);return data.size()<=10;
            }
            for(int a:v)if(!collect(a,depth+1))return false;
            internal.push_back(x);
            area+=d.cells[d.nets[x].pins[0].i].m->area();
            return internal.size()<=22;
        };
        if(!collect(j,0)||internal.size()<2||ctrl.empty()||data.empty())return;
        int nc=ctrl.size();
        Args c(ctrl.begin(),ctrl.end()),a(data.begin(),data.end());
        BDD b;
        map<int,int> id;
        int count=0;
        for(int x:c)id[x]=b.join(count++,0,1);
        for(int x:a)id[x]=b.join(count++,0,1);
        for(int x:internal){
            auto v=f.args(x);for(int &z:v)z=id.at(z);
            id[x]=b.build(f.tt(x),v);
        }
        int root=id.at(j);
        for(int invert:{0,1}){
            // Memoize the data function at each leaf of the controller.
            map<int,int> support;
            Args polarity(a.size(),-1);
            bool ok=true;
            vector<Truth> functions(a.size()+1,Truth(((1<<nc)+63)/64));
            for(int r=0;r<(1<<nc);r++){
                int y=root;
                while(b.nodes[y].x<nc){
                    auto v=b.nodes[y];y=(r>>v.x)&1?v.h:v.l;
                }
                if(!support.count(y)){
                    int z=y,mask=0;
                    if(y==(1^invert))mask=1<<a.size();
                    else{
                        while(z>1){
                            auto v=b.nodes[z];int p=v.x-nc;
                            int phase=(v.l==(1^invert));
                            if(!phase&&v.h!=(1^invert)){ok=false;break;}
                            if(polarity[p]>=0&&polarity[p]!=phase){ok=false;break;}
                            polarity[p]=phase;mask|=1<<p;z=phase?v.h:v.l;
                        }
                        if(!ok||z!=invert){ok=false;break;}
                    }
                    support[y]=mask;
                }
                for(int bits=support[y];bits;bits&=bits-1)
                    functions[__builtin_ctz(bits)][r/64]|=Word(1)<<(r%64);
            }
            if(!ok)continue;
            vector<pair<Truth,int>> terms;
            for(int k=0;k<int(a.size());k++)if(polarity[k]>=0)
                terms.emplace_back(functions[k],polarity[k]?~a[k]:a[k]);
            if(terms.empty())continue;
            sort(terms.begin(),terms.end());
            Args dataPins;
            vector<Truth> enables{functions.back()};
            for(auto &[fn,p]:terms){enables.push_back(fn);dataPins.push_back(p);}
            groups[{c,enables,bool(invert)}].push_back({j,area,dataPins,bool(invert)});
            return;
        }
    }
    int control(Args v,Truth t){
        if(v.size()<=6)return f.gate(t[0],v);
        int x=v.back();v.pop_back();
        Truth s(t.begin()+t.size()/2,t.end());t.resize(t.size()/2);
        if(s==t)return control(v,t);
        int l=control(v,t),h=control(v,s);
        return f.gate(202,{l,h,x});
    }
    int output(Args a,const Args& control,bool invert){
        for(int& j:a)if(j<0)j=f.gate(1,{~j});
        Args v;
        for(int k=0;k<int(a.size());k+=2){
            if(k+1<int(a.size()))v.push_back(f.gate(0x0777,{a[k],control[k+1],a[k+1],control[k+2]}));
            else v.push_back(f.gate(7,{a[k],control[k+1]}));
        }
        if(control[0]!=-1)v.push_back(f.gate(1,{control[0]}));
        while(v.size()>4){
            int x=f.gate(32768,Args(v.end()-4,v.end()));
            v.resize(v.size()-4);v.push_back(x);
        }
        if(v.size()==1)return invert?v[0]:f.gate(1,v);
        Word code=Word(1)<<((1<<v.size())-1);
        return f.gate(invert?code:code-1,v);
    }
    void run(){
        for(int j=0;j<int(d.nets.size());j++){
            try{scan(j);}catch(const overflow_error&){}
        }
        double before=d.area();int total=0;
        vector<pair<int,int>> changes;
        for(auto &[key,rows]:groups){
            if(int(rows.size())<int(setting("MASK_MIN",10)))continue;
            auto &[c,fs,invert]=key;
            size_t first=d.cells.size();
            Args controls;
            for(auto &t:fs)controls.push_back(control(c,t));
            double old=0;
            vector<pair<int,int>> plan;
            bool ok=true;
            for(auto &row:rows){
                int q=output(row.data,controls,invert);
                if(q<0){ok=false;break;}
                old+=row.area;
                plan.emplace_back(row.root,q);
            }
            if(!ok)continue;
            double area=0;
            for(size_t i=first;i<d.cells.size();i++)area+=d.cells[i].m->area();
            double saving=(old-area)/rows.size();
            if(getenv("DUMP_MASK"))cerr<<"Mask "<<rows.size()<<" inputs "<<fs.size()-1<<" controllers "<<c.size()<<" phase "<<invert<<" savings "<<saving<<" at "<<d.nets[rows.front().root].name<<"\n";
            if(saving<setting("MASK_SAVE",.06))continue;
            changes.insert(changes.end(),plan.begin(),plan.end());
        }
        // Apply after building all replacement functions. No net in an
        // old cone can be a leaf of another, except its root.
        for(auto [j,x]:changes){
            auto &v=d.nets[j].pins;
            if(v.size()<2||x==j)continue;
            for(size_t k=1;k<v.size();k++){
                auto t=v[k];d.cells[t.i].nets[t.p]=x;d.nets[x].pins.push_back(t);
            }
            v.resize(1);total++;
        }
        f.prune();
        cerr<<"Factored masks "<<total<<" area change "<<d.area()-before<<endl;
    }
};
