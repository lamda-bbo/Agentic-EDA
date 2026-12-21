#pragma once
#include "detail.h"
#include "window.h"

// Refine legal placement and resizing together. Workers score independent
// trials without mutating the design. A serial pass checks free sites
// and incremental timing again against the latest accepted moves.
namespace Mobile {
using Window::Cone;
struct Candidate {
    Inst dest;
    float benefit=0;
};

float tether;
// Recompute wire capacitance on every distinct incident net. Wire delay
// is held fixed in a trial and updated after committing the move.
float cost(int i,const Inst &v,Cone &cone,int limit,bool save){
    auto &g=inst[i];
    auto &m=lib[v.m];
    auto where=[&](int p){
        if(owner(p)!=i)return loc(p);
        auto off=m.ports[p-g.base].offset;
        return Point{v.x*scale+((v.flip&1)?m.w*scale-off.x:off.x),
                     v.y*scale+((v.flip&2)?m.h*scale-off.y:off.y)};
    };
    float change[12]={};
    float total=0,sum=0;
    if(i<nOrig){
        auto &o=orig[i];
        total+=tether*scale*(abs(v.x-o.x)+abs(v.y-o.y)-abs(g.x-o.x)-abs(g.y-o.y));
    }
    if(v.m!=g.m)total+=energyCost(i,v.m)-energyCost(i,g.m);
    int seen[12],count=0;
    for(int p=g.base;p<g.end();p++){
        int j=pin[p].net;
        if(j<0)continue;
        auto &n=net[j];int d=n.drv;
        if(n.unsafe||n.clock||d<0||(p!=d&&source[p]<0)||n.sinks.empty())continue;
        if(find(seen,seen+count,j)!=seen+count)continue;
        seen[count++]=j;
        float length=treeLength(where(d),n.sinks,where);
        float dc=(wireFactor*length-rc[j].length)*wireC;
        change[p-g.base]=dc;
        float a=dynWeight*activeScale(d)*dc;
        total+=a;
        sum+=abs(a);
    }
    float dt=cone.trial(i,v.m,limit,save,change);
    float cost=total+dt+.035f*(sum+abs(dt));
    if(save&&cost<-.008f){
        g=v;
        cone.commit(i);
        for(int k=0;k<count;k++)netRC(seen[k]);
    }
    return cost;
}

bool feasible(int i,const Inst &q,const Detail::Occupancy &grid){
    auto &g=inst[i];
    int r=(q.y-rowY)/sy,c=(q.x-x0)/sx;
    int n=lib[q.m].w/sx;
    if(c<0||c+n>nx||r<0||r>=ny)return false;
    for(int x=c;x<c+n;x++){
        int pos=nx*r+x;
        if(!lib[q.m].softOK()&&available[pos]==2)return false;
        if(grid.sites[pos])continue;
        int at=x0+x*sx;
        if(q.y!=g.y||at<g.x||at>=g.x+g.cell().w)return false;
    }
    return true;
}

Candidate search(int i,Cone &cone,Detail::Occupancy &grid){
    auto &g=inst[i];auto &m=g.cell();
    if(g.fixed||m.tie||m.np()>10)return {};
    Point start={g.x*scale,g.y*scale};
    Detail::Targets t;
    if(i<nOrig){
        Point ref={orig[i].x*scale,orig[i].y*scale};
        if(ref.dist(start)<9)t.anchor(ref,tether/(dynWeight*wireC));
    }
    float pressure=0;
    Point ideal=start;
    for(int p=g.base;p<g.end();p++){
        int j=pin[p].net;if(j<0||net[j].clock||net[j].unsafe||net[j].drv<0)continue;
        auto &n=net[j];if(n.sinks.empty())continue;
        if(n.sinks.size()>32)return {};
        Box b;
        if(n.drv!=p)b.add(loc(n.drv));
        for(int s:n.sinks)if(s!=p)b.add(loc(s));
        float w=netPrice[j];
        Point off=loc(p)-start;
        t.add(b,off,{m.w*scale,m.h*scale},w);
        float urgency=meanrf(smoothed[n.drv].load);
        if(urgency>pressure){
            pressure=urgency;
            ideal=Point{clamp(loc(p).x,b.x,b.u),clamp(loc(p).y,b.y,b.v)}-off;
        }
    }
    if(pressure<.01f*dynWeight)return {};
    Candidate best;
    auto alt=cone.evaluate(i,75);
    for(int k:{g.m,alt.candidate}){
        if(k<0)continue;
        auto &mk=lib[k];
        int bias=(m.w-mk.w)/(2*sx);
        auto check=[&](int x,int y,int f){
            if(y<0||y>=ny)return;
            Inst a=g;
            a.x=x*sx+x0;a.y=y*sy+rowY;a.flip=f|flipRow[y];a.m=k;
            if(a.m==g.m&&a.x==g.x&&a.y==g.y&&a.flip==g.flip)return;
            if(!feasible(i,a,grid))return;
            float score=-cost(i,a,cone,115,false);
            if(score>max(.015f,best.benefit))best={a,score};
        };
        int oldX=(g.x-x0)/sx,oldY=(g.y-rowY)/sy;
        float range=i>=nOrig?2.7f:1.7f;
        for(int f:{0,1}){
            int flag=(g.flip&1)^f;
            check(oldX+bias,oldY,flag);
            int xt=clamp(int(round((t.x[f].target(start.x,1,range)*dbu-x0)/sx))+bias,0,nx-mk.w/sx);
            int yt=clamp(int(round((t.y[0].target(start.y,1,range)*dbu-rowY)/sy)),0,ny-1);
            auto consider=[&](int x,int y){
                if(y<0||y>=ny)return;
                if(y==oldY&&abs(x-oldX)<max(m.w,mk.w)/sx)check(x,y,flag);
                for(int dir:{1,-1}){
                    int z=grid.near(y,x,dir,13,mk.w/sx,mk.softOK());
                    if(z>=0)check(z,y,flag);
                    if(z==x)break;
                }
            };
            consider(xt,yt);
            if(yt!=oldY)consider(xt,oldY);
            consider(xt,yt+1);consider(xt,yt-1);
            if(!f&&g.m==k){
                int x=oldX+clamp(int(lround((ideal.x-start.x)*dbu/sx)),-24,24);
                int y=oldY+clamp(int(lround((ideal.y-start.y)*dbu/sy)),-6,6);
                consider(x,y);
                if(x!=oldX)check(oldX+(x>oldX?1:-1),oldY,flag);
            }
        }
    }
    return best;
}

void run(int passes){
    // Spend additional passes when timing is still a substantial part
    // of the objective after the independent sizing iterations.
    float pressure=timingPressure();
    if(pressure==0)passes=min(passes,1);
    int nt=omp_get_max_threads();
    vector<unique_ptr<Cone>> cones(nt);
    vector<Candidate> choices(inst.size());
    tether=max(1.95f*dynWeight*wireC,delayScale*.013f/max(1,firstIO));
    // Lower displacement cost gradually when timing pressure persists.
    tether/=1+5*pressure;
    for(int pass=0;pass<passes;pass++){
        Detail::Occupancy grid;
        auto copy=inst;
        computeActivity(16);activityCost();switchingRates();priceCandidates();
        float price=4.08f*dynWeight*dynamicScale;
        double last=Window::objective(price);
        computeGradient(Window::fuzz,.58f);updatePrices();
        #pragma omp parallel
        {
            auto &c=cones[omp_get_thread_num()];
            if(!c)c=make_unique<Cone>();
            #pragma omp for schedule(dynamic,16)
            for(int i=0;i<int(inst.size());i++)choices[i]=search(i,*c,grid);
        }
        vector<int> order;
        for(int i=0;i<int(inst.size());i++)if(choices[i].benefit>0)order.push_back(i);
        sort(order.begin(),order.end(),[&](int a,int b){return choices[a].benefit>choices[b].benefit;});
        int commits=0;double sum=0,dist=0;
        for(int i:order){
            auto v=choices[i].dest;
            if(!feasible(i,v,grid))continue;
            auto before=inst[i];
            double value=cost(i,v,*cones[0],1100,true);
            if(value<-.008f){
                grid.set(before,1);grid.set(v,0);
                commits++;sum-=value;
                if(i<nOrig){
                    auto &o=orig[i];
                    dist+=scale*(abs(v.x-o.x)+abs(v.y-o.y)-abs(before.x-o.x)-abs(before.y-o.y));
                }
            }
        }
        verifyPlacement();parasitics();propagate();reportSTA("mobile");
        computeActivity(16);
        double delta=last-Window::objective(price)-tether*dist*80/delayScale;
        logmsg("Site trials ",order.size()," commits ",commits," sum ",sum," gain ",delta);
        if(delta<0){inst.swap(copy);parasitics();propagate();reportSTA("undo");}
        if(delta<.004)break;
    }
}
}
