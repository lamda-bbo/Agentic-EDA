#pragma once
#include "factor.hpp"
// Factor a family of read trees into sum-of-products form. A control
// can be shared by all lanes. Treat every control as independent and
// keep the all-zero-data term, including on invalid decoder codes.
struct SelectTrees {
    Factor &f;
    Circuit &d;
    int fan;
    using V=vector<int>;
    using Key=pair<Word,V>;
    map<Key,int> cache;
    struct Node {
        int j;
        V controls,children;
        Word zero=0;
        vector<Word> enable;
    };
    struct Plan {
        vector<Node> nodes;
        V ctrl;
        double area=0;
        int leaves=0;
        bool invert=false;
    };
    SelectTrees(Factor &f,int fan):f(f),d(f.d),fan(fan){}
    // A normalized subtree is either data, control, or an OR of
    // conditional contributions. Prove the latter by truth table.
    int parse(int j,bool inv,int depth,Plan& plan){
        if(j<0||plan.nodes.size()>50||depth>18)return -1;
        if(depth&&f.fo(j)>=fan)return -2;
        auto pins=f.args(j);
        if(pins.empty()||(depth&&f.fo(j)>1)){
            if(inv)return -1;
            plan.leaves++;
            plan.nodes.push_back({j});
            return plan.nodes.size()-1;
        }
        Node z{j};V ci,di;
        Word truth=f.tt(j)^(inv?f.full(pins.size()):0);
        int flip=0;
        for(int k=0;k<int(pins.size());k++){
            int x=pins[k];if(x<0)return -1;
            if(f.fo(x)<fan){
                bool up=false,down=false;
                for(int r=0;r<1<<pins.size();r++)if(!(r>>k&1)){
                    int change=f.bit(truth,r|(1<<k))-f.bit(truth,r);
                    up|=change>0;down|=change<0;
                }
                if(up&&down)return -1;
                int id=parse(x,down,depth+1,plan);
                if(id==-1)return -1;
                if(id>=0){
                    di.push_back(k);z.children.push_back(id);
                    flip|=int(down)<<k;continue;
                }
            }
            ci.push_back(k);z.controls.push_back(x);
        }
        if(di.empty())return -2;
        plan.ctrl.insert(plan.ctrl.end(),z.controls.begin(),z.controls.end());
        z.enable.resize(di.size());
        for(int c=0;c<(1<<ci.size());c++){
            int r=flip;
            for(int k=0;k<int(ci.size());k++)r^=((c>>k)&1)<<ci[k];
            int idle=f.bit(truth,r);
            z.zero|=Word(idle)<<c;
            int active=0;
            for(int k=0;k<int(di.size());k++)
                if(f.bit(truth,r^(1<<di[k]))){
                    active|=1<<k;
                    z.enable[k]|=Word(1)<<c;
                }
            for(int data=1;data<(1<<di.size());data++){
                int a=r;
                for(int k=0;k<int(di.size());k++)a^=((data>>k)&1)<<di[k];
                if(f.bit(truth,a)!=int(idle||bool(data&active)))return -1;
            }
        }
        // When the idle output is high a data coefficient is immaterial.
        // Remove all variables that can be projected out under this care set.
        for(auto &val:z.enable){
            Word care=f.full(ci.size())^z.zero;
            for(int k=0;k<int(ci.size());k++){
                Word lo=0;
                for(int r=0;r<(1<<ci.size());r++)if(!(r>>k&1))lo|=Word(1)<<r;
                int shift=1<<k;
                if((val^(val>>shift))&care&(care>>shift)&lo)continue;
                Word low=((val&care)|((val&care)>>shift))&lo;
                val=low|(low<<shift);
                low=(care|(care>>shift))&lo;care=low|(low<<shift);
            }
        }
        plan.area+=d.cells[d.nets[j].pins[0].i].m->area();
        plan.nodes.push_back(move(z));
        return plan.nodes.size()-1;
    }
    int make(Word t,V a){
        if(a.empty())return -1-int(t);
        Key k{t,a};auto it=cache.find(k);
        if(it!=cache.end())return it->second;
        return cache[k]=f.gate(t,a);
    }
    int reduce(V a,bool product){
        while(a.size()>1){
            int n=min(4,int(a.size()));
            int x=make(product?Word(1)<<((1<<n)-1):f.full(n)^1,V(a.begin(),a.begin()+n));
            a.erase(a.begin(),a.begin()+n);a.push_back(x);
        }
        return a.empty()?(product?-2:-1):a[0];
    }
    void terms(Plan &p,int i,V path,V &idle,vector<pair<int,int>>& data){
        Node &z=p.nodes[i];
        if(z.children.empty()){
            data.emplace_back(reduce(path,true),z.j);return;
        }
        if(z.zero){
            V a=path;a.push_back(make(z.zero,z.controls));
            idle.push_back(reduce(a,true));
        }
        for(int k=0;k<int(z.children.size());k++){
            V a=path;int g=make(z.enable[k],z.controls);
            if(g!=-2)a.push_back(g);
            terms(p,z.children[k],a,idle,data);
        }
    }
    void run(){
        STA s(d,f.lib);s.ideal=true;s.wirecap=s.wireR=0;s.analyze(-1);
        map<V,vector<Plan>> groups;
        for(auto it=s.order.rbegin();it!=s.order.rend();it++){
            int j=*it;
            if(f.fo(j)<1||d.nets[j].clk||f.args(j).empty())continue;
            for(int phase:{0,1}){
                Plan p;p.invert=phase;
                if(parse(j,phase,0,p)<0||p.leaves<4||p.leaves>16||
                   p.area<1.06*p.leaves||p.ctrl.size()<3)continue;
                sort(p.ctrl.begin(),p.ctrl.end());
                groups[p.ctrl].push_back(move(p));break;
            }
        }
        double start=d.area();
        set<int> taken;
        vector<pair<int,V>> rank;
        for(auto &[v,ps]:groups)if(ps.size()>=12)rank.emplace_back(-ps.front().leaves,v);
        sort(rank.begin(),rank.end());
        int changed=0;
        for(auto &[size,v]:rank){
            int count=0;
            for(auto &p:groups[v]){
                if(any_of(p.nodes.begin(),p.nodes.end(),[&](auto &z){return !z.children.empty()&&taken.count(z.j);}))continue;
                V idle;vector<pair<int,int>> data;
                terms(p,p.nodes.size()-1,{},idle,data);
                int base=reduce(idle,false);
                if(base==-2)continue;
                V partial;
                sort(data.begin(),data.end());
                for(int i=0;i<int(data.size());){
                    V args;
                    while(i<int(data.size())&&args.size()<4){
                        auto [ctrl,x]=data[i++];
                        if(ctrl==-1)continue;
                        args.push_back(x);args.push_back(ctrl);
                    }
                    if(!args.empty())partial.push_back(make(args.size()==4?0x0777:7,args));
                }
                if(base>=0)partial.push_back(make(1,{base}));
                if(partial.empty()||*min_element(partial.begin(),partial.end())<0)continue;
                while(partial.size()>4){
                    int n=min(4,int(partial.size())-3);
                    int a=reduce(V(partial.begin(),partial.begin()+n),true);
                    partial.erase(partial.begin(),partial.begin()+n);
                    partial.push_back(a);
                }
                int n=partial.size();
                Word t=Word(1)<<((1<<n)-1);
                if(!p.invert)t^=f.full(n);
                f.emit(f.lookup.at({n,t}),partial,p.nodes.back().j);
                for(auto &z:p.nodes)if(!z.children.empty())taken.insert(z.j);
                changed++;count++;
            }
            if(count)cerr<<"Conditional reads "<<count<<" x "<<-size<<" controls "<<v.size()<<endl;
        }
        f.prune();
        cerr<<"Factored "<<changed<<" conditional read trees, saved "<<start-d.area()<<endl;
    }
};
