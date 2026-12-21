#pragma once
#include "circuit.hpp"
// Continuous tile demand from rectilinear spanning trees and access overhead.
// Deposit horizontal and vertical demand separately. A rectangular envelope
// for each tree edge models the freedom to choose a bend inside its bounds.
struct DemandMap {
    Circuit &d;
    double dx,dy;
    int nx,ny;
    struct Bin {double h=0,v=0,p=0,obs=0;};
    vector<Bin> bins;
    vector<pair<Term,Term>> tree;
    vector<Pt> force;
    DemandMap(Circuit &d,double pitch):d(d){
        nx=max(3,int(d.core.w()/pitch));ny=max(3,int(d.core.h()/pitch));
        dx=d.core.w()/nx;dy=d.core.h()/ny;
        bins.resize(nx*ny); force.resize(d.cells.size());
    }
    template<class F>void visit(Box b,F fn){
        b.xl-=d.core.xl;b.xh-=d.core.xl;b.yl-=d.core.yl;b.yh-=d.core.yl;
        int l=max(0,int(b.xl/dx)),r=min(nx-1,int(b.xh/dx));
        int a=max(0,int(b.yl/dy)),c=min(ny-1,int(b.yh/dy));
        for(int y=a;y<=c;y++){
            double u=max(0.,min(b.yh,(y+1)*dy)-max(b.yl,y*dy));
            for(int x=l;x<=r;x++){
                double v=max(0.,min(b.xh,(x+1)*dx)-max(b.xl,x*dx));
                fn(bins[y*nx+x],v*u/(dx*dy));
            }
        }
    }
    void refresh(bool topology){
        if(topology){
            tree.clear();
            for(auto &n:d.nets)if(n.pins.size()>=2&&!n.clk){
                if(n.pins.size()==2)tree.emplace_back(n.pins[0],n.pins[1]);
                else for(auto [a,b]:d.mst(n.pins))tree.emplace_back(n.pins[a],n.pins[b]);
            }
        }
        fill(bins.begin(),bins.end(),Bin{});
        for(int i:d.macros)visit(d.cells[i].box(),[](Bin &b,double f){b.obs+=f;});
        for(int i:d.logic){
            auto &c=d.cells[i];double w=c.nets.size()/dx/dy;
            visit(Box{c.r.x,c.r.y,c.r.x,c.r.y}.pad(dx/2,dy/2),[&](Bin &b,double f){b.p+=w*f;});
        }
        for(auto [u,v]:tree){
            Pt a=d.pos(u),b=d.pos(v);
            Box box;box.add(a);box.add(b);
            double w=box.w(),h=box.h();
            auto env=box.pad(max(0.,(dx-w)*.5),max(0.,(dy-h)*.5));
            double s=1./(env.w()*env.h());
            visit(env,[&](Bin &p,double f){p.h+=f*w*s;p.v+=f*h*s;});
        }
    }
    Pt usage(Bin b){
        return {(b.h+1.1*b.p)/(9.45-5.75*b.obs),(b.v+1.0*b.p)/(11.-7.15*b.obs)};
    }
    void compute(double threshold){
        for(auto &b:bins){
            auto u=usage(b);
            b.h=max(u.x-threshold,0.);
            b.v=max(u.y-threshold,0.);
        }
        fill(force.begin(),force.end(),Pt{});
        // Differentiate the average toll along each envelope with respect
        // to its bounding coordinates. A fixed minimum span avoids singularities.
        for(auto [u,v]:tree){
            Pt a=d.pos(u),b=d.pos(v);Box box;box.add(a);box.add(b);
            double w=box.w(),h=box.h();
            Box e=box.pad(max(0.,(dx-w)*.5),max(0.,(dy-h)*.5));
            auto toll=[&](Box q){
                double cost=0;
                visit(q,[&](Bin &p,double f){cost+=f*(w*p.h+h*p.v);});
                return cost*(dx*dy)/(q.w()*q.h());
            };
            double mean=toll(e),ix=1/e.w(),iy=1/e.h();
            double l=(mean-toll({e.xl-dx*.16,e.yl,e.xl+dx*.16,e.yh}))*ix;
            double r=(toll({e.xh-dx*.16,e.yl,e.xh+dx*.16,e.yh})-mean)*ix;
            double bot=(mean-toll({e.xl,e.yl-dy*.16,e.xh,e.yl+dy*.16}))*iy;
            double top=(toll({e.xl,e.yh-dy*.16,e.xh,e.yh+dy*.16})-mean)*iy;
            if(w<dx)l=r=(l+r)*.5;
            if(h<dy)bot=top=(bot+top)*.5;
            if(a.x>b.x)swap(l,r);
            if(a.y>b.y)swap(bot,top);
            force[u.i]+=Pt{l,bot};force[v.i]+=Pt{r,top};
        }
    }
    void report(){
        refresh(true);
        double oh=0,ov=0;vector<double> scores;
        for(auto b:bins){
            auto u=usage(b);
            oh+=pow(max(0.,u.x-.62),2);ov+=pow(max(0.,u.y-.62),2);
            scores.push_back(max(u.x,u.y));
        }
        sort(scores.rbegin(),scores.rend());
        cerr<<"Routing demand excess "<<oh*dx*dy<<" H "<<ov*dx*dy<<" V; worst "<<scores[0]<<" p99 "<<scores[scores.size()/100]<<"\n";
    }
};
