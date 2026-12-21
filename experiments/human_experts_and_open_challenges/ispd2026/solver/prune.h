#pragma once
#include "move.h"

// Drop a buffer only after pricing the combined wire, all side loads,
// and a simultaneous size change at the parent.
struct Merge {
    float delta=0;
    int child=-1,newSize=-1;
};
Merge mergeTrial(int j,int s){
    auto &n=net[j];
    int i=owner(s);auto &b=inst[i];int k=pin[b.out()].net;
    auto &child=net[k];
    int count=int(n.sinks.size()+child.sinks.size())-1;
    if(count>min(maxFanout,40))return {};
    int d=n.drv,pid=owner(d);auto &g=inst[pid];auto &m=g.cell();
    if(g.io||m.macro||m.tie||g.fixed||m.np()!=m.ni+1)return {};
    int sinks[40],nt=0;
    for(int u:n.sinks)if(u!=s)sinks[nt++]=u;
    for(int u:child.sinks)sinks[nt++]=u;
    Point pt=loc(d);
    float length=estLength(pt,span(sinks,count))*wireFactor;
    float cWire=wireC*length+.062f*count;
    RF load={cWire,cWire};
    float far=0;
    for(int u:span(sinks,count)){
        far=max(far,pt.dist(loc(u))*wireFactor);
        if(gate(u).io){
            for(float &c:load)c+=io(owner(u)).load;
        }else for(int r=0;r<2;r++)load[r]+=port(u).cap[r];
    }
    if(worst(load)>48||far>190)return {};
    float sh=clamp(far/max(.001f,length),.05f,1.f);
    float wireDiff=cWire-rc[j].wireCap-rc[k].wireCap;
    float density=activeScale(d);
    float wirePrice=dynWeight*density*wireDiff;
    float bufferPower=b.cell().leak*leakageWeight+dynWeight*density*(b.cell().sumCap+4.08f*port(b.out()).energy);
    float offset=wirePrice-bufferPower;
    RF sumDA={0,0},sumDS={0,0},softReq={INF,INF};
    for(int u:span(sinks,count)){
        int old=source[u];
        if(old<0)return {};
        float len=pt.dist(loc(u))*wireFactor;
        float downstream=cap(u)+.5f*len*wireC;
        float shared=max(0.f,meanrf(load)-cap(u)-len*wireC);
        float diff=wireR*len*(downstream+shared*sh*.34f)-wireDelay[u];
        for(int r=0;r<2;r++){
            auto &z=smoothed[u];sumDA[r]+=z.arrival[r];sumDS[r]+=z.slew[r];
            offset+=z.arrival[r]*(diff+sta[d].at[r]-sta[old].at[r])
                  +z.slew[r]*(.9f*diff+sta[d].slew[r]-sta[old].slew[r]);
            float slack=sta[u].req[r]-sta[u].at[r];
            softReq[r]=min(softReq[r],max(.8f*slack,4.f)+sta[old].at[r]-diff);
        }
    }
    Merge result;
    for(int a:candidates[m.group]){
        auto &newM=lib[a];
        if(newM.ports.back().limit*.78f<worst(load))continue;
        auto t=outputTiming(pid,newM,m.ni,load,sta.data()+g.base);
        if(worst(t.slew)>230)continue;
        float cost=offset+energyCost(pid,a)-energyCost(pid,g.m);
        for(int r=0;r<2;r++){
            cost+=sumDA[r]*(t.at[r]-sta[d].at[r])+sumDS[r]*(t.slew[r]-sta[d].slew[r]);
            float penalty=max(0.f,t.at[r]-softReq[r]);
            cost+=.018f*penalty*penalty*(1+sumDA[r]*.15f);
        }
        for(int h=0;h<m.ni;h++){
            int u=g.base+h,o=source[u];
            for(int r=0;r<2;r++){
                if(o>=0)cost+=smoothed[o].load[r]*(newM.ports[h].cap[r]-m.ports[h].cap[r]);
                if(m.seq)cost+=smoothed[u].arrival[r]*(newM.ports[h].check(r,sta[u].slew[r])-m.ports[h].check(r,sta[u].slew[r]));
            }
        }
        if(cost<result.delta-.01f)result={cost,i,a};
    }
    return result;
}

void compactTrees(vector<unsigned char>& erased){
    // One dedicated output net per inserted cell. Preserve order to make
    // subsequent resynthesis deterministic.
    vector<int> remap(inst.size());
    int dest=nOrig;
    for(int i=nOrig;i<int(inst.size());i++)if(!erased[i]){
        int j=pin[inst[i].out()].net;
        int newj=nOrigNet+dest-nOrig;
        int base=oldNet.size()+2*(dest-nOrig);
        remap[i]=base;
        inst[dest]=inst[i];inst[dest].base=base;
        if(newj!=j)net[newj]=move(net[j]);
        net[newj].drv=base+1;
        pin[base]={dest,-1};pin[base+1]={dest,newj};
        dest++;
    }
    inst.resize(dest);net.resize(nOrigNet+dest-nOrig);
    pin.resize(oldNet.size()+2*(dest-nOrig));
    for(int j=0;j<int(net.size());j++)if(net[j].edited||j>=nOrigNet){
        for(int &p:net[j].sinks){
            if(p>=int(oldNet.size())){
                int i=nOrig+(p-int(oldNet.size()))/2;
                if(remap[i]==0)fail("Stale tree entry");
                p=remap[i];
            }
            pin[p].net=j;
        }
    }
}
void pruneBuffers(){
    vector<Merge> consider(net.size());
    #pragma omp parallel for schedule(dynamic,256)
    for(int j=0;j<int(net.size());j++){
        auto &n=net[j];
        if(!n.edited&&j<nOrigNet)continue;
        for(int s:n.sinks)if(owner(s)>=nOrig){
            auto a=mergeTrial(j,s);
            if(a.delta<consider[j].delta)consider[j]=a;
        }
    }
    vector<unsigned char> erased(inst.size(),0),busy(inst.size(),0);
    int removed=0;
    for(int j=0;j<int(net.size());j++){
        auto [cost,i,m]=consider[j];
        if(i<0||busy[i])continue;
        auto &n=net[j];int a=owner(n.drv);
        if(busy[a])continue;
        busy[a]=busy[i]=1;
        erased[i]=1;++removed;
        centerSwap(a,m);
        int k=pin[inst[i].out()].net;
        auto &s=net[k].sinks;
        erase(n.sinks,inst[i].base);
        n.sinks.insert(n.sinks.end(),s.begin(),s.end());
    }
    logmsg("Pruned ",removed," buffers");
    compactTrees(erased);
    legalize();
    prepareTiming();parasitics();propagate();
}
