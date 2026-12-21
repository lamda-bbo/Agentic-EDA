#pragma once
#include "optimize.h"

// A path spanning a repeater tree can have a large detour even though
// each repeater is optimal given its immediate neighbours. Work on the
// original terminals of nets shared by many timing critical endpoints.
// Minimize the weighted L1 length and penalize changes in position.
namespace Critical {
struct Node {
    Point start,x,ex,f;
    float sum=0;
};
struct Edge {
    int u,v;
    Point offset,dual;
    float weight,step;
};
void solve(vector<Node>& nodes,vector<Edge>& edges,const vector<int>& active,
           int iters,float radius,float tether,float quadratic){
    // Primal-dual splitting. The dual per axis is bounded by the edge
    // weight. The primal step shrinks displacement relative to the
    // incoming placement and limits large moves near congested regions.
    for(int k=0;k<iters;k++){
        for(int i:active)nodes[i].f={};
        for(auto &e:edges){
            auto &a=nodes[e.u],&b=nodes[e.v];
            Point y=e.dual+(a.ex-b.ex+e.offset)*(.48f*e.step);
            e.dual={clamp(y.x,-e.weight,e.weight),clamp(y.y,-e.weight,e.weight)};
            a.f=a.f+e.dual;b.f=b.f-e.dual;
        }
        for(int i:active){
            auto &v=nodes[i];
            float step=.95f/max(.1f,v.sum);
            Point d=v.x-v.start-v.f*step;
            auto prox=[&](float x){
                float mag=max(0.f,abs(x)-step*tether)/(1.f+step*quadratic);
                return copysignf(min(mag,radius),x);
            };
            Point next=v.start+Point{prox(d.x),prox(d.y)};
            v.ex=next+(next-v.x);v.x=next;
        }
    }
}

void place(int iters,float radius,float strength,float shared=0){
    vector<Node> nodes(nOrig);
    vector<Edge> edges;
    vector<int> fan(nOrigNet),active;
    vector<char> movable(nOrig);
    float norm=strength/max(dynWeight,.15f);
    for(int i:topo){
        if(i>=nOrig)continue;
        auto &g=inst[i];
        auto &v=nodes[i];
        v.start=v.x=v.ex={g.x*scale,g.y*scale};
        for(int p=g.base;p<g.out();p++)if(oldNet[p]>=0)fan[oldNet[p]]++;
        if(g.fixed)continue;
        for(int p=g.base;p<g.end();p++){
            if(meanrf(smoothed[p].arrival)>max(shared,1.f/norm)){
                movable[i]=1;active.push_back(i);break;
            }
        }
    }
    if(active.empty())return;
    for(int i:topo){
        if(i>=nOrig)continue;
        auto &g=inst[i];
        for(int p=g.base;p<g.out();p++){
            int j=oldNet[p];if(j<0)continue;
            auto &n=net[j];int d=n.drv;
            if(n.clock||n.unsafe||d<0)continue;
            int a=owner(d);
            if(!(movable[i]||movable[a])||a==i)continue;
            float weight=activeScale(d)*min(1.f,2.f/max(1,fan[j]));
            weight+=norm*meanrf(smoothed[p].arrival)*2;
            float step=.24f*sqrtf(weight);
            if(step<1.e-4f)continue;
            Point off=(loc(d)-nodes[a].start)-(loc(p)-nodes[i].start);
            edges.push_back({a,i,off,{},weight,step});
            nodes[a].sum+=step;nodes[i].sum+=step;
        }
    }
    solve(nodes,edges,active,iters,radius,2.f,.17f);
    double total=0;int moved=0;
    for(int i:active){
        auto &v=nodes[i];float dist=v.x.dist(v.start);
        if(dist<.5f)continue;
        auto &g=inst[i];
        g.x=lround(v.x.x*dbu);g.y=lround(v.x.y*dbu);
        total+=dist;moved++;
    }
    logmsg("Timing placement ",moved," of ",active.size()," moved ",total);
    if(moved){
        legalize();
        parasitics();propagate();
        reportSTA("shifted");
    }
}

// Estimate dynamic energy from the switching activity of the original
// nets. Guard against disturbing a placement with many timing violations
// and skip the entire change if savings do not justify the displacement.
void compact(int iters,float radius,float tether,float timingScale){
    double tns=0;
    for(int p:endpoints)tns+=max(0.f,-sta[p].slack());
    float tension=clamp(float(8*tns/delayScale),0.f,3.f);
    if(tension>1.f)return;
    tether*=1.f+tension;
    vector<Node> nodes(nOrig);
    vector<Edge> edges;
    vector<int> head(nOrigNet,-1),next(oldNet.size()),fan(nOrigNet),active;
    vector<char> movable(nOrig);
    for(int i=0;i<nOrig;i++){
        auto &g=inst[i];
        auto &v=nodes[i];
        v.start=v.x=v.ex={g.x*scale,g.y*scale};
        for(int p=g.base;p<g.out();p++){
            int j=oldNet[p];if(j<0)continue;
            next[p]=head[j];head[j]=p;fan[j]++;
        }
    }
    for(int j=0;j<nOrigNet;j++){
        auto &n=net[j];int d=n.drv;
        if(n.clock||n.unsafe||d<0||fan[j]>40||!fan[j])continue;
        float sw=activeScale(d);
        if(sw<tether*.68f)continue;
        Point start=loc(d);
        for(int p=head[j];p>=0;p=next[p]){
            if(loc(p).dist(start)*sw<5.f)continue;
            for(int i:{owner(d),owner(p)})if(!inst[i].fixed&&!movable[i]){
                movable[i]=1;active.push_back(i);
            }
        }
    }
    if(active.empty())return;
    auto connect=[&](int d,int p,float weight){
        int a=owner(d),i=owner(p);
        if(!(movable[i]||movable[a])||a==i)return;
        float step=.48f*sqrtf(weight);
        if(step<1.e-4f)return;
        Point off=(loc(d)-nodes[a].start)-(loc(p)-nodes[i].start);
        edges.push_back({a,i,off,{},weight,step});
        nodes[a].sum+=step;nodes[i].sum+=step;
    };
    for(int j=0;j<nOrigNet;j++){
        auto &n=net[j];int d=n.drv;
        if(n.clock||n.unsafe||d<0||fan[j]>80||!fan[j])continue;
        float sw=activeScale(d);
        float norm=1.f/max(.15f,dynWeight);
        float t=min(5.f,meanrf(smoothed[d].load)*norm*timingScale);
        float c=sw+t;
        if(fan[j]==1){connect(d,head[j],c);continue;}
        // Half the perimeter of a triangle gives the HPWL of its
        // three terminals. For higher fanout use a rectilinear MST
        // blended with direct edges to the driver.
        if(fan[j]==2){
            int a=head[j],b=next[a];
            connect(d,a,c*.5f);connect(d,b,c*.5f);connect(a,b,c*.5f);
            continue;
        }
        int q[80],pred[80];
        float distance[80];
        Point x[80];
        int k=0;
        for(int p=head[j];p>=0;p=next[p]){
            connect(d,p,.52f*c/fan[j]+min(5.f,meanrf(smoothed[p].arrival)*norm*timingScale));
            x[k]=loc(p);q[k]=p;distance[k]=INF;k++;
        }
        int r=d;
        while(k){
            int id=0;Point a=loc(r);
            for(int b=0;b<k;b++){
                float l=a.dist(x[b]);
                if(l<distance[b]){distance[b]=l;pred[b]=r;}
                if(distance[b]<distance[id])id=b;
            }
            r=q[id];
            connect(pred[id],r,c*.78f);
            k--;pred[id]=pred[k];q[id]=q[k];x[id]=x[k];distance[id]=distance[k];
        }
    }
    solve(nodes,edges,active,iters,radius,tether,.076f);
    double total=0,gain=0;int moved=0;
    for(int i:active){
        auto &v=nodes[i];float dist=v.x.dist(v.start);
        if(dist<.4f){v.x=v.start;continue;}
        total+=dist;moved++;
    }
    for(auto &e:edges){
        auto &a=nodes[e.u],&b=nodes[e.v];
        gain+=e.weight*((a.start+e.offset).dist(b.start)-(a.x+e.offset).dist(b.x));
    }
    double netGain=(gain-total*tether)*wireC*dynWeight*80/delayScale;
    logmsg("Wire placement ",moved," of ",active.size()," moved ",total," gain ",netGain);
    if(netGain<.085||!moved)return;
    for(int i:active){
        auto &v=nodes[i];if(v.x.dist(v.start)<.4f)continue;
        auto &g=inst[i];
        g.x=lround(v.x.x*dbu);g.y=lround(v.x.y*dbu);
    }
    legalize();
    parasitics();propagate();
    reportSTA("compacted");
}
}
