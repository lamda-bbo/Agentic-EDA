#pragma once
#include "size.hpp"
#include "delay.hpp"
#include "legal.hpp"
#include "cone.hpp"

// Late drive-strength repair. The clock tree, launch points and delay
// pads stay fixed. Nearby gaps can absorb a wider cell without disturbing
// its neighbors. Account for its extra load on every input driver.
struct LateSizing {
    Trees &tr;
    Circuit &d;
    Legal &l;
    STA sta;
    LateSizing(Trees &tr, Legal &l, Library &lib):tr(tr),d(tr.d),l(l),sta(d,lib){}
    struct Change {
        int i, x, y, w, flip;
        Master *original;
    };
    double penalty(int i,Master *m){
        auto &c=d.cells[i];
        double worst=0;
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];
            if(j<0||c.m->ports[p].out)continue;
            double extra=m->ports[m->find(c.m->ports[p].name)].cap-c.m->ports[p].cap;
            auto &t=sta.t[j];
            worst=max(worst,extra*(.002+max(t.late[0].s,t.late[1].s)/max(1.,t.cap)));
        }
        return worst;
    }
    void stretch(int i,Master *m,int a,int b,int w,int flip){
        fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
        tr.change(i,m);
        l.w[i]=w;
        l.assign(i,a,b,flip);
    }
    bool place(int i,Master *m,double radius,vector<Change> &undo){
        Cell &c=d.cells[i];
        int w=lround(m->w/d.sx),old=l.w[i],x=l.x[i],y=l.y[i];
        int ax=-1,by=0;
        fill_n(&l.occ[y][x],old,-1);
        l.w[i]=w;
        double best=radius;
        l.candidates(i,c.r,0,radius,[&](int a,int b){
            double dist=(l.coord(a,b,w)-c.r).len();
            if(dist<best){ax=a;by=b;best=dist;}
        });
        l.w[i]=old;
        if(ax<0){
            fill_n(&l.occ[y][x],old,i);
            return false;
        }
        undo.push_back({i,x,y,old,c.flip,c.m});
        stretch(i,m,ax,by,w,c.flip);
        return true;
    }
    // Comparing only the worst endpoint can hide a serious regression
    // on a sibling branch. Bisect failed batches under a bounded STA budget.
    struct Upgrade {int i;Master *m;double risk=0;};
    vector<Upgrade> proposals;
    TimingGuard guard;
    int budget,accepted;
    // A few violating branches can exhaust a binary search budget.
    // After a failed full batch, exclude edits touching those paths.
    // Include siblings, whose input capacitance can slow the same driver.
    // Undo *all* changes before retrying to preserve site occupancy.
    void prune(int rounds,double radius){
        for(int pass=0;pass<rounds&&budget>1&&!proposals.empty();pass++){
            vector<Change> undo;
            for(auto u:proposals)place(u.i,u.m,radius,undo);
            if(undo.empty())break;
            budget--;
            sta.analyze(-1);
            if(guard.accepts(sta)){
                accepted+=undo.size();
                proposals.clear();
                return;
            }
            vector<char> avoid(d.cells.size());
            for(bool early:{false,true}){
                vector<char> seen(d.nets.size()*2);
                for(auto e:(early?sta.shorts:sta.ends)){
                    if(e.slack>=(early?guard.early:guard.late)[guard.key(e)])continue;
                    int x=e.j*2+e.p;
                    while(x>=0&&!seen[x]){
                        seen[x]=1;
                        auto &net=d.nets[x/2];
                        if(net.clk)break;
                        for(auto t:net.pins)avoid[t.i]=1;
                        auto &time=sta.t[x/2];
                        x=(early?time.early:time.late)[x%2].prev;
                    }
                }
            }
            for(auto it=undo.rbegin();it!=undo.rend();it++)
                stretch(it->i,it->original,it->x,it->y,it->w,it->flip);
            auto end=remove_if(proposals.begin(),proposals.end(),
                               [&](auto p){return avoid[p.i];});
            if(end==proposals.end())break;
            proposals.erase(end,proposals.end());
        }
    }
    void attempt(int first,int last,double radius){
        if(first>=last||budget<=0)return;
        vector<Change> undo;
        for(int k=first;k<last;k++){
            auto u=proposals[k];
            place(u.i,u.m,radius,undo);
        }
        if(undo.empty())return;
        budget--;
        sta.analyze(-1);
        if(guard.accepts(sta)){
            accepted+=undo.size();
            return;
        }
        for(auto it=undo.rbegin();it!=undo.rend();it++)
            stretch(it->i,it->original,it->x,it->y,it->w,it->flip);
        if(first+1==last)return;
        int mid=(first+last)/2;
        attempt(first,mid,radius);
        attempt(mid,last,radius);
    }
    // Refresh just the driver's waveform. The batch check below includes
    // the change in placement and in the capacitance of each predecessor.
    void preview(int i,Master *next,int j){
        tr.change(i,next);
        auto &t=sta.t[j];
        for(int p:{0,1}){
            t.late[p]=Time{};
            t.early[p]=Time{1e6,.01,-1};
        }
        sta.forward(j);
    }
    // After area recovery, check a wider slack window for slow transitions
    // on long wires. Their true load can be much higher than the placement
    // estimate. Reuse the pin-by-pin setup and hold constraints.
    void run(int rounds, double transitionLimit=0){
        double margin=setting("ECO_MARGIN",.245),minSlew=setting("ECO_SLEW",.096);
        double span=0, urgency=0, fraction=0;
        if(transitionLimit>0){
            minSlew=transitionLimit;
            span=setting("SLEW_SPAN",175.);
            margin=setting("SLEW_MARGIN",.19*d.period);
            urgency=setting("SLEW_URGENCY",0.);
            fraction=setting("SLEW_AREA",0.);
        }
        double floor=setting("ECO_HOLD",.139),radius=setting("ECO_RADIUS",6);
        sta.analyze(-1);
        if(sta.ends.empty()||sta.shorts.empty())return;
        for(int pass=0;pass<rounds;pass++){
            proposals.clear();
            double start=d.area();
            for(int j:sta.order){
                auto &n=d.nets[j];auto &t=sta.t[j];
                if(n.clk||n.pins.size()<2||t.slack>margin||t.hslack<floor||t.len<span)continue;
                double stress=max(t.late[0].s,t.late[1].s);
                if(transitionLimit>0)stress+=setting("SPAN_RISK",.00022)*max(0.,t.len-340.);
                // Lower the slew threshold as available slack shrinks.
                // Never give a very fast transition priority on slack alone.
                double bias=urgency*clamp(margin-t.slack,0.,.45);
                if(stress+min(bias,.65*minSlew)<(pass?setting("ECO_FINE",minSlew):minSlew))continue;
                auto pin=n.pins[0];int i=pin.i;
                auto &c=d.cells[i];
                if(c.io||c.m->seq||c.m->block||c.m->drive>=8)continue;
                if(count_if(c.m->ports.begin(),c.m->ports.end(),[](auto &p){return p.out;})!=1)continue;
                auto old=c.m,next=tr.stronger(i);
                if(next==old||next->area()<old->area())continue;
                double cost=penalty(i,next);
                // Compare both phases with the same pin load.
                auto save=t;preview(i,next,j);
                double gain=0,loss=0;
                for(int p:{0,1}){
                    if(save.setup[p]<=margin)
                        gain=max(gain,save.late[p].a-t.late[p].a+.45*(save.late[p].s-t.late[p].s));
                    loss=max(loss,save.early[p].a-t.early[p].a);
                }
                tr.change(i,old);t=save;
                if(gain<cost+.006||t.hslack<floor+loss)continue;
                double risk=stress-.19*t.slack;
                if(urgency>0)risk+=bias+min(gain-cost,.18)*.6;
                proposals.push_back({i,next,risk});
            }
            if(proposals.empty())break;
            budget=setting("ECO_CHECKS",24);
            accepted=0;
            if(transitionLimit>0){
                stable_sort(proposals.begin(),proposals.end(),[](auto a,auto b){return a.risk>b.risk;});
                budget=setting("SLEW_CHECKS",42);
                if(fraction>0){
                    // Reserve an area budget relative to movable logic.
                    // Large memories cannot subsidize unrelated drive changes.
                    double room=0;
                    for(int i:d.logic)room+=fraction*d.cells[i].m->area();
                    size_t count=0;
                    for(auto p:proposals){
                        double area=p.m->area()-d.cells[p.i].m->area();
                        if(area>room)continue;
                        room-=area;
                        proposals[count++]=p;
                    }
                    proposals.resize(count);
                }
            }
            guard.record(sta,transitionLimit>0?min(margin,setting("SLEW_RESERVE",.155)):margin,
                         floor,.009,.005);
            int offered=proposals.size();
            if(transitionLimit>0)prune(setting("SLEW_PRUNE",0),radius);
            else if(int n=setting("ECO_PRUNE",0))prune(n,radius);
            attempt(0,proposals.size(),radius);
            sta.analyze(-1);
            cerr<<"Late sizing "<<pass<<" upgrades "<<accepted<<"/"<<offered
                <<" area delta "<<d.area()-start<<" setup "<<sta.ends.front().slack
                <<" hold "<<sta.shorts.front().slack<<endl;
            if(!accepted)break;
        }
        d.report("refined");
    }

    struct Limits {double cap=0,slew=0;};
    using OutputLimits=map<pair<string,string>,Limits>;
    OutputLimits readLimits()const{
        OutputLimits limits;
        ifstream file("limits");
        string master,pin;
        Limits lim;
        while(file>>master>>pin>>lim.cap>>lim.slew)limits[{master,pin}]=lim;
        return limits;
    }

