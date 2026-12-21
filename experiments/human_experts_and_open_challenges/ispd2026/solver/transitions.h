#pragma once
#include "power.h"
// Transition density sensitivity. A pulse too short for a slow output
// will not switch all of the capacitance in its downstream logic cone.
// Smooth the transition between activity and slew limited switching.
struct EnergyRate {
    float demand=0,downstream=0,slope=0;
};
vector<EnergyRate> rate;
float sustainable(float demand,float slew){
    float r=slew*demand/period;
    if(r<.25f)return demand;
    if(r>4.f)return period/slew;
    float r2=r*r,r4=r2*r2;
    return demand/sqrtf(sqrtf(sqrtf(1+r4*r4)));
}
void propagateRate(int i){
    auto &g=inst[i];auto &m=g.cell();
    if(m.macro||m.tie||g.io)return;
    if(m.ni<0||m.ni>9)fail("Unsupported activity-model input count");
    float prob[512];
    int n=1<<m.ni;
    prob[0]=1;
    for(int j=0;j<m.ni;j++){
        float a=activity[g.base+j].duty;
        for(int k=0;k<(1<<j);k++){
            prob[k+(1<<j)]=prob[k]*a;
            prob[k]-=prob[k+(1<<j)];
        }
        auto &q=m.ports[j];
        rate[g.base+j].slope=4.08f*activity[g.base+j].density*q.slope;
        rate[g.base+j].downstream=q.energy*4.08f;
    }
    for(int p=g.out();p<g.end();p++){
        auto &e=rate[p];auto &q=port(p);
        int j=pin[p].net;
        e.downstream=meanrf(loadRF(p))+q.energy*4.08f;
        if(j>=0&&!net[j].clock){
            for(int s:net[j].sinks){
                if(source[s]!=p)continue;
                if(gate(s).cell().seq){
                    e.downstream+=4.08f*port(s).energy;
                    e.slope+=4.08f*activity[s].density*port(s).slope;
                    continue;
                }
                e.downstream+=rate[s].downstream;
                e.slope+=rate[s].slope;
            }
        }
        if(m.seq||q.truth.empty())continue;
        float sens[10]={};
        for(int h=0;h<m.ni;h++){
            auto influence=q.truth.data()+n*(h+1);
            for(int z=0;z<n;z++)sens[h]+=prob[z]*influence[z];
            e.demand+=sens[h]*activity[g.base+h].density;
        }
        float filt=min(1.f,activity[p].density/max(1.e-8f,e.demand));
        float damp=.76f*filt*filt*filt;
        for(int h=0;h<m.ni;h++){
            auto &a=rate[g.base+h];
            a.downstream+=e.downstream*sens[h]*damp;
            a.slope+=4.08f*q.slope*activity[p].density/m.ni;
        }
    }
}
void switchingRates(){
    rate.assign(pin.size(),{});
    #pragma omp parallel
    {
        for(int n=int(levels.size())-1;n>=0;n--){
            auto &l=levels[n];
            #pragma omp for schedule(dynamic,128)
            for(int k=0;k<int(l.size());k++)if(!inst[l[k]].cell().seq)propagateRate(l[k]);
        }
        #pragma omp for schedule(dynamic,256)
        for(int k=0;k<int(topo.size());k++)if(inst[topo[k]].cell().seq)propagateRate(topo[k]);
    }
}
float transitionDelta(int p,RF slews){
    auto &e=rate[p];
    float before=meanrf(sta[p].slew),after=meanrf(slews);
    float delta=e.slope*(max(8.f,after)-max(8.f,before));
    if(e.demand>.3f){
        float reduction=sustainable(e.demand,after)-sustainable(e.demand,before);
        delta+=reduction*min(150.f,e.downstream);
    }
    return delta;
}
