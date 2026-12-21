#pragma once
#include "global.hpp"
// Move neighborhoods coherently before assigning sites. The potential
// is projected onto nonnegative values, so empty space can accept cells
// without pulling on logic in other uncongested regions.
inline void distribute(Circuit &d,double utilization,double pitch,int loops){
    Field field(d,pitch,utilization);
    for(auto &a:field.mesh.base)a=min(a,0.f);
    vector<Pt> grad(d.cells.size());
    vector<double> travel(d.cells.size());
    field.sweeps=10;
    for(int k=0;k<loops;k++){
        fill(grad.begin(),grad.end(),Pt{});
        field.apply(d,grad,1.);
        for(int i:d.logic){
            Pt delta=grad[i]*(.89/max(.1,field.area[i]));
            if(delta.norm2()>16)delta=delta*(4/sqrt(delta.norm2()));
            auto &c=d.cells[i];
            c.r=d.core.clip(c.r-delta);
            travel[i]+=delta.len();
        }
    }
    cerr<<"Density relaxation pitch "<<pitch<<" target "<<utilization<<" travel "
        <<accumulate(travel.begin(),travel.end(),0.)/max<size_t>(1,d.logic.size())<<" max "<<*max_element(travel.begin(),travel.end())<<endl;
}
inline void redistribute(Circuit &d,double target){
    double pitch=setting("DISTRICT",8);
    distribute(d,target,pitch,setting("RELIEF_STEPS",6));
    if(setting("LOCAL_STEPS",3))distribute(d,min(.99,target+.07),pitch*.55,setting("LOCAL_STEPS",3));
}
