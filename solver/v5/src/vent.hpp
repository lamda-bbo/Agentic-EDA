#pragma once
#include "legal.hpp"
#include "congestion.hpp"
// A movable cell at an early global-placement coordinate can be pulled
// into a crowded cluster again during detailed placement. Estimate the
// number of nets crossing small overlapping squares on legalized sites.
// Where many local escapes compete with through routes, protect some
// whitespace until routing, in addition to coarse guide spreading.
inline void openChannels(Legal &l, double strength){
    auto &d=l.d;
    Congestion guide(d);
    double side=setting("VENT_SIDE",10.),step=side/2;
    int nx=ceil(d.core.xh/step)+4,ny=ceil(d.core.yh/step)+4;
    struct Count {int inside=0,cross=0,pins=0;};
    vector<Count> counts(nx*ny);
    vector<int> used;
    for(auto &n:d.nets){
        if(n.pins.size()<2)continue;
        for(auto t:n.pins){
            auto p=d.pos(t);
            int a=clamp(int(p.x/step),0,nx-2),b=clamp(int(p.y/step),0,ny-2);
            for(int i:{a,a+1})for(int j:{b,b+1}){
                auto &c=counts[j*nx+i];
                if(!c.inside++)used.push_back(j*nx+i);
            }
        }
        for(int k:used){
            auto &c=counts[k];
            c.pins+=c.inside;
            c.cross+=c.inside<int(n.pins.size());
            c.inside=0;
        }
        used.clear();
    }
    vector<double> density(counts.size());
    int hot=0;double worst=0;
    for(int y=0;y<ny;y++)for(int x=0;x<nx;x++){
        auto &c=counts[y*nx+x];
        if(!c.pins)continue;
        double load=0;
        for(int a=max(0,int((x-1)*step/14));a<=min(guide.w-1,int((x+1)*step/14));a++)
            for(int b=max(0,int((y-1)*step/14));b<=min(guide.h-1,int((y+1)*step/14));b++){
                auto &g=guide.bins[a+b*guide.w];
                load=max({load,g.occ[0]/g.cap[0],g.occ[1]/g.cap[1]});
            }
        double risk=.57*(load-.86)+.014*(c.cross/side-10.8)+.027*(c.pins/(side*side)-2.2);
        worst=max(worst,risk);
        if(risk<=0)continue;
        hot++;
        for(int a=max(0,x-3);a<=min(nx-1,x+3);a++)
            for(int b=max(0,y-3);b<=min(ny-1,y+3);b++){
                auto &v=density[a+b*nx];
                v=max(v,risk*max(0.,1.-.1*((a-x)*(a-x)+(b-y)*(b-y))));
            }
    }
    // Use the pre-refinement site database, with only taps occupied.
    int count=0;
    for(int b=0;b<l.ny;b++){
        auto p=l.coord(0,b,1);
        int y=clamp(int(round(p.y/step)),0,ny-1);
        for(int a=(b*5)%13;a+3<l.nx;a+=13){
            int x=clamp(int(round((p.x+d.sx*a)/step)),0,nx-1);
            double v=clamp(density[x+y*nx]*strength,0.,4.);
            int width=int(v+((a*37+b*71)%101)/101.);
            for(int z=0;z<width;z++)if(l.occ[b][a+z]==-1){
                l.occ[b][a+z]=-2;count++;
            }
        }
    }
    cerr<<"Channel pressure "<<worst<<" patches "<<hot<<" reserved "<<count<<" sites"<<endl;
}
