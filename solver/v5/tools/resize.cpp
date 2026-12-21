// Test driver sizing on a retained layout. Measure only, no changes to
// the layout file. Run in the job directory with the placement profile.
#include "layout.hpp"
#include "../src/eco.hpp"

int main(int argc,char **argv){
    if(argc!=2){cerr<<"Usage: resize LAYOUT\n";return 2;}
    Circuit d;
    Library models;
    loadLayout(d,models,argv[1]);
    Legal l(d);
    l.x.resize(d.cells.size());l.y.resize(d.cells.size());l.w.resize(d.cells.size());
    for(int i:d.logic){
        auto &c=d.cells[i];
        l.w[i]=lround(c.m->w/d.sx);
        int a=lround((c.r.x-.5*c.m->w-d.core.xl)/d.sx);
        int b=lround((c.r.y-.5*c.m->h-d.core.yl)/d.sy);
        for(int v=a;v<a+l.w[i];v++)if(l.occ.at(b).at(v)!=-1)
            throw runtime_error("Occupied site for "+c.name+" (check TAP_DISTANCE)");
        l.assign(i,a,b,c.flip);
    }
    Trees opt(d);
    // Retained layout names can include earlier generated instances.
    // Keep the new measurement-only drivers outside their range.
    opt.next=d.cells.size();
    STA(d,models).analyze(0);
    int rounds=clamp(int(setting("CONE_ROUNDS",1)),1,10);
    for(int k=0;k<rounds;k++){
        double area=d.area();
        LateSizing(opt,l,models).focus(setting("CONE_CHECKS",800),true);
        STA(d,models).analyze(0);
        if(d.area()==area)break;
    }
    repairLoads(opt,l,models);
    balanceLoads(opt,l,models);
    models.readControls(d);
    STA(d,models).analyze(setting("PATHS",1));
}
