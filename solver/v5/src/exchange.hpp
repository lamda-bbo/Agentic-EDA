// Legal, local exchanges between equal-width cells or a cell and a gap.
// Keep critical logic and clock-tree drivers fixed. Combine exact half
// perimeter deltas with distance to the nearest tap of larger signal nets.
struct Exchange {
    Legal &l;
    Circuit &d;
    vector<bool> movable;
    double penalty=setting("MOVE_COST",.05),anchor=setting("ANCHOR",.45);
    Exchange(Legal &l,Library &lib,double setup=-1,double hold=-1):l(l),d(l.d),movable(d.cells.size(),false){
        STA sta(d,lib);sta.analyze(-1);
        double guard=setup<0?setting("FREEZE",.19):setup;
        if(hold<0)hold=setting("FREEZE_MIN",.12);
        for(int i:d.logic){
            auto &c=d.cells[i];
            bool ok=true;
            for(int j:c.nets)if(j>=0){
                auto &n=d.nets[j];
                if(n.clk&&n.pins[0].i==i)ok=false;
                if(!n.clk&&(sta.t[j].slack<guard||sta.t[j].hslack<hold))ok=false;
            }
            movable[i]=ok;
        }
    }
    // Evaluate both orientations at once. Reject pairs touching a common
    // net so their separate incremental costs remain additive.
    double delta(int i,int a,int b,int &flip,int other=-1){
        auto &c=d.cells[i];
        Pt after=l.coord(a,b,l.w[i]);
        double value[2];value[0]=value[1]=penalty*(after-c.r).len();
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];
            if(j<0)continue;
            auto &n=d.nets[j];int k=n.pins.size();
            if(k<2||k>80)continue;
            if(other>=0){
                auto &v=d.cells[other].nets;
                if(find(v.begin(),v.end(),j)!=v.end())return 1e20;
            }
            auto off=c.m->ports[p].offset;
            if(b&1)off.y=-off.y;
            Pt points[3]={c.r+c.offset(p),after+off,after+Pt{-off.x,off.y}};
            Box box;double near[3]={1e20,1e20,1e20};
            for(auto term:n.pins)if(term.i!=i){
                Pt q=d.pos(term);box.add(q);
                if(k>3)for(int s=0;s<3;s++)near[s]=min(near[s],(points[s]-q).len());
            }
            if(box.xh<box.xl)continue;
            double wt=n.clk?1.:clamp(n.weight,.75,2.);
            double before=box.dist(points[0]);
            for(int s=0;s<2;s++){
                double gain=box.dist(points[s+1])-before;
                if(k>3)gain=gain*.8+(near[s+1]-near[0])*anchor;
                value[s]+=wt*gain;
            }
        }
        flip=value[1]<value[0];return value[flip];
    }
#include "treefine.hpp"
#include "insert.hpp"
    void run(int passes,double span){
        int dx=int(span/d.sx),dy=int(span/d.sy);
        auto order=d.logic;
        for(int pass=0;pass<passes;pass++){
            shuffle(order.begin(),order.end(),d.rng);
            int swaps=0,shifts=0;
            for(int i:order)if(movable[i]){
                double best=-.05;
                int partner=-1,af=0,bf=0,tx=-1,ty=-1;
                for(int b=max(0,l.y[i]-dy);b<=min(l.ny-1,l.y[i]+dy);b++){
                    for(int a=max(0,l.x[i]-dx);a<=min(l.nx-1,l.x[i]+dx);a++){
                        int j=l.occ[b][a];
                        if(j<0||j==i||l.x[j]!=a||l.w[i]!=l.w[j]||!movable[j])continue;
                        int f=0,g=0;
                        double cost=delta(i,a,b,f,j);
                        if(cost>1e10)continue;
                        cost+=delta(j,l.x[i],l.y[i],g);
                        if(cost<best){best=cost;partner=j;af=f;bf=g;tx=a;ty=b;}
                    }
                }
                double limit=span;
                l.candidates(i,d.cells[i].r,0,limit,[&](int a,int b){
                    int f=0;
                    double cost=delta(i,a,b,f);
                    if(cost<best){best=cost;partner=-1;af=f;tx=a;ty=b;}
                });
                if(tx<0)continue;
                if(partner<0){
                    fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
                    shifts++;
                }else{
                    l.assign(partner,l.x[i],l.y[i],bf);
                    swaps++;
                }
                l.assign(i,tx,ty,af);
            }
            cerr<<"Exchanges "<<swaps<<" shifts "<<shifts<<endl;
        }
        d.report("refined");
    }
};
