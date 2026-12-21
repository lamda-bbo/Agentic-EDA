#pragma once
#include "masked.hpp"
// Recover shared read functions from fanout cones of replicated memories.
// Decode every output pin of a selector register as its own variable.
struct Fabric {
    using V=vector<int>;
    using BDD=Masked::BDD;
    Factor& f;Circuit& d;
    struct Lane {int root;V ctrl;Word t;};
    struct Group {
        V data,sel;
        BDD b;
        map<V,vector<Lane>> rows;
    };
    map<pair<V,V>,Group> groups;
    int fan=setting("FAB_FO",16);
    vector<V> leaves;
    int scanned=0,valid=0;
    Fabric(Factor& f):f(f),d(f.d){}
    void run(const V& order){
        leaves.resize(d.nets.size());
        for(int j:order){
            auto &n=d.nets[j];
            auto &c=d.cells[n.pins[0].i];
            if(c.m->seq&&!c.m->block)leaves[j]={j};
            else{
                auto v=f.args(j);set<int>s;
                for(int x:v){
                    if(x<0||leaves[x].empty()){s.clear();break;}
                    s.insert(leaves[x].begin(),leaves[x].end());
                }
                if(s.size()<=6)leaves[j]={s.begin(),s.end()};
            }
        }
        for(int j:order){
            auto &n=d.nets[j];
            if(n.clk||f.fo(j)<1||!all_of(n.pins.begin()+1,n.pins.end(),[&](Term t){
                return d.cells[t.i].m->seq;
            }))continue;
            try{scan(j);}catch(overflow_error &){}
        }
        cerr<<"Fabric matches "<<valid<<"/"<<scanned<<" groups "<<groups.size()<<"\n";
        double before=d.area();
        int changed=0;
        for(auto &[key,g]:groups)if(g.sel.size()==6&&g.rows.size()>=4)changed+=build(g);
        f.prune();
        cerr<<"Factored read outputs "<<changed<<" gates "<<mux.size()<<" mask controls "<<control.size()
            <<" area change "<<d.area()-before<<endl;
    }
    map<array<int,3>,int> mux;
    map<pair<V,Word>,int> control;
    map<V,int> active;
    map<array<int,3>,int> rails;
    int qualified(int s,int other,bool neg){
        // Select the low branch only on a valid code for this pair.
        // Both outputs high still select the high branch.
        array<int,3> key{s,other,neg};
        if(!rails.count(key))rails[key]=other<0?f.gate(1,{s}):f.gate(neg?11:4,{s,other});
        return rails[key];
    }
    int validWire(const V& sel){
        if(active.count(sel))return active.at(sel);
        V v;
        for(int i=0;i<6;i+=2)v.push_back(f.gate(14,{sel[i],sel[i+1]}));
        return active[sel]=f.gate(128,v);
    }
    // Split independent data sources (including the new read) from
    // shared controls. Test the full truth function before using an
    // OR-of-products cover. Invalid selector codes force read to zero.
    int combine(Lane &lane,int read,int enable){
        V c,data,ci,di;
        int n=lane.ctrl.size();
        for(int k=0;k<n;k++){
            int j=lane.ctrl[k];
            if(f.fo(j)>=fan)c.push_back(j),ci.push_back(k);
            else data.push_back(j),di.push_back(k);
        }
        di.push_back(n);data.push_back(read);c.push_back(enable);
        auto fallback=[&](){
            V x=lane.ctrl;x.push_back(f.gate(8,{read,enable}));
            return f.gate(lane.t,x);
        };
        if(data.size()>4||c.size()>6)return fallback();
        V mask{-1};
        vector<Word> codes(data.size());
        for(int a=0;a<(1<<c.size());a++){
            int outer=0;
            for(int k=0;k<int(ci.size());k++)if(a>>k&1)outer|=1<<ci[k];
            int on=0;
            for(int r=0;r<(1<<data.size());r++){
                int key=outer;
                for(int k=0;k<int(di.size());k++)
                    if((r>>k&1)&&(di[k]<n||(a>>ci.size())))key|=1<<di[k];
                int bit=f.bit(lane.t,key);
                if(!(r&(r-1))&&bit)on|=r;
                if(bit!=bool(on&r))return fallback();
            }
            for(int k=0;k<int(di.size());k++)if(on>>k&1)codes[k]|=Word(1)<<a;
        }
        for(Word w:codes){
            pair<V,Word> key{c,w};
            if(!control.count(key))control[key]=f.gate(w,c);
            mask.push_back(control[key]);
        }
        return Masked(f).output(data,mask,false);
    }
    // Try to factor the selector cube into three stages of 2:1 switches.
    // The eight one-hot assignments propose the permutation. Every one
    // of the 64 assignments, including multiple asserted outputs, must
    // then agree exactly with the independently computed BDD residual.
    int build(Group &g){
        int total=0;
        for(auto &[row,lanes]:g.rows){
            V wires(8),index(8,-1),select(3,-1);
            bool ok=true;
            for(int r=0;r<8;r++){
                int k=0;for(int b=0;b<3;b++)k|=1<<(2*b+(r>>b&1));
                auto u=g.b.nodes[row[k]];
                if(u.x<40||u.x>=48||u.l!=0||u.h!=1||index[u.x-40]!=-1){ok=false;break;}
                wires[r]=g.data[u.x-40];index[u.x-40]=r;
            }
            if(!ok)continue;
            for(int b=0;b<3;b++){
                for(int pick=0;pick<12;pick++){
                    ok=true;
                    for(int k=0;k<64;k++){
                        bool en=(k&3)&&(k&12)&&(k&48);
                        auto u=g.b.nodes[row[k]];
                        if(!en){if(row[k]!=0){ok=false;break;}continue;}
                        if(u.x<40||u.x>=48||u.l!=0||u.h!=1||
                            ((index[u.x-40]>>b)&1)!=(((k>>(pick/2))&1)^(pick&1))){ok=false;break;}
                    }
                    if(ok){select[b]=pick;break;}
                }
            }
            if(*min_element(select.begin(),select.end())<0)continue;
            V order{0,1,2};
            for(int z=0;z<int(setting("FAB_ORDER",0))%6;z++)next_permutation(order.begin(),order.end());
            int mode=setting("DUAL",0);
            if(mode){
                set<int> pairs;
                for(int b:order)pairs.insert(select[b]/4);
                if(pairs.size()!=3)mode=0;
            }
            int mask=0,level=0;
            for(int b:order){
                int s=select[b];
                for(int k=0;k<8;k++)if(!(k&(mask|(1<<b)))){
                    array<int,3> key{wires[k],wires[k|(1<<b)],g.sel[s/2]};
                    if(s&1)swap(key[0],key[1]);
                    if(!mux.count(key)){
                        if(mode&&(level<2||mode>=2)){
                            bool neg=level==1;
                            int high=key[2],low=qualified(high,g.sel[(s/2)^1],neg);
                            if(neg)high=qualified(high,-2,true);
                            int y=f.gate(neg?0x111f:0x0777,{key[0],low,key[1],high});
                            mux[key]=level==2?f.gate(1,{y}):y;
                        }else mux[key]=f.gate(202,{key[0],key[1],key[2]});
                    }
                    wires[k]=mux[key];
                }
                mask|=1<<b;level++;
            }
            for(auto &lane:lanes){
                int j=lane.root;
                int source=combine(lane,wires[0],mode>=2?-2:validWire(g.sel));
                if(source<0||source==j)continue;
                auto &p=d.nets[j].pins;
                for(size_t r=1;r<p.size();r++){
                    d.nets[source].pins.push_back(p[r]);
                    d.cells[p[r].i].nets[p[r].p]=source;
                }
                p.resize(1);
                total++;
            }
        }
        return total;
    }
    void scan(int root){
        set<int> ctrl,data,seen; V cone;
        function<bool(int)> collect=[&](int j){
            if(j<0||seen.size()>70||data.size()>8||ctrl.size()>25)return false;
            if(!seen.insert(j).second)return true;
            auto &cell=d.cells[d.nets[j].pins[0].i];
            if(cell.m->block)data.insert(j);
            else{
                auto args=f.args(j);
                if(args.empty()||(j!=root&&f.fo(j)>=fan))ctrl.insert(j);
                else{
                    for(int a:args)if(!collect(a))return false;
                    cone.push_back(j);
                }
            }
            return true;
        };
        if(!collect(root)||data.size()!=8)return;
        scanned++;
        map<V,int> counts;
        for(int x:ctrl)if(leaves[x].size()==3){
            V ids;for(int l:leaves[x])ids.push_back(d.nets[l].pins[0].i);
            sort(ids.begin(),ids.end());counts[ids]++;
        }
        V ids;int best=0;
        for(auto &[v,n]:counts)if(n>best)best=n,ids=v;
        if(best<4)return;
        V sel,other;
        for(int i:ids)for(int x:d.cells[i].nets)if(x>=0&&!d.nets[x].pins.empty()&&d.nets[x].pins[0].i==i)sel.push_back(x);
        if(sel.size()>6)return;
        set<int> vars(sel.begin(),sel.end());
        for(int x:ctrl)if(leaves[x].empty()||any_of(leaves[x].begin(),leaves[x].end(),[&](int a){return !vars.count(a);}))
            other.push_back(x);
        // When both polarities were retained during synthesis, expand
        // the inverter so that its input is the only variable in the cut.
        V reduced;
        for(int x:other){
            auto v=f.args(x);
            if(v.size()!=1||find(other.begin(),other.end(),v.front())==other.end())
                reduced.push_back(x);
        }
        other=move(reduced);
        if(other.size()>5)return;
        V banks(data.begin(),data.end());
        auto &g=groups[{banks,sel}];
        g.data=banks;g.sel=sel;
        BDD &b=g.b;
        map<int,int> vals;
        for(int k=0;k<int(other.size());k++)vals[other[k]]=b.join(k,0,1);
        for(int k=0;k<int(sel.size());k++)vals[sel[k]]=b.join(k+20,0,1);
        for(int k=0;k<int(banks.size());k++)vals[banks[k]]=b.join(k+40,0,1);
        function<int(int)> rec=[&](int j){
            if(vals.count(j))return vals[j];
            auto v=f.args(j);
            if(v.empty())throw overflow_error("Unknown input");
            for(int &x:v)x=rec(x);
            return vals[j]=b.build(f.tt(j),v);
        };
        int value=rec(root);
        auto eval=[&](int v,int p,int r){
            while(b.nodes[v].x<p+10){
                auto u=b.nodes[v];v=(r>>(u.x-p))&1?u.h:u.l;
            }
            return v;
        };
        int source=-1;Word t=0;int width=1<<other.size();
        for(int r=0;r<width;r++){
            int v=eval(value,0,r);
            if(v<2){if(v)t|=(Word(1)<<r)|(Word(1)<<(r+width));continue;}
            if(source<0)source=v;
            if(source==v)t|=Word(1)<<(r+width);
            else if(source==b.build(1,{v}))t|=Word(1)<<r;
            else return;
        }
        if(source<0)return;
        V row;
        for(int r=0;r<1<<sel.size();r++)row.push_back(eval(source,20,r));
        g.rows[row].push_back({root,other,t});
        valid++;
    }
};
