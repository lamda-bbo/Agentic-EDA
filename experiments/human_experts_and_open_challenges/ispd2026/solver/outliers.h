#pragma once
#include "move.h"

// Detect isolated gates outside the bounding boxes of their incident nets.
// This is done before buffering: once repeaters have been placed along a
// detour, a purely local wirelength objective will tend to preserve it.
void removeDetours(float minSaving){
    vector<Box> big(net.size());
    vector<int> order;
    for(int j=0;j<int(net.size());j++){
        auto &n=net[j];
        if(n.clock||n.unsafe||n.sinks.size()<2)continue;
        for(int p:n.sinks)big[j].add(loc(p));
    }
    for(int i:topo){
        auto &g=inst[i];
        if(g.fixed)continue;
        for(int p=g.base;p<g.end();p++){
            int j=pin[p].net;
            if(j>=0&&rc[j].length>.25f*minSaving){
                order.push_back(i);break;
            }
        }
    }
    for(int pass=0;pass<4;pass++){
        reverse(order.begin(),order.end());
        int count=0;
        double gain=0,dist=0;
        for(int i:order){
            auto &g=inst[i];
            Point at={g.x*scale,g.y*scale};
            Axis x,y;
            Point org={orig[i].x*scale,orig[i].y*scale};
            x.interval(org.x,org.x,.52f);y.interval(org.y,org.y,.52f);
            for(int p=g.base;p<g.end();p++){
                int j=pin[p].net;
                if(j<0)continue;
                auto &n=net[j];
                if(n.unsafe||n.clock||n.sinks.empty())continue;
                Box b;
                if(n.sinks.size()<=32){
                    if(p!=n.drv)b.add(loc(n.drv));
                    for(int s:n.sinks)if(s!=p)b.add(loc(s));
                }else if(n.drv==p)b=big[j];
                else continue;
                Point off=loc(p)-at;
                x.interval(b.x-off.x,b.u-off.x,1);
                y.interval(b.y-off.y,b.v-off.y,1);
            }
            Point target={x.target(at.x,1,1e8),y.target(at.y,1,1e8)};
            float move=at.dist(target);
            if(move<minSaving*.35f)continue;
            float value=x.eval(at.x)+y.eval(at.y)-x.eval(target.x)-y.eval(target.y);
            if(value<minSaving||value<move*.39f)continue;
            g.x=lround(target.x*dbu);g.y=lround(target.y*dbu);
            count++;dist+=move;gain+=value;
        }
        if(count==0)break;
        logmsg("Detours pass ",pass," moved ",count,", mean distance ",dist/count,", estimated benefit ",gain);
    }
}
