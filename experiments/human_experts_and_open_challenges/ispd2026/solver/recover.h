#pragma once
#include "window.h"

// The equivalent-cell table also permits lower-drive hold buffers.
// Try these only on ordinary sites with substantial positive slack.
// Keep each replacement inside the previous footprint.
void recoverSlack(){
    auto before=inst;
    computeActivity(16);activityCost();
    float price=4.08f*dynWeight*dynamicScale;
    double last=Window::objective(price);
    switchingRates();
    int count=0;
    for(int i=0;i<int(inst.size());i++){
        auto &g=inst[i];auto &m=g.cell();
        if(!m.buf||g.fixed||!m.repeater()||m.ni!=1||m.np()!=2)continue;
        int p=g.out(),d=source[g.base];
        if(d<0||pin[p].net<0||net[pin[p].net].clock||net[pin[p].net].unsafe)continue;
        float margin=min(sta[p].slack(),sta[d].slack());
        if(margin<max(20.f,.05f*period))continue;
        int pos=((g.y-rowY)/sy)*nx+(g.x-x0)/sx;
        auto first=available.begin()+pos;
        if(find(first,first+m.w/sx,2)!=first+m.w/sx)continue;
        float cost=.98f*energyCost(i,g.m);
        int choice=g.m;
        RF c=loadRF(p);
        for(int k:groups[m.group]){
            auto &a=lib[k];
            if(!a.name.starts_with("HB")||a.w>m.w||a.sumCap>m.sumCap*1.1f||worst(c)>.76f*a.ports[1].limit)continue;
            auto t=outputTiming(i,a,1,c,sta.data()+g.base);
            if(worst(t.slew)+rc[pin[p].net].slow>.78f*maxTransition)continue;
            float delay=0;
            for(int r=0;r<2;r++)
                delay=max(delay,t.at[r]-sta[p].at[r]+.35f*(t.slew[r]-sta[p].slew[r]));
            if(delay>min(.36f*margin,.15f*period))continue;
            float alt=energyCost(i,k)+.45f*dynWeight*dynamicScale*transitionDelta(p,t.slew);
            if(alt<cost){cost=alt;choice=k;}
        }
        if(g.m!=choice){g.m=choice;++count;}
    }
    if(!count)return;
    parasitics();propagate();computeActivity(16);
    double improvement=last-Window::objective(price);
    logmsg("Hold buffer trials ",count," gain ",improvement);
    if(improvement<.002){
        inst.swap(before);parasitics();propagate();
    }
}
