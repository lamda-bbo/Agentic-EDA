#pragma once
#include "move.h"

// Legal single-cell moves. With neighbours frozen the weighted HPWL is
// separable. For each nearby row and orientation we need only consider
// the two feasible sites bracketing the horizontal minimizer.
namespace Detail {
struct Occupancy {
    vector<unsigned char> sites;
    Occupancy():sites(available){
        for(auto &g:inst)if(!g.fixed)set(g,0);
    }
    void set(Inst &g,int value){
        int start=((g.y-rowY)/sy)*nx+(g.x-x0)/sx;
        int w=g.cell().w/sx;
        if(value)copy_n(available.data()+start,w,sites.data()+start);
        else fill_n(sites.data()+start,w,0);
    }
    int near(int y,int from,int dir,int rad,int w,bool flexible){
        auto ptr=sites.data()+y*nx;
        int lim=from+dir*rad;
        int x=from;
        while((x-lim)*dir<=0&&x>=0&&x+w<=nx){
            int k=0;
            for(;k<w;k++){
                int u=x+(dir==1?w-k-1:k);
                if(!ptr[u]||(!flexible&&ptr[u]==2))break;
            }
            if(k==w)return x;
            x+=dir*(w-k);
        }
        return -1;
    }
};
struct Targets{
    Axis x[2],y[2];
    void add(Box b,Point offset,Point dim,float weight){
        Point opp=dim-offset;
        x[0].interval(b.x-offset.x,b.u-offset.x,weight);
        x[1].interval(b.x-opp.x,b.u-opp.x,weight);
        y[0].interval(b.y-offset.y,b.v-offset.y,weight);
        y[1].interval(b.y-opp.y,b.v-opp.y,weight);
    }
    void anchor(Point at,float weight){
        for(auto &a:x)a.interval(at.x,at.x,weight);
        for(auto &a:y)a.interval(at.y,at.y,weight);
    }
};
float relocate(int i,Occupancy &grid,float anchor){
    auto &g=inst[i];auto &m=g.cell();if(g.fixed)return 0;
    bool added=i>=nOrig;
    Point start={g.x*scale,g.y*scale};
    Point dim={m.w*scale,m.h*scale};
    Targets target;
    if(!added){
        Point origPoint={orig[i].x*scale,orig[i].y*scale};
        if(start.dist(origPoint)<7)target.anchor(origPoint,anchor);
    }
    target.anchor(start,added?.24f:.08f);
    for(int p=g.base;p<g.end();p++){
        int j=pin[p].net;if(j<0||netPrice[j]<=0)continue;
        auto &n=net[j];
        Box b;Point off=loc(p)-start;
        if(n.drv!=p)b.add(loc(n.drv));
        for(int s:n.sinks)if(s!=p)b.add(loc(s));
        if(b.x>b.u)continue;
        float w=min(netPrice[j],24.f);
        target.add(b,off,dim,w);
        if(n.sinks.size()>2){
            Box z;
            z.add(p==n.drv?b.center():loc(n.drv));
            target.add(z,off,dim,w*(n.drv==p?.25f:.48f/sqrtf(n.sinks.size())));
        }
    }
    int row=(g.y-rowY)/sy;
    int width=m.w/sx;
    int old=(g.x-x0)/sx;
    int newX=old,newY=row,newFlip=g.flip;
    float initial=target.x[0].eval(start.x)+target.y[0].eval(start.y);
    float best=initial;
    float capMove=added?2.3f:1.55f;
    float yIdeal=target.y[0].target(start.y,1,capMove);
    int at=clamp(int(lround((yIdeal*dbu-rowY)/sy)),0,ny-1);
    float xt[2];
    for(int f:{0,1})xt[f]=target.x[f].target(start.x,1,capMove);
    int h[12]={},count=0;
    auto rowTrial=[&](int y){
        if(y<0||y>=ny)return;
        for(int k=0;k<count;k++)if(h[k]==y)return;
        h[count++]=y;
        int mirror=(flipRow[y]^g.flip)>>1;
        float yCost=target.y[mirror].eval((rowY+y*sy)*scale);
        for(int f:{0,1}){
            auto &a=target.x[f];
            if(yCost+a.eval(xt[f])>=best-.001f)continue;
            int center=clamp(int(lround((xt[f]*dbu-x0)/sx)),0,nx-width);
            for(int dir:{-1,1}){
                int x=grid.near(y,center,dir,added?25:18,width,m.softOK());
                if(x<0)continue;
                float score=yCost+a.eval((x0+x*sx)*scale);
                if(score<best-.001f){
                    best=score;newX=x;newY=y;
                    newFlip=((g.flip^f)&1)|flipRow[y];
                }
                if(x==center)break;
            }
        }
    };
    grid.set(g,1);
    rowTrial(row);rowTrial(at);
    for(int k=1;k<=3;k++){rowTrial(at-k);rowTrial(at+k);}
    if(abs(at-row)>1){rowTrial(row-1);rowTrial(row+1);}
    g.x=x0+newX*sx;g.y=rowY+newY*sy;g.flip=newFlip;
    grid.set(g,0);
    return initial-best;
}

void place(int rounds,float anchor){
    Occupancy grid;
    computeActivity(16);activityCost();updatePrices();
    for(int pass=0;pass<rounds;pass++){
        double gain=0;int moved=0;
        for(int k=0;k<int(topo.size());k++){
            int i=topo[pass&1?k:topo.size()-1-k];
            float benefit=relocate(i,grid,anchor);
            moved+=benefit>0;gain+=benefit;
        }
        logmsg("Detailed placement ",pass," changes ",moved," estimated gain ",gain);
        parasitics();propagate();
        reportSTA("detailed");
        computeGradient(.014f*max(400.f,period),.44f);
        updatePrices();
    }
    verifyPlacement();
}
}
