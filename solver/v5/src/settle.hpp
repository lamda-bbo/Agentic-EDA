#pragma once
#include "circuit.hpp"
// Late global placement: resolve individual cell collisions while
// keeping connected pins close. Pair interactions have finite range.
struct Settle {
    Circuit &d;
    struct Line {Term a,b;double w;};
    vector<Line> edges;
    vector<double> mass;
    vector<Pt> grad,speed;
    Settle(Circuit &d):d(d),mass(d.cells.size()),grad(d.cells.size()),speed(d.cells.size()){}
    void build(){
        edges.clear();
        for(int i:d.logic)mass[i]=2.+d.cells[i].m->area();
        for(auto &n:d.nets)if(n.pins.size()>1){
            double w=n.clk?setting("S_CLOCK",.32):clamp(n.weight,.75,1.5);
            if(!w)continue;
            for(auto [a,b]:d.mst(n.pins)){
                auto p=n.pins[a],q=n.pins[b];
                edges.push_back({p,q,w});
                mass[p.i]+=w;mass[q.i]+=w;
            }
        }
    }
    void run(int rounds){
        double pad=setting("CUSHION",1.10),dt=setting("S_DT",.42);
        double spring=setting("SPRING",3.);
        double drag=setting("S_DRAG",.11);
        double skew=setting("S_POWER",1.);
        double height=d.sy*pad,width=1.5;
        for(int i:d.logic)width=max(width,d.cells[i].m->w*pad);
        int nx=d.core.w()/width+4,ny=d.core.h()/height+4;
        vector<int> index(nx*ny),next(d.cells.size());
        vector<Pt> start(d.cells.size());
        for(int i:d.logic)start[i]=d.cells[i].r;
        for(int k=0;k<rounds;k++){
            double t=double(k)/rounds,g=.065+.29*(1.-t);
            if(k%8==0)build();
            for(int i:d.logic)grad[i]={};
            for(auto &e:edges){
                auto z=d.pos(e.a)-d.pos(e.b);
                Pt f={e.w*z.x/sqrt(z.x*z.x+g*g),e.w*z.y/sqrt(z.y*z.y+g*g)};
                grad[e.a.i]+=f;grad[e.b.i]+=f*(-1.);
            }
            fill(index.begin(),index.end(),-1);
            double force=spring*(.35+.65*min(1.,1.45*t));
            for(int i:d.logic){
                auto &c=d.cells[i];
                int x=int((c.r.x-d.core.xl)/width)+1,y=int((c.r.y-d.core.yl)/height)+1;
                double b=.5*c.m->w*pad;
                int v=x+nx*y;
                for(int h=-1;h<=1;h++)for(int u=-1;u<=1;u++){
                    for(int j=index[v+nx*h+u];j>=0;j=next[j]){
                        auto &p=d.cells[j];Pt z=c.r-p.r;
                        if(abs(z.y)>=height)continue;
                        double w=min(width,b+.5*p.m->w*pad);
                        if(abs(z.x)>=w)continue;
                        double a=abs(z.x)/w,b=abs(z.y)/height;
                        double s=force*min(2.4,w);
                        double fx=(1-a)*s*(1-b)*(1-b);
                        double fy=(1-b)*s*(1-a)*(1-a)*skew;
                        Pt f{copysign(fx,z.x),copysign(fy,z.y)};
                        grad[j]+=f;grad[i]+=f*(-1.);
                    }
                }
                next[i]=index[v];index[v]=i;
            }
            double eta=dt*(1.-.94*t*t),beta=.65-.4*t;
            for(int i:d.logic){
                auto &c=d.cells[i];
                auto &v=speed[i];
                v=v*beta-(grad[i]+(c.r-start[i])*drag)*(eta/mass[i]);
                if(v.norm2()>.64)v=v*(.8/sqrt(v.norm2()));
                c.r=d.core.clip(c.r+v);
            }
        }
        d.report("Settled");
    }
};
