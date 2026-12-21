#pragma once
#include "sta.hpp"
#include "trees.hpp"

// Accelerate the few late launches that have ample margin at their
// capture pins. Keep each branch inside its original gated clock domain.
struct Launch {
    Trees &tr;
    Circuit &d;
    STA sta;
    Launch(Trees &tr,Library &lib):tr(tr),d(tr.d),sta(d,lib){}
    // Climb across unary stages only. Return a point with the sink's
    // original polarity. Stop at any gating, branching function or pin.
    int tap(int j,int depth){
        int best=-1;
        bool reverse=false;
        for(int level=1;level<=depth;level++){
            auto &v=d.nets[j].pins;
            if(v.empty())break;
            auto &c=d.cells[v.front().i];
            if(c.io||c.m->seq||c.m->ports.size()!=2||v.front().p!=1)break;
            if(c.m->func=="!"+c.m->ports[0].name)reverse=!reverse;
            else if(c.m->func!=c.m->ports[0].name)break;
            j=c.nets[0];
            if(j<0||!d.nets[j].clk)break;
            if(!reverse)best=j;
        }
        return best;
    }
    void run(double target,int budget){
        sta.globalTree=setting("GLOBAL_TREE",0);
        sta.ioFraction=setting("LAG_LATENCY",.30);
        sta.analyze(-1);
        if(sta.ends.empty())return;
        double worst=sta.ends.front().slack;
        vector<double> setup(d.cells.size(),1e5);
        for(auto e:sta.ends)setup[e.i]=min(setup[e.i],e.slack);
        struct Move {Term pin;int from,to;double slack;};
        vector<Move> options;
        int depth=setting("LEVELS_UP",5);
        double reserve=setting("LAUNCH_RESERVE",.21);
        for(int i:d.logic){
            auto &c=d.cells[i];
            if(!c.m->seq||c.m->block||setup[i]<target+reserve)continue;
            double s=1e4;
            int clk=-1;
            for(int p=0;p<int(c.nets.size());p++){
                int j=c.nets[p];if(j<0)continue;
                if(c.m->ports[p].out)s=min(s,sta.t[j].slack);
                else if(d.nets[j].clk&&c.m->ports[p].clk){
                    if(clk>=0){clk=-1;break;}
                    clk=p;
                }
            }
            if(s>=target||clk<0)continue;
            int from=c.nets[clk],to=tap(from,depth);
            if(to<0||sta.t[from].late[0].a-sta.t[to].late[0].a<.055)continue;
            options.push_back({{i,clk},from,to,s});
        }
        stable_sort(options.begin(),options.end(),[](auto &a,auto &b){return a.slack<b.slack;});
        struct Cluster {int root;Pt pivot;vector<Move> sinks;};
        vector<Cluster> groups;
        map<int,int> taken;
        double radius=setting("LAUNCH_RADIUS",108);
        int count=0;
        for(auto m:options){
            if(count>=budget)break;
            if(taken[m.from]+2>=int(d.nets[m.from].pins.size()))continue;
            Pt loc=d.pos(m.pin);
            int selected=-1;
            double closest=radius;
            for(int k=0;k<int(groups.size());k++)if(groups[k].root==m.to&&groups[k].sinks.size()<16){
                double distance=(groups[k].pivot-loc).len();
                if(distance<closest)closest=distance,selected=k;
            }
            if(selected<0){
                if(groups.size()>=setting("LAUNCH_GROUPS",12))continue;
                selected=groups.size();groups.push_back({m.to,loc,{}});
            }
            groups[selected].sinks.push_back(m);
            taken[m.from]++;count++;
        }
        if(!count)return;
        for(auto &g:groups){
            vector<Term> sinks;
            int root=g.root;
            auto out=d.nets[root].pins.front();
            for(auto m:g.sinks){
                auto &v=d.nets[m.from].pins;
                v.erase(find_if(v.begin()+1,v.end(),[&](Term p){return p.i==m.pin.i&&p.p==m.pin.p;}));
                sinks.push_back(m.pin);
            }
            if(depth>=4){
                auto p=d.pos(out);
                auto delta=tr.median(sinks)-p;
                double fraction=setting("LAUNCH_OFFSET",.06);
                auto t=tr.buffer(sinks,(delta.len()>360||sinks.size()>6)?16:8,p+delta*fraction,true);
                d.nets[root].pins.push_back(t);
            }else{
                auto &v=d.nets[root].pins;
                v.insert(v.end(),sinks.begin(),sinks.end());
            }
        }
        d.link();sta.analyze(-1);
        vector<double> arrivals;
        for(auto &g:groups)for(auto m:g.sinks){
            int j=d.cells[m.pin.i].nets[m.pin.p];
            arrivals.push_back(sta.t[j].late[0].a);
        }
        cerr<<"Fast launches "<<count<<"/"<<options.size()<<" on "<<groups.size()<<" branches setup "<<worst
            <<" -> "<<sta.ends.front().slack<<" arrival "<<*min_element(arrivals.begin(),arrivals.end())
            <<".."<<*max_element(arrivals.begin(),arrivals.end())<<endl;
    }
};
