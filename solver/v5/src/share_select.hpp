#pragma once
#include "factor.hpp"
#include "legal.hpp"
#include "trees.hpp"

// An inverted binary selector equals !(a & !s | b & s). On wide banks
// distribute one local inversion of s to several lanes. Require every
// removed mux wire to be private and keep its inverted output net intact.
inline void shareSelect(Factor &f,Trees &trees,Legal &l,int fan){
    auto &d=f.d;
    auto match=f.lookup.find({4,0x0777});
    if(match==f.lookup.end()||fan<3)return;
    auto &gate=match->second;
    int width=lround(gate.m->w/d.sx);
    STA sta(d,f.lib);
    sta.analyze(-1);
    double slack=setting("SELECT_SLACK",.23),load=setting("SELECT_LOAD",14.);
    struct Lane {int wire,out,inv,a,b;};
    map<int,Lane> lanes;
    map<int,vector<Term>> banks;
    for(int j:sta.order){
        auto &out=d.nets[j];
        if(out.clk||out.pins.size()<2||sta.t[j].slack<slack||sta.t[j].hslack<.17)continue;
        auto inv=f.args(j);
        if(inv.size()!=1||inv[0]<0||f.tt(j)!=1)continue;
        int wire=inv[0];
        auto &n=d.nets[wire];
        if(n.clk||n.pins.size()!=2)continue;
        auto inputs=f.args(wire);
        if(inputs.size()!=3||f.tt(wire)!=202||*min_element(inputs.begin(),inputs.end())<0)continue;
        int a=inputs[0],b=inputs[1],s=inputs[2];
        if(d.nets[s].clk||sta.t[s].slack<.14||s==a||s==b)continue;
        auto mux=n.pins.front();
        if(width>l.w[mux.i]||d.cells[mux.i].m->area()<=gate.m->area())continue;
        // The output will move from the inverter to the mux site.
        if(sta.t[j].cap+sta.wirecap*sta.t[wire].len>load)continue;
        lanes[mux.i]={wire,j,out.pins.front().i,a,b};
        banks[s].push_back(mux);
    }
    struct Group {int sel,leader;vector<Term> muxes;};
    vector<Group> plan;
    for(auto &[s,pins]:banks){
        if(pins.size()<3)continue;
        for(auto &cluster:trees.split(pins,(pins.size()+fan-1)/fan)){
            if(cluster.size()<3)continue;
            Pt center=trees.median(cluster);
            int leader=-1;
            double best=1e9;
            for(auto t:cluster){
                int i=lanes.at(t.i).inv;
                double r=(d.cells[i].r-center).len();
                if(r<best){best=r;leader=t.i;}
            }
            Box box;box.add(d.cells[lanes.at(leader).inv].r);
            for(auto t:cluster)box.add(d.pos(t));
            if(box.hp()>setting("SELECT_SPAN",80.))continue;
            plan.push_back({s,leader,move(cluster)});
        }
    }
    if(plan.empty())return;
    // Defer occupancy changes until setup and hold have been checked.
    // State pins are unchanged, so the existing endpoint keys still apply.
    TimingGuard guard;
    guard.record(sta,.165,.143,.004,.003);
    auto cells=d.cells;
    auto nets=d.nets;
    double before=d.area();
    int count=0;
    for(auto &g:plan){
        auto lead=lanes.at(g.leader);
        for(auto t:g.muxes){
            int i=t.i;
            auto [wire,out,inv,a,b]=lanes.at(i);
            for(int j:{a,b,g.sel}){
                auto &v=d.nets[j].pins;
                v.erase(remove_if(v.begin()+1,v.end(),[&](Term p){return p.i==i;}),v.end());
            }
            d.nets[wire].pins.clear();
            if(i!=g.leader)d.cells[inv].io=true;
        }
        int inv=lead.inv;
        d.nets[g.sel].pins.push_back({inv,f.inputs.at(d.cells[inv].m).front()});
        d.nets[lead.wire].pins.push_back(d.nets[lead.out].pins.front());
        for(auto t:g.muxes){
            int i=t.i;
            auto [wire,out,unused,a,b]=lanes.at(i);
            auto &c=d.cells[i];
            c.m=gate.m;
            c.r=l.coord(l.x[i]+(l.w[i]-width)/2,l.y[i],width);
            int args[]={a,lead.wire,b,g.sel};
            for(int k=0;k<4;k++)
                d.nets[args[gate.perm[k]]].pins.push_back({i,f.inputs.at(c.m)[k]});
            d.nets[out].pins.front()={i,gate.output};
            count++;
        }
    }
    d.link();
    sta.analyze(-1);
    if(!guard.accepts(sta)){
        d.cells.swap(cells);d.nets.swap(nets);
        cerr<<"Rejected shared select on "<<count<<" lanes"<<endl;
        return;
    }
    for(auto &g:plan)for(auto t:g.muxes){
        int i=t.i,inv=lanes.at(i).inv;
        if(d.cells[inv].io)fill_n(&l.occ[l.y[inv]][l.x[inv]],l.w[inv],-1);
        fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
        int a=l.x[i]+(l.w[i]-width)/2;
        l.w[i]=width;
        l.assign(i,a,l.y[i],d.cells[i].flip);
    }
    d.logic.erase(remove_if(d.logic.begin(),d.logic.end(),[&](int i){return d.cells[i].io;}),d.logic.end());
    cerr<<"Shared select "<<count<<" lanes in "<<plan.size()<<" groups, area delta "<<d.area()-before<<endl;
    d.report("refined");
}
