#pragma once
#include "../src/power.hpp"

// Optional reports for the local timer. Use the matching truth tables
// and the same extracted RC as timing. All loads are in fF.
inline void switchingReport(STA &sta, Library &lib, const char *path) {
    auto &d=sta.d;
    ifstream tables("truth");
    ofstream file(path);
    if(!tables||!file)throw runtime_error("Cannot read truth or write switching report");
    Prefix fn(d,lib,tables);
    Activity activity(fn);
    double weighted=activity.compute(sta,0.);
    double clock=0,blocks=0;
    file<<"net\tmaster\tsinks\tlength_um\tcap_ff\ttransitions\tweighted_ff\tmacro_loads\n";
    for(int j:sta.order){
        auto &n=d.nets[j];
        auto &t=sta.t[j];
        auto &src=d.cells[n.pins[0].i];
        double changes=n.clk?2.:activity.signals[j].alpha;
        int macros=0;
        for(int i=1;i<int(n.pins.size());i++)if(d.cells[n.pins[i].i].m->block)macros++;
        if(n.clk)clock+=t.cap;
        else blocks+=changes*macros;
        file<<n.name<<'\t'<<(src.io?"PIN":src.m->name)<<'\t'<<n.pins.size()-1
            <<'\t'<<t.len<<'\t'<<t.cap<<'\t'<<changes<<'\t'<<t.cap*changes<<'\t'<<macros<<'\n';
    }
    cerr<<"Activity-weighted signal load "<<weighted<<" fF, clock load "<<clock
        <<" fF, estimated memory data and control transitions per cycle "<<blocks<<'\n';
}

// Trace an early path back to its state boundary. Count clock tree
// levels from capture to the last net shared with the launch path.
inline void holdReport(STA &sta, const char *path) {
    auto &d=sta.d;
    ofstream file(path);
    if(!file)throw runtime_error("Cannot write hold report");
    auto clock=[&](int i){
        auto &c=d.cells[i];
        for(int k=0;k<int(c.nets.size());k++){
            auto &port=c.m->ports[k];
            if(c.nets[k]>=0&&port.clk&&!port.out)return c.nets[k];
        }
        return -1;
    };
    file<<"capture\tpin\tlaunch\thold_ns\tlogic_depth\tcapture_levels\tlaunch_clk_ns"
          "\tcapture_clk_ns\tlast_net_um\n";
    set<pair<int,int>> seen;
    for(auto e:sta.shorts){
        if(d.cells[e.i].io||!seen.emplace(e.i,e.pin).second)continue;
        int depth=0;
        for(int a=2*e.j+e.p;a>=0;a=sta.t[a/2].early[a%2].prev,depth++){
            int i=d.nets[a/2].pins[0].i;
            if(!d.cells[i].m->seq)continue;
            int src=clock(i),dst=clock(e.i);
            if(src<0||dst<0)break;
            set<int> ancestors;
            for(int k=2*src;k>=0;k=sta.t[k/2].late[k%2].prev)ancestors.insert(k/2);
            int levels=0;
            for(int k=2*dst;k>=0&&!ancestors.count(k/2);k=sta.t[k/2].late[k%2].prev)levels++;
            auto &c=d.cells[e.i];
            file<<c.name<<'\t'<<c.m->ports[e.pin].name<<'\t'<<d.cells[i].name<<'\t'
                <<e.slack<<'\t'<<depth<<'\t'<<levels<<'\t'<<sta.t[src].late[0].a<<'\t'
                <<sta.t[dst].late[0].a<<'\t'<<sta.t[e.j].len<<'\n';
            break;
        }
    }
}