#include "capacitance.hpp"
    // For a highly loaded register output or a saturated combinational
    // driver, put the fanout on a local buffer. Retain the source master,
    // external signal names and all clocks. Bound the extra movable area.
    void splitLoads(double fraction,bool finalPass=false,double target=0,int attempts=3,set<int> skip={}){
        OutputLimits limits=readLimits();
        if(limits.empty())return;
        if(target>0)sta.ioFraction=setting("BALANCE_IO",sta.ioFraction);
        sta.analyze(-1);
        TimingGuard reserve;
        if(target>0)reserve.record(sta,setting("BALANCE_GUARD",min(.47,.2*d.period)),.112,.003,.002);
        else reserve.record(sta,.16,.14,.005,.003);
        struct Option {int j,drive;double benefit;};
        vector<Option> todo;
        double start=d.area(),room=0;
        for(int i:d.logic)room+=fraction*d.cells[i].m->area();
        double excess=setting("SPLIT_RATIO",1.9),seqRatio=setting("SPLIT_REG",1.32);
        size_t minPins=finalPass?2:4;
        if(finalPass)excess=setting("LOAD_RATIO",1.26);
        if(target>0)excess=seqRatio=target;
        for(int j:sta.order){
            auto &n=d.nets[j];auto &t=sta.t[j];
            if(n.clk||n.pins.size()<minPins)continue;
            if(target>0){
                if(skip.count(j)||t.slack<setting("BALANCE_SLACK",.20))continue;
            }else if(t.hslack<.215||t.slack<.19)continue;
            auto src=n.pins.front();
            auto &c=d.cells[src.i];
            if(c.io||c.m->block||(!target&&!c.m->seq&&c.m->ports.size()<3))continue;
            auto a=limits.find({c.m->name,d.port(src).name});
            if(a==limits.end()||a->second.cap<=0)continue;
            double stress=t.cap/a->second.cap;
            if(stress<(c.m->seq?seqRatio:excess))continue;
            for(auto [k,m]:d.buf){
                if(d.forbidden.count(m->name))continue;
                auto b=limits.find({m->name,m->ports[1].name});
                if(b==limits.end()||b->second.cap<t.cap*(target>0?1.14:1.035))continue;
                todo.push_back({j,k,(stress-.5)/m->area()});
                break;
            }
        }
        if(todo.empty())return;
        stable_sort(todo.begin(),todo.end(),[](auto &a,auto &b){return a.benefit>b.benefit;});
        int first=d.cells.size(),base=d.nets.size(),serial=tr.next;
        vector<int> changed;
        for(auto u:todo){
            auto m=d.buf.at(u.drive);
            if(m->area()>room)continue;
            auto &n=d.nets[u.j];
            Term src=n.pins.front();
            vector<Term> sinks(n.pins.begin()+1,n.pins.end());
            Pt a=d.pos(src),delta=tr.median(sinks)-a;
            Pt center=a+delta*min(.5,setting("SPLIT_REACH",15.)/max(.1,delta.len()));
            int i=d.cells.size();
            auto [x,y]=l.vacancy(i,m,center,target>0?setting("BALANCE_REACH",58.):finalPass?setting("LOAD_RADIUS",22.):7.);
            if(x<0)continue;
            Term input=tr.buffer(move(sinks),u.drive,center);
            int j=d.nets.size()-1;
            d.nets[u.j].pins={src,input};
            // The name stays on the net carrying the original loads,
            // which include any primary output.
            swap(d.nets[u.j].name,d.nets[j].name);
            l.assign(i,x,y,0);
            room-=m->area();
            changed.push_back(u.j);
        }
        if(changed.empty())return;
        d.link();
        sta.analyze(-1);
        int pads=0;
        // Removing a severe overload can make an early path too fast.
        // Spend a little of the reserved area on the repeater input.
        if(target>0&&!reserve.accepts(sta)){
            Delay delay(tr,sta.models);
            map<int,double> pad;
            for(auto e:sta.shorts){
                double deficit=reserve.early[reserve.key(e)]-e.slack;
                if(deficit<=0)continue;
                for(int x=e.j*2+e.p;x>=0&&!d.nets[x/2].clk;x=sta.t[x/2].early[x%2].prev){
                    if(x/2<base)continue;
                    int k=x/2-base;
                    pad[k]=max(pad[k],deficit);
                    break;
                }
            }
            if(delay.slow&&delay.step>0)for(auto [k,deficit]:pad){
                Term input{first+k,0};
                Pt p=d.pos(input);
                int steps=clamp(int(ceil((deficit+.018)/delay.step)),1,8);
                for(int m=0;m<steps&&room>=delay.slow->area();m++){
                    int i=d.cells.size();
                    auto [a,b]=l.vacancy(i,delay.slow,p,10.);
                    if(a<0)break;
                    input=delay.chain({input},1,p,false);
                    l.assign(i,a,b,0);
                    room-=delay.slow->area();
                    p=d.pos(input);
                    pads++;
                }
                d.nets[changed[k]].pins[1]=input;
            }
            if(pads){
                d.link();
                sta.analyze(-1);
                cerr<<"Compensating delay "<<pads<<" at "<<pad.size()<<" drivers"<<endl;
            }
        }
        if(!reserve.accepts(sta)){
            // Trace each broken check to all candidate repeaters along
            // its path. Roll back the whole batch before trying a subset.
            size_t previous=skip.size();
            if(target>0&&attempts>1){
                for(bool early:{false,true}){
                    vector<char> marked(2*d.nets.size());
                    for(auto e:(early?sta.shorts:sta.ends)){
                        if(e.slack>=(early?reserve.early:reserve.late)[reserve.key(e)])continue;
                        int x=2*e.j+e.p;
                        while(x>=0&&!marked[x]&&!d.nets[x/2].clk){
                            marked[x]=1;
                            if(x/2>=base&&x/2-base<int(changed.size()))skip.insert(changed[x/2-base]);
                            auto &t=sta.t[x/2];x=(early?t.early:t.late)[x%2].prev;
                        }
                    }
                }
            }
            for(int k=0;k<int(changed.size());k++){
                int j=changed[k],i=first+k;
                fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
                auto out=d.nets[j].pins.front();
                d.nets[j].pins=move(d.nets[base+k].pins);
                d.nets[j].pins.front()=out;
                swap(d.nets[j].name,d.nets[base+k].name);
            }
            for(int i=first+changed.size();i<int(d.cells.size());i++)
                fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
            tr.next=serial;
            d.cells.resize(first);d.nets.resize(base);
            d.logic.resize(d.logic.size()-changed.size()-pads);
            d.link();
            if(skip.size()>previous){
                cerr<<"Retry load split excluding "<<skip.size()<<" timing risks"<<endl;
                return splitLoads(fraction,finalPass,target,attempts-1,move(skip));
            }
        }
        cerr<<"Load buffers "<<(d.cells.size()>size_t(first)?changed.size():0)<<"/"<<changed.size()<<" of "<<todo.size()
            <<" area delta "<<d.area()-start<<endl;
        d.report("refined");
    }

    // Limit the extra movable area used for electrical repairs. A net can
    // have plenty of timing margin and still overload its output pin.
    // Compare before/after overload, giving credit for relief on both
    // limits. Score cheap steps first, then recheck timing on all paths.
    void electrical(double fraction,double savings,double reclaimed=0.,double setup=.14){
        OutputLimits limits=readLimits();
        if(limits.empty())return;
        sta.analyze(-1);
        if(sta.shorts.empty()||sta.ends.empty())return;
        double start=d.area(),movable=0;
        for(int i:d.logic)movable+=d.cells[i].m->area();
        // Reinvest at most half of the area recovered from selector banks.
        double room=fraction*movable+min(setting("SELECT_CREDIT",.0017)*movable,.5*savings);
        // Reduce pressure near the lumped-load threshold. The coarse
        // tree often overestimates the capacitance seen by a driver.
        if(reclaimed>0)room=reclaimed;
        auto overload=[&](double v,double limit){
            if(limit<=0||v<=limit)return 0.;
            double excess=v/limit-1.;
            if(reclaimed>0)return excess*excess;
            return min(1.,4.*excess)+.5*min(2.,excess);
        };
        for(int j:sta.order){
            auto &n=d.nets[j];auto &t=sta.t[j];
            if(n.clk||n.pins.size()<2||t.hslack<.14||t.slack<.12)continue;
            if(reclaimed>0&&(t.hslack<.20||t.slack<.18))continue;
            auto out=n.pins.front();auto &c=d.cells[out.i];
            if(c.io||c.m->seq||c.m->block)continue;
            auto old=c.m;
            string port=old->ports[out.p].name;
            auto stress=[&](Master *m){
                auto it=limits.find({m->name,port});
                if(it==limits.end())return -1.;
                auto l=it->second;
                return overload(t.cap,l.cap)+overload(max(t.late[0].s,t.late[1].s),l.slew);
            };
            double a=stress(old);
            if(a<=(reclaimed>0?.12:0.)||count_if(old->ports.begin(),old->ports.end(),[](auto &p){return p.out;})!=1)continue;
            auto next=tr.stronger(out.i);
            if(next==old||next->area()<old->area())continue;
            auto saved=t;
            preview(out.i,next,j);
            double b=stress(next);
            tr.change(out.i,old);t=saved;
            if(b>=0&&a>b)proposals.push_back({out.i,next,(a-b)/(.25+next->area()-old->area())});
        }
        stable_sort(proposals.begin(),proposals.end(),[](auto a,auto b){return a.risk>b.risk;});
        int count=0;
        for(auto u:proposals){
            double cost=u.m->area()-d.cells[u.i].m->area();
            if(cost>room)continue;
            room-=cost;
            proposals[count++]=u;
        }
        proposals.resize(count);
        guard.record(sta,setup,.14,.004,.003);
        budget=12;accepted=0;
        prune(4,6.);
        attempt(0,proposals.size(),6.);
        cerr<<(reclaimed>0?"Residual upgrades ":"Electrical upgrades ")<<accepted<<"/"<<count<<" area delta "<<d.area()-start<<endl;
    }

    // Replace a private positive-buffer / inverter pair by one inverter
    // at the repeater site. An explicit function match preserves phase.
    // Keep the output net and its original sink. Avoid sequential sinks
    // so the operation cannot remove an intended hold-delay element.
    void combine(double margin){
        OutputLimits limits=readLimits();
        if(limits.empty())return;
        map<int,Master*> invert;
        for(auto &[name,m]:d.lib)
            if(!m.block&&!m.seq&&m.ports.size()==2&&!m.ports[0].out&&m.ports[1].out&&
               m.func=="!"+m.ports[0].name&&!d.forbidden.count(name))invert[m.drive]=&m;
        sta.analyze(-1);
        if(sta.ends.empty()||sta.shorts.empty())return;
        guard.record(sta,min(margin,.16),.145,.005,.004);
        double start=d.area();
        struct Pair {int i,h,j,y;Master *orig;Pt pos;};
        vector<Pair> plan;
        for(int j:sta.order){
            auto &n=d.nets[j];
            if(n.clk||n.pins.size()!=2||sta.t[j].slack<margin||sta.t[j].hslack<.17)continue;
            int i=n.pins[0].i,h=n.pins[1].i;
            auto &b=d.cells[i];auto &c=d.cells[h];
            if(b.io||c.io||b.m->seq||c.m->seq||b.m->ports.size()!=2||c.m->ports.size()!=2||
               n.pins[0].p!=1||n.pins[1].p!=0||b.m->func!=b.m->ports[0].name||
               c.m->func!="!"+c.m->ports[0].name||!invert.count(b.m->drive))continue;
            int x=b.nets[0],y=c.nets[1];
            if(x<0||y<0||d.nets[x].clk||d.nets[y].clk||d.nets[y].pins.size()!=2||
               !d.cells[d.nets[y].pins[1].i].io||sta.t[x].slack<margin)continue;
            Master *m=invert.at(b.m->drive);
            if(m->w>b.m->w||m->area()>=c.m->area()+b.m->area())continue;
            auto a=limits.find({m->name,m->ports[1].name});
            if(a==limits.end()||a->second.cap<=0)continue;
            double load=(sta.t[j].len+sta.t[y].len)*sta.wirecap+1.;
            if(load>setting("MERGE_CAP",.90)*a->second.cap)continue;
            auto src=d.nets[x].pins.front();
            auto cap=limits.find({d.cells[src.i].m->name,d.port(src).name});
            double extra=m->ports[0].cap-b.m->ports[0].cap;
            if(cap!=limits.end()&&cap->second.cap>0&&extra>0&&sta.t[x].cap+extra>cap->second.cap)continue;
            plan.push_back({i,h,j,y,b.m,b.r});
            b.m=m;b.r=l.coord(l.x[i],l.y[i],lround(m->w/d.sx));
            c.io=true;
            n.pins.clear();
            d.nets[y].pins[0]={i,1};
        }
        if(plan.empty())return;
        d.link();
        sta.analyze(-1);
        auto undo=[&](Pair p){
            d.cells[p.i].m=p.orig;d.cells[p.i].r=p.pos;
            d.cells[p.h].io=false;
            d.nets[p.j].pins={{p.i,1},{p.h,0}};
            d.nets[p.y].pins[0]={p.h,1};
        };
        int count=0;
        for(auto p:plan){
            auto &t=sta.t[p.y];
            if(t.slack<min(.16,margin)||max(t.late[0].s,t.late[1].s)>setting("MERGE_SLEW",.16))
                undo(p);
            else count++;
        }
        if(count<int(plan.size())){d.link();sta.analyze(-1);}
        if(!guard.accepts(sta)){
            for(auto p:plan)undo(p);
            d.link();count=0;
        }else{
            for(auto p:plan)if(d.cells[p.h].io){
                fill_n(&l.occ[l.y[p.h]][l.x[p.h]],l.w[p.h],-1);
                stretch(p.i,d.cells[p.i].m,l.x[p.i],l.y[p.i],lround(d.cells[p.i].m->w/d.sx),d.cells[p.i].flip);
            }
            d.logic.erase(remove_if(d.logic.begin(),d.logic.end(),[&](int i){return d.cells[i].io;}),d.logic.end());
        }
        cerr<<"Combined output stages "<<count<<"/"<<plan.size()<<" area delta "<<d.area()-start<<endl;
        d.report("refined");
    }

    // When a repeater is separated from its entire load cluster, the
    // access wire carries the full capacitance of the tree. Move it into
    // the cluster if the input route can absorb the displacement. Keep
    // sequential loads fixed and guard the timing of both affected nets.
    void centerDrivers(double threshold){
        sta.analyze(-1);
        if(sta.ends.empty()||sta.shorts.empty())return;
        vector<pair<double,int>> queue;
        auto gap=[&](int j){
            auto &p=d.nets[j].pins;
            double r=1e9;
            Pt a=d.pos(p.front());
            for(size_t k=1;k<p.size();k++)r=min(r,(a-d.pos(p[k])).len());
            return r;
        };
        for(int j:sta.order){
            auto &n=d.nets[j];auto &t=sta.t[j];
            if(n.clk||n.pins.size()<8||t.cap<75||t.hslack<.25||t.slack<.14)continue;
            auto &c=d.cells[n.pins.front().i];
            if(c.io||c.m->seq||c.m->ports.size()!=2||c.m->func!=c.m->ports[0].name)continue;
            int x=c.nets[0];
            if(x<0||d.nets[x].clk||sta.t[x].hslack<.19||sta.t[x].slack<.14)continue;
            if(any_of(n.pins.begin()+1,n.pins.end(),[&](Term p){
                return d.cells[p.i].io||d.cells[p.i].m->block;
            }))continue;
            double risk=t.cap*gap(j)*.0025*.001;
            if(risk>threshold)queue.emplace_back(-risk,j);
        }
        sort(queue.begin(),queue.end());
        if(queue.empty())return;
        ConeTiming timer(sta,.22,true,.13);
        timer.guard.record(sta,.225,.17,.005,.003);
        struct Move {int i,x,y,flip;};
        vector<Move> undo;
        double length=0,relief=0;
        int count=0;
        for(auto [risk,j]:queue){
            if(++count>setting("CENTER_LIMIT",130))break;
            auto &n=d.nets[j];
            int i=n.pins.front().i;
            auto &cell=d.cells[i];
            int x=cell.nets[0];
            Pt src=d.pos(n.pins.front());
            vector<Term> loads(n.pins.begin()+1,n.pins.end());
            Pt center=tr.median(loads);
            auto nearest=min_element(loads.begin(),loads.end(),[&](Term a,Term b){
                return (d.pos(a)-src).len()<(d.pos(b)-src).len();
            });
            Pt close=d.pos(*nearest),orig=cell.r;
            double old=gap(j),best=0,delta=0,benefit=0;
            int bestX=-1,bestY=0;
            // Only the geometry changes here. Recompute both affected
            // rectilinear trees when estimating the load at a trial site.
            auto lengthOf=[&](int id){
                auto &net=d.nets[id];
                double len=0;
                for(auto [a,b]:d.mst(net.pins))len+=(d.pos(net.pins[a])-d.pos(net.pins[b])).len();
                return len*.89+.14*d.bounds(id).hp();
            };
            for(Pt p:{center,close,(center+close)*.5,(orig+center)*.5,(orig+close)*.5}){
                double radius=13.;
                int a=-1,b=0;
                l.candidates(i,p,0,radius,[&](int u,int v){
                    double dist=(l.coord(u,v,l.w[i])-p).len();
                    if(dist<radius){a=u;b=v;radius=dist;}
                });
                if(a<0)continue;
                cell.r=l.coord(a,b,l.w[i]);
                double in=lengthOf(x)-sta.t[x].len,out=lengthOf(j)-sta.t[j].len;
                double saved=old-gap(j);
                cell.r=orig;
                double score=.55*saved-out-in-.5*max(0.,in);
                if(in+out>15||in>35||saved<.25*old||score<=best)continue;
                best=score;bestX=a;bestY=b;delta=in+out;benefit=saved;
            }
            if(bestX<0)continue;
            Move move{i,l.x[i],l.y[i],cell.flip};
            stretch(i,cell.m,bestX,bestY,l.w[i],cell.flip);
            double gain=0;
            if(timer.evaluate(i,gain)&&gain>=-1e-6){
                timer.accept();undo.push_back(move);
                length+=delta;relief+=benefit;
            }else{
                timer.reject();stretch(i,cell.m,move.x,move.y,l.w[i],move.flip);
            }
        }
        if(!timer.verify()){
            for(auto it=undo.rbegin();it!=undo.rend();it++)
                stretch(it->i,d.cells[it->i].m,it->x,it->y,l.w[it->i],it->flip);
            cerr<<"Discarded buffer moves after full timing check"<<endl;
            return;
        }
        cerr<<"Centered buffers "<<undo.size()<<"/"<<queue.size()<<" gap saved "<<relief
            <<" length delta "<<length<<endl;
        d.report("refined");
    }

    // A partial clock offset exposes both sequential and output paths.
    // Rank cheap waveform previews, then measure changes across every
    // affected endpoint. The final full timing pass validates the sweep.
    void focus(int checks,bool broad=false){
        if(broad)sta.ioFraction=setting("CONE_LATENCY",.78);
        sta.analyze(-1);
        if(sta.ends.empty()||sta.shorts.empty())return;
        double initial=sta.ends.front().slack;
        double window=setting("PATH_WINDOW",.13);
        double floor=broad?.126:setting("PATH_HOLD",.13);
        double target=broad?min(setting("CONE_MARGIN",.16),initial+.21):min(initial+window,.115);
        if(initial>=target)return;
        double room=broad?0:1e30,start=d.area();
        const double fraction=setting("CONE_AREA",.00048);
        if(broad)for(int i:d.logic)room+=d.cells[i].m->area()*fraction;
        for(int j:sta.order){
            auto &n=d.nets[j];auto &t=sta.t[j];
            if(n.clk||n.pins.size()<2||t.slack>=target||t.hslack<floor)continue;
            int i=n.pins[0].i;
            auto &c=d.cells[i];
            if(c.io||c.m->seq||c.m->block)continue;
            if(count_if(c.m->ports.begin(),c.m->ports.end(),[](auto &p){return p.out;})!=1)continue;
            auto old=c.m,next=tr.stronger(i);
            if(old==next)continue;
            auto before=t;
            double price=penalty(i,next);
            preview(i,next,j);
            double priority=0;
            for(int p:{0,1})if(before.setup[p]<target){
                auto a=before.late[p],b=t.late[p];
                double benefit=a.a-b.a+(broad?.55:.45)*(a.s-b.s);
                if(broad)priority=max(priority,(benefit-.17*price)*(target-before.setup[p]));
                else priority=max(priority,benefit*(target-before.setup[p])/window);
            }
            tr.change(i,old);t=before;
            if(priority>(broad?0.:.001))proposals.push_back({i,next,broad?priority:priority-.25*price});
        }
        stable_sort(proposals.begin(),proposals.end(),[](auto a,auto b){return a.risk>b.risk;});
        double stamp=seconds();
        ConeTiming timer(sta,target,broad,floor);
        double best=initial;
        vector<Change> undo;
        int trials=0;
        for(auto edit:proposals){
            if(trials>=checks)break;
            double area=edit.m->area()-d.cells[edit.i].m->area();
            if(area>room||!place(edit.i,edit.m,setting("ECO_RADIUS",6.),undo))continue;
            trials++;
            double gain=0;
            bool good=timer.evaluate(edit.i,gain);
            if(!broad)for(auto e:sta.ends)if(e.slack<best-.0002)good=false;
            if(good&&gain>(broad?setting("CONE_GAIN",.000025)*max(1.,area):1e-6)){
                timer.accept();room-=area;
                if(!broad)best=max(best,*min_element(timer.setup.begin(),timer.setup.end()));
            }else{
                timer.reject();
                auto &u=undo.back();
                stretch(u.i,u.original,u.x,u.y,u.w,u.flip);
                undo.pop_back();
            }
        }
        if(!timer.verify()){
            for(auto it=undo.rbegin();it!=undo.rend();it++)
                stretch(it->i,it->original,it->x,it->y,it->w,it->flip);
            cerr<<"Discarded cone sweep after full timing check"<<endl;
            return;
        }
        cerr<<(broad?"Cone sizing ":"Endpoint sizing ")<<undo.size()<<"/"<<trials<<" of "<<proposals.size()<<" area delta "<<d.area()-start
            <<" setup "<<initial<<" -> "<<sta.ends.front().slack<<" seconds "<<seconds()-stamp<<endl;
        d.report("refined");
    }

    // Check paths between external pins with both boundaries aligned to
    // mean propagated clock arrival. At zero I/O latency a register path
    // can mask a long input path to the same output. Use both timing
    // models for acceptance and only spend area on exposed cones.
    void boundary(int checks,double fraction,double reserve){
        STA aligned(d,sta.models);
        aligned.ioFraction=fraction;
        aligned.analyze(-1);
        if(aligned.shorts.empty()||aligned.ends.empty())return;
        TimingGuard alignedGuard;
        alignedGuard.record(aligned,reserve,.13,.006,.004);
        // Trace each polarity back to the first sequential or port source.
        vector<char> active(d.nets.size());
        vector<double> impact(d.nets.size());
        double worst=reserve;
        int paths=0;
        set<int> outputs;
        for(auto e:aligned.ends){
            if(e.slack>=reserve)break;
            if(!d.cells[e.i].io)continue;
            vector<int> edges;
            for(int x=2*e.j+e.p;x>=0;){
                auto &n=d.nets[x/2];
                auto &src=d.cells[n.pins[0].i];
                if(src.io){
                    if(n.clk)break;
                    outputs.insert(e.i);
                    paths++;worst=min(worst,e.slack);
                    for(int j:edges){
                        active[j]=true;
                        impact[j]+=reserve-e.slack;
                    }
                    break;
                }
                if(src.m->seq||src.m->block||n.clk)break;
                edges.push_back(x/2);
                if(edges.size()>d.nets.size())throw runtime_error("Cyclic boundary path");
                x=aligned.t[x/2].late[x%2].prev;
            }
        }
        if(outputs.empty())return;
        auto score=[&](){
            double loss=0;
            for(auto e:aligned.ends){
                if(e.slack>=reserve)break;
                if(outputs.count(e.i))loss+=(reserve-e.slack)*(reserve-e.slack);
            }
            return loss;
        };
        sta.analyze(-1);
        guard.record(sta,.145,.135,.005,.004);
        vector<Upgrade> list;
        for(int j:sta.order)if(active[j]){
            auto &n=d.nets[j];
            int i=n.pins[0].i;
            auto &c=d.cells[i];
            if(sta.t[j].hslack<.14||aligned.t[j].hslack<.14)continue;
            if(count_if(c.m->ports.begin(),c.m->ports.end(),[](auto &p){return p.out;})!=1)continue;
            auto orig=c.m,next=tr.stronger(i);
            if(next==orig)continue;
            auto before=sta.t[j];
            double price=penalty(i,next);
            preview(i,next,j);
            double saved=0;
            for(int p:{0,1}){
                auto a=before.late[p],b=sta.t[j].late[p];
                saved=max(saved,a.a-b.a+.4*(a.s-b.s));
            }
            tr.change(i,orig);sta.t[j]=before;
            list.push_back({i,next,(saved-.25*price)*sqrt(impact[j])});
        }
        stable_sort(list.begin(),list.end(),[](auto a,auto b){return a.risk>b.risk;});
        double loss=score(),initial=loss,start=d.area();
        int tried=0,kept=0;
        for(auto edit:list){
            if(tried>=checks)break;
            vector<Change> undo;
            if(!place(edit.i,edit.m,setting("ECO_RADIUS",6.),undo))continue;
            tried++;
            aligned.analyze(-1);
            double next=score();
            if(next+1e-6<loss&&alignedGuard.accepts(aligned)){
                sta.analyze(-1);
                if(guard.accepts(sta)){kept++;loss=next;continue;}
            }
            auto &u=undo.front();
            stretch(u.i,u.original,u.x,u.y,u.w,u.flip);
        }
        cerr<<"Boundary sizing "<<kept<<"/"<<tried<<" of "<<list.size()
            <<" paths "<<paths<<" at "<<worst<<" deficit "<<initial<<" -> "<<loss
            <<" area delta "<<d.area()-start<<endl;
        d.report("refined");
    }

    // Downsize light, high-slack nets once their physical span is known.
    // A shrinking master always fits inside its previous legal interval.
    // The endpoint guard catches cumulative delay in series paths.
    void recover(double margin,bool finalPass=false){
        // Buffers added for electrical isolation can leave their source
        // oversized. Require explicit load headroom before reclaiming area.
        auto limits=finalPass?readLimits():OutputLimits{};
        double span=finalPass?setting("RECHECK_SPAN",240):setting("LIGHT_SPAN",240);
        sta.analyze(-1);
        double limit=finalPass?setting("RECHECK_SLEW",.135):setting("LIGHT_SLEW",.15);
        double start=d.area();
        if(sta.ends.empty()||sta.shorts.empty())return;
        proposals.clear();
        for(int j:sta.order){
            auto &n=d.nets[j];auto &t=sta.t[j];
            if(n.clk||n.pins.size()<2||t.slack<margin||t.hslack<.155||
               t.len>span)continue;
            auto pin=n.pins[0];int i=pin.i;
            auto &c=d.cells[i];
            if(c.io||c.m->seq||c.m->block||c.m->drive<2)continue;
            if(count_if(c.m->ports.begin(),c.m->ports.end(),[](auto &p){return p.out;})!=1)continue;
            auto old=c.m,next=tr.size(i,old->drive/2);
            if(next==old||next->area()>=old->area())continue;
            if(finalPass){
                auto it=limits.find({next->name,d.port(pin).name});
                if(it==limits.end()||t.cap>setting("RECHECK_CAP",.84)*it->second.cap)continue;
            }
            auto save=t;preview(i,next,j);
            bool ok=true;
            for(int p:{0,1}){
                double loss=t.late[p].a-save.late[p].a;
                if(t.late[p].s>limit||save.setup[p]<margin+loss+.5*t.late[p].s)
                    ok=false;
            }
            tr.change(i,old);t=save;
            if(ok)proposals.push_back({i,next});
        }
        if(proposals.empty())return;
        budget=setting("LIGHT_CHECKS",16);accepted=0;
        guard.record(sta,margin,.145,.006,.005);
        int offered=proposals.size();
        if(finalPass)prune(3,2.);
        attempt(0,proposals.size(),2.);
        cerr<<(finalPass?"Final recovery ":"Light load recovery ")<<accepted<<"/"<<offered
            <<" area delta "<<d.area()-start<<endl;
        d.report("refined");
    }
};

