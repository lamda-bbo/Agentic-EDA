#pragma once
#include "enable.hpp"
// Operand isolation. A control may suppress a shared data cone only
// if every escape from the cone is insensitive in that control phase.
struct Isolate {
    Factor &f;
    Circuit &d;
    Isolate(Factor &f):f(f),d(f.d){}
    void run(){
        set<int> terms;
        for(auto &[j,row]:f.linearForms)for(auto &[a,b]:row)terms.insert(a);
        if(terms.empty())return;
        STA sta(d,f.lib);
        sta.wireR=sta.wirecap=0;sta.analyze(-1);
        vector<int> out(d.cells.size(),-1);
        for(int j:sta.order)if(!f.args(j).empty())out[d.nets[j].pins[0].i]=j;
        struct Plan {int ctrl,disabled; map<int,vector<Term>> use;};
        Plan plan{};
        int best=0;
        for(int x:sta.order){
            if(f.fo(x)<40||d.nets[x].clk||terms.count(x))continue;
            for(int b:{0,1}){
                // Seed blocked arcs with a cofactor test, then propagate
                // backwards through fanout points with no observable load.
                set<pair<int,int>> blocked;
                for(auto pin:d.nets[x].pins){
                    int j=out[pin.i];
                    if(j<0||j==x)continue;
                    auto v=f.args(j);
                    Word t=f.tt(j);
                    int m=find(v.begin(),v.end(),x)-v.begin();
                    if(m==int(v.size()))continue;
                    for(int a=0;a<int(v.size());a++)if(a!=m){
                        bool ignore=true;
                        for(int k=0;k<(1<<v.size());k++)if(((k>>m)&1)==b&&f.bit(t,k)!=f.bit(t,k^(1<<a)))ignore=false;
                        if(ignore)blocked.emplace(pin.i,f.inputs[d.cells[pin.i].m][a]);
                    }
                }
                if(blocked.size()<32)continue;
                vector<char> off(d.nets.size());
                for(auto it=sta.order.rbegin();it!=sta.order.rend();it++){
                    int j=*it;
                    if(j==x)continue;
                    auto &pins=d.nets[j].pins;
                    bool all=pins.size()>1;
                    for(int i=1;i<int(pins.size());i++){
                        auto [id,p]=pins[i];
                        int y=out[id];
                        if(y<0||(!off[y]&&!blocked.count({id,p}))){all=false;break;}
                    }
                    off[j]=all;
                }
                Plan p{x,b,{}};
                int score=0;
                for(int a:terms)for(auto t:d.nets[a].pins){
                    int j=out[t.i];if(j<0||j==a||!off[j])continue;
                    // A zero selector clamps the corresponding product.
                    if(f.tt(j)!=0x0777||f.args(j).size()!=4)continue;
                    p.use[a].push_back(t);score++;
                }
                if(score>best){best=score;plan=move(p);}
            }
        }
        if(best<48)return;
        auto &[x,b,banks]=plan;
        cerr<<"Isolation control "<<d.nets[x].name<<" disabled "<<b<<" terms "<<banks.size()<<" pins "<<best<<endl;
        int on=x;
        double threshold=setting("ENABLE_DELAY",0);
        if(threshold>0){
            on=earlyBound(f,sta,x,!b,threshold);
            if(on<0){f.prune();return;}
            cerr<<"Early control "<<d.nets[on].name<<endl;
        }
        if(b)on=f.gate(1,{on});
        for(auto &[a,pins]:banks){
            int y=f.gate(8,{a,on});
            set<pair<int,int>> movePins;
            for(auto t:pins)movePins.emplace(t.i,t.p);
            auto &v=d.nets[a].pins;
            v.erase(remove_if(v.begin(),v.end(),[&](Term t){return movePins.count({t.i,t.p});}),v.end());
            auto &w=d.nets[y].pins;
            w.insert(w.end(),pins.begin(),pins.end());
        }
        d.link();
    }
};
