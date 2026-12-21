#pragma once
#include "optimize.h"
#include "power.h"

// A pin's weighted wire cost is piecewise linear in either coordinate.
// Hold its neighbours fixed and solve the two 1-D problems by medians.
struct Axis {
    struct Term{float x,w;};
    Term terms[64];
    int n=0;
    float half=0;
    void interval(float a,float b,float w){
        if(n>=64||w<1.e-7f)return;
        terms[n++]={a,w};terms[n++]={b,w};half+=w;
    }
    float eval(float at)const{
        float val=0;
        for(int i=0;i<n;i++)val+=abs(terms[i].x-at)*terms[i].w;
        return .5f*val;
    }
    float target(float x,float relax,float limit){
        if(!n)return x;
        for(int i=1;i<n;i++){
            auto t=terms[i];int j=i;
            while(j>0&&terms[j-1].x>t.x){terms[j]=terms[j-1];--j;}
            terms[j]=t;
        }
        float w=0;
        for(int j=0;j<n;j++){
            w+=terms[j].w;
            if(w>=half){
                float dist=terms[j].x-x;
                return x+clamp(relax*dist,-limit,limit);
            }
        }
        return x;
    }
};
vector<float> netPrice;
void updatePrices(){
    netPrice.resize(net.size());
    #pragma omp parallel for schedule(static)
    for(int j=0;j<int(net.size());j++){
        auto &n=net[j];int d=n.drv;
        if(n.unsafe||n.clock||d<0||n.sinks.empty()||n.sinks.size()>48){netPrice[j]=0;continue;}
        auto &z=smoothed[d];
        float w=(z.load[0]+z.load[1])/max(.01f,dynWeight);
        netPrice[j]=activeScale(d)+min(w,80.f);
    }
}
void moveCell(int i,float scaleMove){
    auto &g=inst[i];auto &m=g.cell();
    if(g.fixed)return;
    bool extra=i>=nOrig;
    Point start={g.x*scale,g.y*scale};
    Point original=extra?start:Point{orig[i].x*scale,orig[i].y*scale};
    Axis ax[2],ay;
    float anchor=extra?.02f:2.4f;
    for(auto &a:ax){
        a.interval(original.x,original.x,anchor);
        a.interval(start.x,start.x,extra?.02f:.18f);
    }
    ay.interval(original.y,original.y,anchor);
    ay.interval(start.y,start.y,extra?.02f:.18f);
    for(int p=g.base;p<g.end();p++){
        int j=pin[p].net;if(j<0||!netPrice[j])continue;
        float price=netPrice[j];auto &n=net[j];
        Box box;
        Point point=loc(p),off=point-start;
        Point src=loc(n.drv);
        if(p!=n.drv)box.add(src);
        for(int s:n.sinks)if(s!=p)box.add(loc(s));
        if(box.x>box.u)continue;
        auto add=[&](Box b,float w){
            ay.interval(b.y-off.y,b.v-off.y,w);
            ax[0].interval(b.x-off.x,b.u-off.x,w);
            float inv=m.w*scale-off.x;
            ax[1].interval(b.x-inv,b.u-inv,w);
        };
        add(box,price);
        if(n.sinks.size()>=2){
            Point target=p==n.drv?box.center():src;
            Box b;b.add(target);
            add(b,price*(p==n.drv?.29f:.45f/sqrtf(n.sinks.size())));
        }
    }
    float blend=extra?.86f:.78f;
    float limit=extra?18.f:.55f*scaleMove;
    int f=0;float newX=start.x,best=1e30;
    for(int h=0;h<2;h++){
        auto &a=ax[h];
        float x=a.target(start.x,blend,limit);
        float cost=a.eval(x);
        if(cost<best){f=h;best=cost;newX=x;}
    }
    float newY=ay.target(start.y,blend,limit);
    g.flip^=f;
    g.x=lround(newX*dbu);
    g.y=lround(newY*dbu);
}
void improvePlacement(int rounds,float scaleMove){
    updatePrices();
    for(int k=0;k<rounds;k++){
        for(int j=0;j<int(topo.size());j++){
            int i=k%2?topo[j]:topo[topo.size()-1-j];
            moveCell(i,scaleMove);
        }
        legalize();
    }
}