// Trace the worst incoming setup and hold paths at each endpoint pin.
// A transition has only its winning predecessor. This classifies the
// observed paths, so a faster path to the same pin may be absent.
inline void endpointReport(const STA &sta,const char *path){
    const auto &d=sta.d;
    ofstream file(path);
    if(!file)throw runtime_error("Cannot write endpoint report");
    file<<"check\tgroup\tslack_ns\tlaunch\tcapture\tpin\tedge\tdepth\twire_um\tmax_slew_ns\n";
    for(bool early:{false,true}){
        const char *check=early?"hold":"setup";
        set<pair<int,int>> visited;
        map<string,pair<double,int>> summary;
        for(auto e:(early?sta.shorts:sta.ends)){
            if(!visited.emplace(e.i,e.pin).second)continue;
            const auto &dst=d.cells[e.i];
            string capture=dst.io?"output":dst.m->block?"memory":"sequential";
            string source="other",name="-";
            double wire=0,slew=0;
            int depth=0;
            for(int x=2*e.j+e.p;x>=0;){
                const auto &net=d.nets[x/2];
                const auto &t=sta.t[x/2];
                const auto &time=(early?t.early:t.late)[x%2];
                if(net.pins.empty())break;
                const auto &c=d.cells[net.pins.front().i];
                wire+=t.len;
                slew=max(slew,time.s);
                name=c.name;
                if(c.io||c.m->block||c.m->seq){
                    source=c.io?"input":c.m->block?"memory":"sequential";
                    break;
                }
                if(++depth>int(d.nets.size()))throw runtime_error("Cyclic timing trace");
                x=time.prev;
            }
            string group=source+"-"+capture;
            auto &record=summary[group];
            if(record.second++==0)record.first=e.slack;
            file<<check<<'\t'<<group<<'\t'<<e.slack<<'\t'<<name<<'\t'<<dst.name<<'\t'
                <<dst.m->ports[e.pin].name<<'\t'<<(e.p?"fall":"rise")<<'\t'<<depth
                <<'\t'<<wire<<'\t'<<slew<<'\n';
        }
        for(auto &[group,value]:summary)
            cerr<<"Endpoint "<<check<<" "<<group<<" pins "<<value.second
                <<" worst "<<value.first<<" ns\n";
    }
}

// Recompute the data paths from one startpoint, retaining the original
// capacitive loads, launch waveforms and propagated capture clocks. A
// whole-design arrival at a reconvergence can hide the launch of interest.
inline void launchReport(const STA &base,const char *path){
    const auto &d=base.d;
    auto from=getenv("TRACE_FROM");
    if(!from||!*from)throw runtime_error("Set TRACE_FROM for FROM_TSV");
    auto to=getenv("TRACE_TO");
    auto matches=[&](const char *name,int i,int k){
        const auto &c=d.cells[i];
        return c.name==name||(!c.io&&c.name+"/"+c.m->ports[k].name==name);
    };
    STA sta=base;
    bool found=false;
    for(int j:sta.order){
        const auto &net=d.nets[j];
        auto driver=net.pins.front();
        const auto &c=d.cells[driver.i];
        bool boundary=c.io||c.m->seq||c.m->block;
        if(!net.clk&&boundary&&matches(from,driver.i,driver.p)){
            found=true;
            continue;
        }
        auto &t=sta.t[j];
        for(int edge:{0,1}){
            t.late[edge]=Time{};
            t.early[edge]=Time{};
            t.early[edge].a=1e6;
        }
        if(!net.clk&&!boundary)sta.forward(j);
    }
    if(!found)throw runtime_error("No matching data launch");
    for(int j:sta.order)if(d.nets[j].clk)sta.t[j]=base.t[j];
    sta.ends.clear();sta.shorts.clear();
    for(int i=0;i<(int)d.cells.size();i++){
        const auto &c=d.cells[i];
        if(c.m->seq||c.io)sta.check(i);
    }
    for(auto *checks:{&sta.ends,&sta.shorts}){
        auto keep=[&](const Endpoint &e){
            return !d.nets[e.j].clk&&(!to||!*to||matches(to,e.i,e.pin));
        };
        checks->erase(remove_if(checks->begin(),checks->end(),
                                [&](auto &e){return !keep(e);}),checks->end());
        sort(checks->begin(),checks->end());
    }
    if(sta.ends.empty()&&sta.shorts.empty())throw runtime_error("No reachable timing checks");
    cerr<<"Restricted paths from "<<from<<" to "<<(to&&*to?to:"all captures")<<'\n';
    endpointReport(sta,path);
    if(setting("PATHS",1)>0){
        if(!sta.ends.empty())sta.path(sta.ends.front(),false);
        if(!sta.shorts.empty())sta.path(sta.shorts.front(),true);
    }
}

