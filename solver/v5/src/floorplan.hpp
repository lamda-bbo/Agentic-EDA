#pragma once
#include "circuit.hpp"
// Packing annealer. The pre-placement provides a target for each macro face.
// Cost includes displacement of actual signal pins and overlapping routing channels.
struct Floorplan {
    Circuit &d;
    vector<Cell*> blocks;
    vector<Pt> targets;
    vector<double> weight;
    struct Pose {Pt r; int f;};
    vector<Pose> best;
    double bestcost=1e100;
    double gap,cx,channel;
    double packBias=setting("PACK_BIAS",0),large=0,sideBalance=setting("SIDE_BALANCE",0);
    double cy=0;

    Floorplan(Circuit &d):d(d){
        for(int i:d.macros){
            auto &c=d.cells[i]; blocks.push_back(&c);
            large=max(large,c.m->area());targets.push_back(c.r); weight.push_back(sqrt(c.nets.size()));
        }
        gap=d.halo+.35;
        cx=d.core.center().x*.62;
        double sx=0,sw=0;
        for(int k=0;k<(int)targets.size();k++){sx+=targets[k].x*weight[k];sw+=weight[k];}
        cx+=.38*sx/max(1.,sw);cx+=d.core.w()*setting("SHIFT",0.);
        cy=d.core.center().y+d.core.h()*setting("YSHIFT",0);
        channel=setting("CHANNEL",.18)*d.core.w();
    }
    Pt clip(Cell &c,Pt r){
        return d.core.pad(-c.m->w/2-gap,-c.m->h/2-gap).clip(r);
    }
    double cost(int k,double penalty,bool &legal){
        auto &c=*blocks[k]; auto b=c.box();
        Pt a=c.r+Pt{(c.flip&1?1.:-1.)*c.m->w/2,0};
        double s=weight[k]*(a-targets[k]).len();
        if(packBias>0){
            double dy=abs(a.y-cy);
            if(c.m->area()>=.5*large)s+=dy*packBias*weight[k];
            else s-=dy*packBias*weight[k];
        }
        if(sideBalance>0&&c.m->area()>=.5*large){
            int side=0;for(auto *b:blocks)if(b->m->area()>=.5*large)side+=b->r.x<cx?1:-1;
            s+=sideBalance*side*side;
        }
        double intrusion=min(b.xh-(cx-channel/2),(cx+channel/2)-b.xl);
        s+=max(intrusion,0.)*weight[k]*setting("INTRUSION",12);
        // Reserve more room in front of a pin-rich face than on the back.
        double front=min(d.core.w()*.065,c.m->w*.4);
        auto frontbox=[&](Cell &x){
            Box q=x.box().pad(gap,gap);
            if(x.flip&1)q.xh+=front;else q.xl-=front;
            return q;
        };
        for(int j=0;j<(int)blocks.size();j++)if(k!=j){
            auto &o=*blocks[j];
            double dx=abs(c.r.x-o.r.x)-(c.m->w+o.m->w)/2;
            double dy=abs(c.r.y-o.r.y)-(c.m->h+o.m->h)/2;
            if(dx<2*gap+.001&&dy<2*gap+.001){
                legal=false;
                s+=penalty*(min(2*gap-dx,2*gap-dy)+.02);
            }
            auto p=frontbox(c),q=frontbox(o);
            double w=min(p.xh,q.xh)-max(p.xl,q.xl),h=min(p.yh,q.yh)-max(p.yl,q.yl);
            if(w>0&&h>0)s+=w*h*.08;
        }
        return s;
    }
#include "packing.hpp"
#include "affinity.hpp"
#include "lanes.hpp"
#include "banks.hpp"
    void run(){
        int n=blocks.size();if(!n)return;
        auto fits=[&](){
            double area=0;
            for(auto c:blocks){
                double w=c->m->w+gap*2,h=c->m->h+gap*2;
                if(w>d.core.w()||h>d.core.h())return false;
                area+=w*h;
            }
            return area<=d.core.w()*d.core.h();
        };
        bool array=setting("ARRAY",1)&&bankGrid();
        if(!array&&(!setting("LANES",0)||!lanes()))for(int trial=0;trial<6;trial++){
            if(trial==4&&best.empty())gap*=.55;
            if(!fits())continue;
            if(n>100){
                pack();
                if(!best.empty())break;
            }
            for(int k=0;k<n;k++){
                auto &c=*blocks[k]; c.flip=targets[k].x<d.core.center().x;
                c.r=clip(c,targets[k]+Pt{(c.flip?-.5:.5)*c.m->w,0});
            }
            for(int phase=0;phase<130;phase++){
                double temp=d.core.w()*2*pow(.912,phase),pen=25*pow(1.07,min(90,phase));
                for(int step=0;step<35*n;step++){
                    int i=d.rng()%n,j=d.rng()%n;
                    auto &x=*blocks[i],&y=*blocks[j];
                    Pt rx=x.r,ry=y.r;int f=x.flip,g=y.flip;
                    bool l=true;double r=d.rnd();
                    bool sw=i!=j&&r<.13;
                    auto score=[&](){return cost(i,pen,l)+(sw?cost(j,pen,l):0);};
                    double v=score();
                    if(sw){
                        x.r=clip(x,ry);y.r=clip(y,rx);swap(x.flip,y.flip);
                    }else if(r<.22)x.flip^=1;
                    else{
                        int ax=d.rng()%2;
                        if(i!=j&&r<.43){
                            double delta=ax?(x.m->h+y.m->h)/2:(x.m->w+y.m->w)/2;
                            x.r[ax]=y.r[ax]+(d.rnd()>.5?1:-1)*(delta+2*gap+.01);
                        }else x.r[ax]+=(d.rnd()-.5)*min(d.core.w(),.25+temp*(r<.8?.8:.06));
                        x.r=clip(x,x.r);
                    }
                    if(score()-v>-temp*log(d.rnd()+1e-12)){
                        x.r=rx;y.r=ry;x.flip=f;y.flip=g;
                    }
                }
                if(phase>50){
                    bool legal=true;double v=0;
                    for(int k=0;k<n;k++)v+=cost(k,pen,legal);
                    if(legal&&v<bestcost){
                        bestcost=v;best.clear();for(auto c:blocks)best.push_back({c->r,c->flip});
                    }
                }
            }
            if(!best.empty()&&trial>=min(3,90/n))break;

        }
        if(best.empty())pack();
        if(best.empty()){
            gap=.5*(d.halo+max(d.sx,d.sy/10));
            pack();
        }
        if(best.empty())throw runtime_error("No legal macro packing");
        if(!array&&setting("AFFINITY",1))affinity();
        for(int k=0;k<n;k++){
            auto &c=*blocks[k];c.r=best[k].r;c.flip=best[k].f;
            // Align pin centers with the nearest horizontal routing track later by a short escape.
            double grid=d.sx;
            c.r.x=round(c.box().xl/grid)*grid+c.m->w/2;
            double dy=d.sy/10, shift=dy/2-c.m->ports[0].offset.y; c.r.y=round((c.r.y-shift)/dy)*dy+shift;
            cerr<<"Macro "<<c.name<<" target "<<targets[k].x<<","<<targets[k].y<<" -> "<<c.r.x<<","<<c.r.y<<" flip "<<c.flip<<endl;
        }
    }
};
