#pragma once
#include "circuit.hpp"
#include "guide.hpp"
// Run the coarse pattern router before track assignment. The floorplan
// sets the fraction of lower tracks lost to memory obstacles in each bin.
// Average available track counts include a reserve for the grid and vias.
struct Congestion : GuideMap {
    Circuit &d;
    struct Conn {struct Pin {int x,y;};vector<Pin> pins;};
    Congestion(Circuit &d):d(d){
        pitch=14*d.u;
        w=ceil(d.core.xh*d.u/pitch)+1;h=ceil(d.core.yh*d.u/pitch)+1;
        bins.resize(w*h);
        price=setting("GUIDE_PRICE",3400);
        double step=pitch*1./d.u;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            auto &b=bins[y*w+x];
            double obs=0;
            for(int i:d.macros){
                Box r=d.cells[i].box().pad(.25,.25);
                double a=max(0.,min((x+1)*step,r.xh)-max(x*step,r.xl));
                double c=max(0.,min((y+1)*step,r.yh)-max(y*step,r.yl));
                obs+=a*c/(step*step);
            }
            b.cap[0]=step*(8.73-5.0*obs);b.cap[1]=step*(9.83-6.18*obs);
        }
        vector<Conn> nets;
        for(auto &n:d.nets){
            if(n.pins.size()<2||(n.clk&&n.pins.size()>500))continue;
            auto &v=nets.emplace_back().pins;
            for(auto p:n.pins){
                auto q=d.pos(p);
                v.push_back({clamp(int(q.x*d.u),0,w*pitch-1),clamp(int(q.y*d.u),0,h*pitch-1)});
            }
        }
        assign(nets);
    }
    // Integrate a finite-range radial displacement field. Only cells near
    // guide overloads move. A smooth falloff distributes the displaced area.
    void spread(double target,double scale){
        int radius=setting("RANGE",6);
        double step=pitch*1./d.u;
        vector<Pt> delta((w+1)*(h+1));
        double excess=0;
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            auto &b=bins[y*w+x];
            double worst=max(b.occ[0]/b.cap[0],b.occ[1]/b.cap[1]);
            if(worst<=target||b.cap[0]<step*4.6)continue;
            double charge=min(worst-target,.45);
            excess+=charge;
            for(int a=max(0,x-radius);a<=min(w,x+radius+1);a++)
                for(int c=max(0,y-radius);c<=min(h,y+radius+1);c++){
                    Pt v={a-.5-x,c-.5-y};
                    double r=v.norm2();
                    double atten=max(0.,1-r/(radius*radius));
                    delta[a+c*(w+1)]+=v*(step*scale*charge*.5*atten*atten/(.45+r));
                }
        }
        double mean=0,maxmove=0;
        for(int i:d.logic){
            auto &cell=d.cells[i];
            double a=cell.r.x/step,b=cell.r.y/step;
            int x=clamp(int(a),0,w-1),y=clamp(int(b),0,h-1);
            a-=x;b-=y;
            auto p=delta.data()+x+y*(w+1);
            Pt v=(p[0]*(1-a)+p[1]*a)*(1-b)+(p[w+1]*(1-a)+p[w+2]*a)*b;
            if(v.norm2()>324)v=v*(18/sqrt(v.norm2()));
            cell.r=d.core.clip(cell.r+v);
            maxmove=max(maxmove,v.len());mean+=v.len();
        }
        cerr<<"Overflow "<<excess<<" dilation mean "<<mean/d.logic.size()<<" max "<<maxmove<<endl;
    }
    static void run(Circuit& d,int rounds,bool early=false){
        double t=setting("TOLL",.82),scale=setting("DILATE",1.65);
        if(early)t=setting("PRETOLL",t-.035);
        for(int i=0;i<rounds;i++)Congestion(d).spread(t,scale);
    }
};
