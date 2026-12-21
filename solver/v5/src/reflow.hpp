#pragma once
#include "congestion.hpp"
#include "legal.hpp"
// Drive local spreading with the residual guide demand at the legal
// sites. Keep cells outside the affected region at their exact sites.
// Respect all reserved whitespace during the bounded legalization.
inline void reflow(Legal &l,int rounds){
    Circuit &d=l.d;
    double target=setting("FLOW_TARGET",.907);
    double force=setting("FLOW_FORCE",5.);
    for(int pass=0;pass<rounds;pass++){
        vector<Pt> old(d.cells.size());
        for(int i:d.logic)old[i]=d.cells[i].r;
        Congestion(d).spread(target,force);
        vector<int> moved;
        for(int i:d.logic){
            auto &c=d.cells[i];
            if((old[i]-c.r).norm2()<.12){c.r=old[i];continue;}
            moved.push_back(i);
            fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
        }
        if(moved.empty())break;
        stable_sort(moved.begin(),moved.end(),[&](int i,int j){
            return l.w[i]>l.w[j];
        });
        double travel=0;
        vector<tuple<int,int,int,int>> undo;
        bool ok=true;
        for(int i:moved){
            auto &c=d.cells[i];int x=-1,y=0;
            double reach=setting("FLOW_REACH",15.);
            l.candidates(i,c.r,0,reach,[&](int a,int b){
                auto p=l.coord(a,b,l.w[i]);
                auto e=sqrt((p-c.r).norm2());
                if(e<reach)x=a,y=b,reach=e;
            });
            if(x<0){ok=false;break;}
            undo.emplace_back(i,l.x[i],l.y[i],c.flip);
            l.assign(i,x,y,c.flip);
            travel+=(old[i]-c.r).len();
        }
        if(!ok){
            for(auto [i,x,y,f]:undo)fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
            for(auto [i,x,y,f]:undo)d.cells[i].flip=f,l.x[i]=x,l.y[i]=y;
            for(int i:moved)l.assign(i,l.x[i],l.y[i],d.cells[i].flip);
            break;
        }
        cerr<<"Spread "<<moved.size()<<" displacement "<<travel/moved.size()<<endl;
        d.report("refined");
    }
}

// A peak in a solid obstacle is a poor predictor of local pin escape
// congestion. Track the peak in bins with lower-layer resources as well.
inline void measurePeak(const Congestion &guide){
    double worst=0;
    for(auto &b:guide.bins)if(b.cap[0]>=4.6*14)
        worst=max({worst,b.occ[0]/b.cap[0],b.occ[1]/b.cap[1]});
    cerr<<"Logic peak "<<worst<<endl;
}
