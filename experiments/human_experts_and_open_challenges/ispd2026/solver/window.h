#pragma once
#include "optimize.h"

namespace Window {
struct Action{
    int candidate=-1;
    float benefit=0;
};
struct Patch{
    int p;
    Timing next;
};
vector<int> order;
float fuzz=4;
float transitionWeight=.5f;
float loss(float slack){
    float d=slack-.2f*fuzz;
    if(d>=fuzz)return 0;
    if(d<=-fuzz)return -d;
    return .25f*(d-fuzz)*(d-fuzz)/fuzz;
}
struct Cone {
    vector<int> lookup,stamp;
    vector<Patch> diffs;
    vector<int> heap;
    int serial=0;
    int up[12],nup;
    RF delta[12];
    long long visited=0;
    Cone():lookup(pin.size(),-1),stamp(inst.size(),0){}
    void schedule(int i){
        if(stamp[i]==serial)return;
        stamp[i]=serial;
        heap.push_back(-order[i]);
        push_heap(heap.begin(),heap.end());
    }
    float endpointCost(int p,int i,const Master &m,Timing t){
        float req=required[p];
        if(!gate(p).io){
            const auto &q=(owner(p)==i?m:gate(p).cell()).ports[p-gate(p).base];
            float before=INF,after=INF;
            for(int r=0;r<2;r++){
                before=min(before,req-q.check(r,sta[p].slew[r])-sta[p].at[r]);
                after=min(after,req-q.check(r,t.slew[r])-t.at[r]);
            }
            return loss(after)-loss(before);
        }
        if(!io(owner(p)).outputTimed)return 0;
        t.req=sta[p].req;
        return loss(t.slack())-loss(sta[p].slack());
    }
    float sensitivity(int p,const Timing &t){
        auto &st=sta[p];auto &z=smoothed[p];
        float val=0;
        for(int r=0;r<2;r++)val+=z.arrival[r]*(t.at[r]-st.at[r])+z.slew[r]*(t.slew[r]-st.slew[r]);
        return val;
    }
    float trial(int i,int sel,int limit,bool save=false,const float *shift=nullptr){
        auto &g=inst[i];auto &m=g.cell();auto &a=lib[sel];
        for(auto &[p,t]:diffs)lookup[p]=-1;
        diffs.clear();serial++;nup=0;
        float cost=0;
        for(int k=0;k<m.ni;k++){
            int p=g.base+k,d=source[p];
            if(d<0)continue;
            if(m.seq){
                float before=INF,after=INF;
                for(int r=0;r<2;r++){
                    float slew=sta[p].slew[r],margin=required[p]-sta[p].at[r];
                    before=min(before,margin-m.ports[k].check(r,slew));
                    after=min(after,margin-a.ports[k].check(r,slew));
                }
                cost+=loss(after)-loss(before);
            }
            if((!shift||shift[k]==0)&&m.ports[k].cap==a.ports[k].cap)continue;
            int idx=0;
            for(;idx<nup;idx++)if(up[idx]==d)break;
            if(idx==nup){up[nup]=d;delta[nup++]={0,0};}
            for(int r=0;r<2;r++)delta[idx][r]+=a.ports[k].cap[r]-m.ports[k].cap[r]+(shift?shift[k]:0);
            schedule(owner(d));
        }
        if(shift)for(int p=g.out();p<g.end();p++){
            float x=shift[p-g.base];
            if(x!=0){up[nup]=p;delta[nup++]={x,x};}
        }
        schedule(i);
        int work=0;
        while(!heap.empty()){
            int id=topo[-heap.front()];pop_heap(heap.begin(),heap.end());heap.pop_back();
            auto &v=inst[id];auto &cell=id==i?a:v.cell();
            if(v.cell().macro){
                for(int h=0;h<nup;h++)if(owner(up[h])==id){
                    auto &z=smoothed[up[h]];
                    for(int r=0;r<2;r++)cost+=delta[h][r]*z.load[r];
                }
                continue;
            }
            Timing inputs[12];
            if(!cell.seq){
                for(int p=v.base;p<v.out();p++){
                    int d=source[p];
                    auto &t=inputs[p-v.base];
                    if(d<0||lookup[d]<0)t=sta[p];
                    else{
                        t=diffs[lookup[d]].next;
                        for(int r=0;r<2;r++){
                            t.at[r]+=wireDelay[p];
                            t.slew[r]+=wireSlew(wireDelay[p]);
                        }
                    }
                }
            }
            ++work;
            for(int p=v.out();p<v.end();p++){
                int j=pin[p].net;
                if(j<0||net[j].unsafe||net[j].clock)continue;
                auto old=loadRF(p),c=old;
                for(int h=0;h<nup;h++)if(up[h]==p)
                    for(int r=0;r<2;r++)c[r]+=delta[h][r];
                Timing t=outputTiming(id,cell,p-v.base,c,inputs);
                cost+=distalPenalty(p,t.slew)-distalPenalty(p,sta[p].slew);
                cost+=violationCost(cell.ports[p-v.base],c,t.slew)-violationCost(port(p),old,sta[p].slew);
                float da=0,ds=0;
                for(int r=0;r<2;r++){
                    da=max(da,abs(t.at[r]-sta[p].at[r]));
                    ds=max(ds,abs(t.slew[r]-sta[p].slew[r]));
                }
                if(ds>.1f)cost+=transitionWeight*dynWeight*dynamicScale*transitionDelta(p,t.slew);
                if(save){
                    lookup[p]=diffs.size();
                    diffs.push_back({p,t});
                }
                if((da<.02f&&ds<.05f)||sta[p].slack()>da+ds+4*fuzz)continue;
                if(work>=limit||net[j].sinks.size()>48){
                    cost+=sensitivity(p,t);continue;
                }
                if(!save){
                    lookup[p]=diffs.size();
                    diffs.push_back({p,t});
                }
                for(int s:net[j].sinks){
                    if(source[s]!=p)continue;
                    int h=owner(s);
                    if(inst[h].cell().seq||inst[h].io){
                        Timing end=t;
                        for(int r=0;r<2;r++){
                            end.at[r]+=wireDelay[s];
                            end.slew[r]+=wireSlew(wireDelay[s]);
                        }
                        cost+=endpointCost(s,i,a,end);
                    }else schedule(h);
                }
            }
        }
        visited+=work;
        return cost;
    }
    bool accept(int i,int k){
        float power=energyCost(i,k)-energyCost(i,inst[i].m);
        float dt=trial(i,k,1100,true);
        auto &g=inst[i];
        if(power+dt+.06f*(abs(power)+abs(dt))+.045f*abs(g.cell().w-lib[k].w)/sx>=-.06f)return false;
        centerSwap(i,k);
        commit(i);
        return true;
    }
    void commit(int i){
        auto &g=inst[i];
        if(g.cell().seq)for(int p=g.base;p<g.out();p++)if(!port(p).clk)endpoint(p);
        for(int h=0;h<nup;h++){
            int j=pin[up[h]].net;
            for(int r=0;r<2;r++)rc[j].c[r]+=delta[h][r];
        }
        for(auto &[p,t]:diffs){
            t.req=sta[p].req;sta[p]=t;
            for(int s:net[pin[p].net].sinks)if(source[s]==p){
                if(gate(s).cell().seq||gate(s).io)endpoint(s);
                else {
                    auto x=inputTiming(s);x.req=sta[s].req;sta[s]=x;
                }
            }
        }
    }
    Action evaluate(int i,int limit){
        auto &g=inst[i];auto &m=g.cell();
        if(g.fixed||m.tie||m.ni>9)return {};
        float slack=INF;
        for(int p=g.base;p<g.end();p++){
            int d=p>=g.out()?p:source[p];if(d<0)continue;
            slack=min(slack,sta[d].slack());
        }
        if(slack>7*fuzz)return {};
        Action best;
        int t=offset[i];
        float base=energyCost(i,g.m);
        for(int k:candidates[m.group]){
            float power=priceTable[t++]-base;
            if(k==g.m)continue;
            auto &alt=lib[k];
            if(alt.w>m.w*2+4*sx)continue;
            if(m.sumCap>0&&alt.sumCap>m.sumCap*2.8f)continue;
            float dt=trial(i,k,limit);
            float benefit=-power-dt-.11f*(abs(power)+abs(dt))-.02f*abs(m.w-alt.w)/sx;
            if(benefit>best.benefit+.03f)best={k,benefit};
        }
        return best;
    }
};
// Compare batches after legalization and a fresh activity propagation.
// Freeze the energy scale throughout so two placements are comparable.
double objective(float switchingWeight){
    double delay=0,leak=0,guard=0;
    for(int p:endpoints)delay+=max(0.f,-sta[p].slack());
    for(int i=0;i<int(inst.size());i++)if(!inst[i].fixed){
        auto &g=inst[i];leak+=leakage(i,g.cell());
        for(int p=g.out();p<g.end();p++)
            guard+=violationCost(port(p),loadRF(p),sta[p].slew)+distalPenalty(p,sta[p].slew);
    }
    double energy=reportPower(false);
    return (delay+leak*leakageWeight+energy*switchingWeight+guard)*80/delayScale;
}
void polish(int iters,int limit){
    order.resize(inst.size());
    for(int k=0;k<int(topo.size());k++)order[topo[k]]=k;
    vector<Action> act(inst.size());
    vector<int> moves;
    fuzz=clamp(.014f*period,4.f,15.f);
    vector<unique_ptr<Cone>> cones(omp_get_max_threads());
    computeActivity(16);activityCost();
    // Charge the full downstream switching response in the most
    // timing-sensitive regime, where fast slew can increase activity.
    float pressure=timingPressure();
    transitionWeight=.5f*(1+pressure);
    balancePower(pressure);
    float switchingWeight=4.08f*dynWeight*dynamicScale;
    double last=objective(switchingWeight);
    for(int pass=0;pass<iters;pass++){
        auto backup=inst;
        switchingRates();priceCandidates();
        long long visits=0;
        #pragma omp parallel reduction(+:visits)
        {
            auto &c=cones[omp_get_thread_num()];
            if(!c)c=make_unique<Cone>();
            c->visited=0;
            #pragma omp for schedule(dynamic,16)
            for(int i=0;i<int(inst.size());i++)act[i]=c->evaluate(i,limit);
            visits+=c->visited;
        }
        moves.clear();
        for(int i=0;i<int(inst.size());i++)if(act[i].candidate>=0)moves.push_back(i);
        sort(moves.begin(),moves.end(),[&](int i,int j){return act[i].benefit>act[j].benefit;});
        vector<unsigned char> taken(net.size(),0);
        int count=0;
        double sum=0;
        for(int i:moves){
            auto &g=inst[i];bool conflict=false;
            for(int p=g.base;p<g.end();p++){
                int j=pin[p].net;
                if(j>=0&&taken[j])conflict=true;
            }
            if(conflict)continue;
            if(!cones[0]->accept(i,act[i].candidate))continue;
            for(int p=g.base;p<g.end();p++){
                int j=pin[p].net;if(j>=0&&!net[j].clock&&net[j].sinks.size()<16)taken[j]=1;
            }
            sum+=act[i].benefit;count++;
            if(count>int(inst.size()/14))break;
        }
        logmsg("Window ",pass," visited ",visits," proposed ",moves.size()," accepted ",count," predicted ",sum);
        if(!count)break;
        legalize();
        parasitics();propagate();
        reportSTA("window");
        computeActivity(16);activityCost();
        double next=objective(switchingWeight);
        logmsg("Window improvement ",last-next);
        if(next>last){
            inst.swap(backup);
            parasitics();propagate();reportSTA("restore");
            break;
        }
        if(last-next<.023)break;
        last=next;
        computeGradient(fuzz,.45f);
    }
}
}

