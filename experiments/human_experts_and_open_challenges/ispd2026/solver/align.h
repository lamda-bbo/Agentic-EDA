#pragma once
#include "detail.h"

namespace Align {
// Rebalance the delay either side of a new repeater. A move anywhere
// along a shortest rectilinear path keeps total wire length constant,
// but changes how much cap each stage drives and the slew at the leaves.
float charge(int j,Timing t,int child,Timing &in){
    auto &n=net[j];int d=n.drv;
    float cost=rc[j].wireCap*activeScale(d)*dynWeight;
    cost+=violationCost(port(d),rc[j].c,t.slew);
    float slow=0;
    for(int p:n.sinks){
        float w=wireDelay[p];slow=max(slow,w);
        auto &z=smoothed[p];
        for(int r=0;r<2;r++){
            float a=t.at[r]+w,b=t.slew[r]+wireSlew(w);
            if(p==child){
                in.at[r]=a;in.slew[r]=b;
            }else if(source[p]==d){
                float da=a-sta[p].at[r],ds=b-sta[p].slew[r];
                cost+=z.arrival[r]*da+z.slew[r]*ds;
                float risk=max(0.f,da+.23f*ds-max(2.f,.80f*(sta[p].req[r]-sta[p].at[r])));
                cost+=.012f*risk*risk*(1+min(1.f,z.arrival[r]));
            }
        }
    }
    float extra=max(0.f,2.1f*slow+worst(t.slew)-maxTransition*.94f);
    return cost+dynWeight*.00012f*extra*extra;
}
float trial(int i,int j,int k){
    auto &g=inst[i];
    netRC(j);netRC(k);
    int d=net[j].drv;
    auto &a=gate(d);Timing in;
    auto t=outputTiming(owner(d),a.cell(),d-a.base,rc[j].c,sta.data()+a.base);
    float cost=charge(j,t,g.base,in);
    Timing out=outputTiming(i,g.cell(),1,rc[k].c,&in);
    return cost+charge(k,out,-1,in);
}
float update(int i,Detail::Occupancy &grid){
    auto &g=inst[i];auto &m=g.cell();
    int j=pin[g.base].net,k=pin[g.out()].net;
    if(j<0||k<0||source[g.base]<0)return 0;
    int d=net[j].drv;
    auto &a=net[j],&b=net[k];
    if(a.sinks.size()>32||b.sinks.size()>32||gate(d).cell().macro)return 0;
    if(rc[j].length+rc[k].length<10&&meanrf(smoothed[g.out()].arrival)<.02f)return 0;
    Inst best=g;
    Point start=g.center(),src=loc(d);
    float initial=trial(i,j,k),low=initial;
    int w=m.w/sx;
    grid.set(g,1);
    auto consider=[&](int x,int y){
        g.x=x0+x*sx;g.y=rowY+y*sy;
        for(int f:{0,1}){
            g.flip=flipRow[y]|f;
            float value=trial(i,j,k)+.006f*dynWeight*g.center().dist(start);
            if(value<low-.001f){best=g;low=value;}
        }
    };
    auto check=[&](Point p){
        int u=clamp(int(lround((p.x*dbu-x0-.5f*m.w)/sx)),0,nx-w);
        int v=clamp(int(lround((p.y*dbu-rowY-.5f*m.h)/sy)),0,ny-1);
        int rx=-1,ry=-1;float cost=INF;
        for(int dy=0;dy<=14&&dy*sy<cost;dy++){
            for(int y:{v+dy,v-dy})if(y>=0&&y<ny){
                for(int dir:{-1,1}){
                    int x=grid.near(y,u,dir,65,w,true);if(x<0)continue;
                    int val=dy*sy+sx*abs(x-u);
                    if(val<cost){rx=x;ry=y;cost=val;}
                    if(x==u)break;
                }
                if(!dy)break;
            }
        }
        if(rx>=0)consider(rx,ry);
    };
    Box box;
    for(int p:b.sinks)box.add(loc(p));
    Point dst={clamp(src.x,box.x,box.u),clamp(src.y,box.y,box.v)};
    Point end=box.center();
    Point base=src;
    if(a.sinks.size()>1){
        Point near=src;
        for(int p:a.sinks)if(p!=g.base&&loc(p).dist(start)<near.dist(start))near=loc(p);
        base=near;
    }
    consider((g.x-x0)/sx,(g.y-rowY)/sy);
    check(base);check(dst);
    for(float f:{.22f,.5f,.78f})check(base*(1-f)+dst*f);
    if(end.dist(dst)>1)check(end*.6f+dst*.4f);
    for(Point p:{base,dst}){
        float dist=p.dist(start);
        if(dist>5){
            float f=clamp(3.f/dist,.12f,.4f);
            check(start*(1-f)+p*f);
        }
    }
    g=best;grid.set(g,0);
    netRC(j);netRC(k);
    return initial-low;
}
void run(int rounds){
    Detail::Occupancy grid;
    for(int r=0;r<rounds;r++){
        int changed=0;double sum=0;
        for(int u=nOrig;u<int(inst.size());u++){
            int i=(r&1)?u:int(inst.size())-1+nOrig-u;
            float amount=update(i,grid);
            if(amount>0){changed++;sum+=amount;}
        }
        parasitics();propagate();computeGradient(.012f*max(400.f,period),.5f);
        logmsg("Balanced ",changed," benefit ",sum);reportSTA("aligned");
    }
}
}
