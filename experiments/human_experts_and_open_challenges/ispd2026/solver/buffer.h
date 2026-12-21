#pragma once
#include "core.h"

template<class Locator>
float treeLength(Point source,span<const int> sinks,Locator where){
    if(sinks.size()==1)return source.dist(where(sinks[0]));
    Box box;box.add(source);
    for(int p:sinks)box.add(where(p));
    if(sinks.size()<=2)return box.hp();
    if(sinks.size()>32)return box.hp()*(1+.25f*(sqrtf(sinks.size()+1)-1.73f));
    // Rectilinear MST with a Steiner correction.
    Point pts[32];float dist[32];
    int n=sinks.size();
    for(int k=0;k<n;k++){pts[k]=where(sinks[k]);dist[k]=source.dist(pts[k]);}
    float length=0;
    while(n){
        int best=0;for(int j=1;j<n;j++)if(dist[j]<dist[best])best=j;
        length+=dist[best];
        Point a=pts[best];--n;
        dist[best]=dist[n];pts[best]=pts[n];
        for(int j=0;j<n;j++)dist[j]=min(dist[j],a.dist(pts[j]));
    }
    return max(box.hp(),.92f*length);
}
float estLength(Point source,span<const int> sinks){
    return treeLength(source,sinks,loc);
}
float load(Point source,span<const int> sinks){
    float c=estLength(source,sinks)*wireC;
    for(int p:sinks)c+=cap(p);
    return c;
}

int bufferMaster(float load){
    static const int small=mid.at("BUFx3_ASAP7_75t_R"),medium=mid.at("BUFx5_ASAP7_75t_R"),
        large=mid.at("BUFx8_ASAP7_75t_R"),huge=mid.at("BUFx12_ASAP7_75t_R");
    return load<=7?small:load<=13?medium:load<=24?large:huge;
}
int newBuffer(int root,span<const int> sinks,Point pos,int master){
    auto &m=lib[master];
    int i=addInst(master,lround(pos.x*dbu-.5f*m.w),lround(pos.y*dbu-.5f*m.h));
    int id=net.size();auto &n=net.emplace_back();
    n.root=root;n.drv=inst[i].out();pin[n.drv].net=id;
    n.sinks.assign(sinks.begin(),sinks.end());
    for(int p:sinks)pin[p].net=id;
    return inst[i].base;
}
void cluster(span<int> pins,vector<vector<int>>& groups,int maxN){
    Box b;float c=0;
    for(int p:pins){b.add(loc(p));c+=cap(p);}
    if(int(pins.size())<=maxN&&(pins.size()==1||(b.hp()<100&&c+wireC*b.hp()<22))){
        groups.emplace_back(pins.begin(),pins.end());return;
    }
    bool useX=b.w()>b.h();
    int k=pins.size()/2;
    nth_element(pins.begin(),pins.begin()+k,pins.end(),[&](int a,int b){
        auto p=loc(a),q=loc(b);
        return useX?tie(p.x,p.y,a)<tie(q.x,q.y,b):tie(p.y,p.x,a)<tie(q.y,q.x,b);
    });
    cluster(pins.first(k),groups,maxN);cluster(pins.subspan(k),groups,maxN);
}
int driveGroup(int root,vector<int>& ps,Point src){
    Box b;Point center;
    for(int p:ps){auto a=loc(p);b.add(a);center=center+a;}
    center=center*(1.f/ps.size());
    Point closest={clamp(src.x,b.x,b.u),clamp(src.y,b.y,b.v)};
    Point pos=closest*.55f+center*.45f;
    float distance=pos.dist(src);
    float advance=clamp(50.f-.7f*b.hp(),4.f,50.f);
    if(distance>0)pos=pos+(src-pos)*min(.68f,advance/distance);
    return newBuffer(root,ps,pos,bufferMaster(load(pos,ps)));
}
void buildTree(int j){
    if(net[j].unsafe||net[j].clock||net[j].sinks.empty())return;
    int d=net[j].drv;Point src=loc(d);
    // Strong drivers can often serve a moderate load directly.
    auto &m=gate(d).cell();
    bool strong=m.inv||m.buf||m.macro;
    int maxN=min(strong?24:int(clamp(period*.06f,10.f,24.f)),maxFanout);
    bool input=gate(d).io;
    float limit=input?24:strong?20:clamp(port(d).limit*.28f,6.f,16.f);
    if(net[j].sinks.size()<=size_t(maxN)&&load(src,net[j].sinks)<limit)return;
    vector<int> ps,keep;
    for(int p:net[j].sinks)(gate(p).io?keep:ps).push_back(p);
    if(ps.empty())return;
    int start=inst.size();
    for(int dep=0;dep<20;dep++){
        if(ps.size()<=size_t(maxN)){
            float c=load(src,ps);
            if(c<=limit||c<(dep?10.f:7.f))break;
            if(c<=21.f||ps.size()==1){
                float f=clamp((limit*.35f-1.f)/max(1.f,c),0.f,.6f);
                Point center;
                for(int p:ps)center=center+loc(p);
                Point pos=src+(center*(1.f/ps.size())-src)*f;
                if(ps.size()==1&&pos.dist(loc(ps[0]))>88){
                    Point dst=loc(ps[0]);pos=dst+(src-dst)*(70.f/src.dist(dst));
                }
                int q=newBuffer(j,ps,pos,bufferMaster(load(pos,ps)));
                ps={q};
                continue;
            }
        }
        vector<vector<int>> groups;
        cluster(ps,groups,maxN);
        vector<int> next;
        for(auto &g:groups){
            if(g.size()==1&&src.dist(loc(g.front()))<45){
                next.push_back(g.front());continue;
            }
            next.push_back(driveGroup(j,g,src));
        }
        if(next.size()==ps.size()&&load(src,next)>=load(src,ps)-.1f){
            ps=move(next);break;
        }
        ps=move(next);
    }
    if(int(inst.size())==start)return;
    ps.insert(ps.end(),keep.begin(),keep.end());
    net[j].edited=true;net[j].sinks=move(ps);
    for(int p:net[j].sinks)pin[p].net=j;
}
void bufferDesign(){
    for(int n=0;n<nOrigNet;n++)buildTree(n);
    logmsg("Added ",inst.size()-nOrig," buffers");
}