// A delay element on the last net of a memory path could drive dozens
// of loads. Find a short private branch upstream on the actual early
// path. Recheck the original memory endpoint after any routed edit.
// For severe hold deficits, also try an extra site on a private
// interior branch feeding a register. Preserve setup at all fanouts.
inline void earlyBranches(STA &sta,const char *path,double bound,double extra){
    auto &d=sta.d;
    ofstream f(path);
    f<<"delay_cell\tdelay_pin\tcapture\tpin\thold_ns\n";
    set<pair<int,int>> taken;
    double floor=setting("BRANCH_GUARD",.4);
    int depth=setting("BRANCH_DEPTH",6);
    bool deep=depth>6;
    if(deep&&!sta.ends.empty())floor=min(.40,max(floor,sta.ends.front().slack+.35));
    for(auto e:sta.shorts){
        if(e.slack>=max(bound,extra))break;
        auto &sink=d.cells[e.i];
        double target=sink.m->block?bound:extra;
        if(sink.io||target<=0||e.slack>=target||(!deep&&sta.t[e.j].slack<.40))continue;
        int x=e.j*2+e.p;
        for(int level=0;level<depth;level++){
            auto &n=d.nets[x/2];
            int i=n.pins.front().i;
            auto &c=d.cells[i];
            if(n.clk||c.io||c.m->seq)break;
            x=sta.t[x/2].early[x%2].prev;
            if(x<0)break;
            auto &prev=d.nets[x/2];
            auto &time=sta.t[x/2];
            if(prev.clk||prev.pins.empty()||d.cells[prev.pins.front().i].io)break;
            if(prev.pins.size()!=2||prev.pins[1].i!=i||time.cap>(deep?27:12)||
               time.len>(deep?72:26)||time.slack<floor)continue;
            int k=prev.pins[1].p;
            if(taken.emplace(i,k).second)
                f<<c.name<<"\t"<<c.m->ports[k].name<<"\t"<<d.cells[e.i].name<<"\t"
                 <<d.cells[e.i].m->ports[e.pin].name<<"\t"<<e.slack<<"\n";
            break;
        }
    }
    if(!f)throw runtime_error("Cannot write candidate memory branches");
}

// Report the output nets of private, non-inverting stages encountered
// on each early path. Keep both polarities and stop at the launch cell.
// Separate serial chains can consume the same endpoint's hold reserve.
inline void padPaths(const STA &sta,const char *file){
    auto &d=sta.d;
    ofstream out(file);
    for(auto e:sta.shorts){
        if(e.slack>.55)break;
        bool any=false;
        for(int q=2*e.j+e.p;q>=0;q=sta.t[q/2].early[q%2].prev){
            auto &n=d.nets[q/2];
            if(n.pins.empty()||n.clk)break;
            auto &src=d.cells[n.pins.front().i];
            if(src.io||src.m->seq)break;
            if(n.pins.size()!=2||src.m->ports.size()!=2||
                    src.m->func!=src.m->ports[0].name)continue;
            if(!any)out<<e.slack<<' '<<int(!d.cells[e.i].io&&d.cells[e.i].m->block);
            any=true;
            out<<' '<<n.name;
        }
        if(any)out<<'\n';
    }
    if(!out)throw runtime_error("Cannot write hold path budgets");
}