inline void repairLoads(Trees &opt,Legal &l,Library &models){
    Circuit &d=opt.d;
    // Sizing a load can in turn overload its input driver. Recompute
    // timing and fanout between rounds, then revisit the critical cone.
    if(double limit=setting("LOAD_BUDGET",0);limit>0){
        int n=clamp(int(setting("LOAD_ROUNDS",2)),1,4);
        for(int pass=0;pass<n;pass++){
            double area=d.area();
            LateSizing(opt,l,models).electrical(limit/n,0,0,min(.45,.19*d.period));
            if(d.area()==area)break;
        }
        if(double split=setting("LOAD_SPLIT",0))LateSizing(opt,l,models).splitLoads(split,true);
        if(int checks=setting("CONE_CHECKS",0))LateSizing(opt,l,models).focus(min(checks,900),true);
    }
}

inline void balanceLoads(Trees &opt,Legal &l,Library &models,bool late=false){
    double fraction=setting(late?"LAST_BALANCE":"BALANCE",0);
    if(fraction<=0)return;
    double ratio=clamp(setting("BALANCE_CAP",.93),.75,1.3);
    LateSizing(opt,l,models).balance(fraction*.55,ratio,setting("BALANCE_RECOVER",.76));
    if(double t=setting("BALANCE_SPLIT",1.05);t>0)
        LateSizing(opt,l,models).splitLoads(fraction*.35,true,t);
    LateSizing(opt,l,models).balance(fraction*.10,ratio,0.);
}
