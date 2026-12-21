#pragma once
#include "matrix.hpp"
#include "floorplan.hpp"
#include "demand.hpp"
// Multiresolution density penalty using tent-shaped basis functions.
// Deposit cell area, then interpolate the negative gradient of squared overflow.
struct Density {
    int nx,ny;
    Box box;
    double dx,dy;
    vector<float> base,bins;
    double pinCost=setting("PINS_COST",0);
    double volume(const Cell &c)const{
        double x=c.m->area();
        if(!pinCost)return x;
        // Small combinational cells occupy a disproportionate number
        // of local signal tracks relative to their footprint.
        return x+pinCost*max(0.,.61*c.nets.size()-x);
    }
    Density(Circuit &d,double pitch,double rho):box(d.core){
        nx=max(4,int(box.w()/pitch)); ny=max(4,int(box.h()/pitch));
        dx=box.w()/nx;dy=box.h()/ny;
        base.resize((nx+1)*(ny+1));
        for(int y=0;y<=ny;y++)for(int x=0;x<=nx;x++){
            double a=0;
            double lx=box.xl+x*dx,ly=box.yl+y*dy;
            Box p={lx-dx/2,ly-dy/2,lx+dx/2,ly+dy/2};
            for(int i:d.macros){
                Box r=d.cells[i].box().pad(d.halo,d.halo);
                a+=max(0.,min(p.xh,r.xh)-max(p.xl,r.xl))*max(0.,min(p.yh,r.yh)-max(p.yl,r.yl));
            }
            double boundary=(x==0||x==nx?.5:1)*(y==0||y==ny?.5:1);
            base[y*(nx+1)+x]=rho*(1.25*a-boundary*dx*dy);
        }
    }
    int index(Pt p,double &fx,double &fy){
        fx=(p.x-box.xl)/dx; fy=(p.y-box.yl)/dy;
        int x=min(nx-1,max(0,int(fx))),y=min(ny-1,max(0,int(fy)));
        fx-=x;fy-=y;
        return x+y*(nx+1);
    }
    void apply(Circuit&d,vector<Pt>& grad,double force){
        bins=base;
        int stride=nx+1;
        for(int i:d.logic){
            auto &c=d.cells[i];
            double x,y,a=volume(c);
            auto p=bins.data()+index(c.r,x,y);
            p[0]+=a*(1-x)*(1-y);p[1]+=a*x*(1-y);
            p[stride]+=a*(1-x)*y;p[stride+1]+=a*x*y;
        }
        for(auto &b:bins)b=max(0.f,b);
        force/=dx*dy;
        for(int i:d.logic){
            auto &c=d.cells[i];
            double x,y;
            auto p=bins.data()+index(c.r,x,y);
            double gx=(p[1]-p[0])*(1-y)+(p[stride+1]-p[stride])*y;
            double gy=(p[stride]-p[0])*(1-x)+(p[stride+1]-p[1])*x;
            grad[i]+=Pt{gx,gy}*(volume(c)*force);
        }
    }
};

#include "field.hpp"
struct Global {
    Circuit &d;
    vector<Pt> grad,vel;
    vector<double> den;
    vector<Density> bins;
    vector<Box> obstacles,freeRects;
    vector<pair<Term,Term>> tree;
    vector<double> tw;
    bool pre=false;
    double attraction=setting("ATT",1),hiforce=setting("HIGH",1);
    double project=setting("PROJ",1);

    vector<tuple<Term,Term,double>> arcs;
    template<class Timer>
    void critical(Timer& timer,double scale){
        arcs.clear();
        if(scale<=0)return;
        double lo=timer.ends.empty()?0:timer.ends.front().slack;
        double top=max(.13*d.period,lo+.22*d.period);
        for(int j:timer.order){
            auto &n=d.nets[j];
            if(n.clk||n.pins.size()<2||n.pins.size()>200)continue;
            vector<double> v;double sum=0;
            for(auto t:n.pins){
                double s=timer.pinSlack[t.i][t.p];
                double a=clamp((top-s)/max(.01,top-lo),0.,1.);
                v.push_back(a*a);
                if(v.size()>1)sum+=v.back();
            }
            for(int k=1;k<int(v.size());k++)if(v[k]>.015)
                arcs.emplace_back(n.pins[0],n.pins[k],scale*v[k]/sqrt(max(1.,sum)));
        }
        cerr<<"Pin timing attractions "<<arcs.size()<<" worst "<<lo<<endl;
    }
    Matrix matrix;
    Global(Circuit &db):d(db),matrix(db){}
    void init(){
        grad.resize(d.cells.size());vel.assign(d.cells.size(),{});den.assign(d.cells.size(),0);
        for(auto &n:d.nets)if(n.pins.size()>1&&!n.clk){
            for(auto t:n.pins)den[t.i]+=n.weight*(n.pins.size()>40?.38:1.);
        }
        for(auto &v:den)v=max(1.,v);
    }
    Pt loc(Term t)const{
        if(pre&&d.cells[t.i].m->block)return d.cells[t.i].r;
        return d.pos(t);
    }
    void decompose(){
        tree.clear();tw.clear();
        for(auto &n:d.nets){
            int m=n.pins.size(); if(n.clk||m<=3)continue;
            double w=n.weight*(m>=40?.28*hiforce:m>12?.38*hiforce:.55*attraction);
            for(auto [a,b]:d.mst(n.pins)){
                tree.emplace_back(n.pins[a],n.pins[b]);tw.push_back(w);
            }
        }
    }
    static double smooth(double x,double g){
        return x/sqrt(g*g+x*x);
    }
    // Polynomial soft maximum, normalization includes the exact extremum.
    static double soft(double x){
        x=max(0.,1+x*(1./16)); x*=x;x*=x;x*=x;
        return x*x;
    }
    void edge(Term a,Term b,double g,double w){
        Pt r=loc(a)-loc(b);
        Pt v={w*smooth(r.x,g),w*smooth(r.y,g)};
        grad[a.i]+=v;grad[b.i]+=v*(-1);
    }
    void wire(double g,double fraction){
        fill(grad.begin(),grad.end(),Pt{});
        for(auto &n:d.nets){
            auto &v=n.pins;int m=v.size();
            if(n.clk||m<2||m>100)continue;
            if(m==2){edge(v[0],v[1],g,n.weight);continue;}
            double w=n.weight*(m<=3?1:m<=12?1-.56*fraction:.55-.4*fraction);
            Pt p[100]; Box b;
            for(int k=0;k<m;k++){p[k]=loc(v[k]);b.add(p[k]);}
            for(int ax=0;ax<2;ax++){
                double lo=ax?b.yl:b.xl,hi=ax?b.yh:b.xh;
                double a[100],z[100],sa=0,sz=0;
                for(int k=0;k<m;k++){
                    sa+=a[k]=soft((lo-p[k][ax])/g);
                    sz+=z[k]=soft((p[k][ax]-hi)/g);
                }
                for(int k=0;k<m;k++)grad[v[k].i][ax]+=w*(z[k]/sz-a[k]/sa);
            }
        }
        if(fraction)for(int k=0;k<(int)tree.size();k++)
            edge(tree[k].first,tree[k].second,g,tw[k]*fraction);
    }
    void move(int i,double step,double beta,double cap,double project){
        auto &c=d.cells[i];auto &v=vel[i];
        v=v*beta-grad[i]*(step/(den[i]+(pre?0:c.m->area())));
        if(v.norm2()>cap*cap)v=v*(cap/sqrt(v.norm2()));
        Pt r=c.r+v;
        if(project>0){
            for(auto b:obstacles){
                if(r.x>b.xl&&r.x<b.xh&&r.y>b.yl&&r.y<b.yh){
                    Pt goal=r;double best=1e20;
                    for(auto q:freeRects){
                        Pt p=q.clip(r);
                        double ds=(p-r).norm2();
                        if(ds<best)best=ds,goal=p;
                    }
                    r+=(goal-r)*project;break;
                }
            }
        }
        c.r=d.core.clip(r);
    }
    void early(){
        pre=true;init();
        for(int k=0;k<230;k++){
            double g=d.core.h()*.12*pow(.982,k)+1;
            wire(g,0);
            for(int i:d.logic)move(i,.9*g,.86,g,0);
            for(int i:d.macros)move(i,g,.86,g,0);
        }
        pre=false;
        Floorplan(d).run();
    }
#include "face.hpp"
    void run(int steps,bool fresh){
        init();bins.clear();obstacles.clear();
        double capacity=d.core.w()*d.core.h(),a=0;
        for(int i:d.macros){
            Box b=d.cells[i].box().pad(d.halo+setting("CLEAR",7.),d.halo+setting("CLEAR",7.));
            capacity-=b.w()*b.h();obstacles.push_back(b);
        }
        for(int i:d.logic)a+=d.cells[i].m->area();
        double rho=max(min(.8,a/max(1.,capacity)*1.25),setting("DENSITY",.40));
        for(double scale:{4.5,8.,16.,32.,64.})bins.emplace_back(d,scale,rho);
        freeRects.clear();
        vector<double> cuts={d.core.yl,d.core.yh};
        for(auto b:obstacles){cuts.push_back(b.yl);cuts.push_back(b.yh);}
        sort(cuts.begin(),cuts.end());
        for(int k=1;k<(int)cuts.size();k++){
            double lo=max(d.core.yl,cuts[k-1]),hi=min(d.core.yh,cuts[k]);
            if(lo>=hi)continue;
            vector<pair<double,double>> bl;
            for(auto b:obstacles)if(b.yl<hi&&b.yh>lo)bl.emplace_back(b.xl,b.xh);
            sort(bl.begin(),bl.end());double x=d.core.xl;
            bl.emplace_back(d.core.xh,d.core.xh);
            for(auto [l,h]:bl){
                if(l-x>.8)freeRects.push_back({x,lo,l,hi});
                x=max(h,x);
            }
        }
        if(fresh){
            Pt shift{setting("INITX",0)*d.core.w(),setting("INITY",0)*d.core.h()};
            if(shift.len())for(int i:d.logic)d.cells[i].r=d.core.clip(d.cells[i].r+shift);
            for(int k=0;k<int(setting("INIT",90));k++){
                double g=d.core.h()*.08*pow(.97,k)+1;
                wire(g,0);
                for(int i:d.logic)move(i,g,.85,g,0);
            }
            // Orient in y by measured pin-distance improvement.
            for(int pass=0;pass<2;pass++)for(int i:d.macros){
                auto &c=d.cells[i];
                auto score=[&](){double s=0;
                    for(int j:c.nets)if(j>=0&&d.nets[j].pins.size()<100)s+=d.bounds(j).hp();
                    return s;};
                double s=score();c.flip^=2;if(score()>=s)c.flip^=2;
            }
        }
        for(int i:d.macros){
            auto &c=d.cells[i];
            double dy=d.sy/10, shift=dy/2-c.offset(0).y;
            c.r.y=round((c.r.y-shift)/dy)*dy+shift;
        }
        double anchor=setting("FACE",0);
        vector<LocalPoint> plan;
        if(anchor>0){
            plan=localPoints();
            if(fresh&&setting("FACE_SEED",1))for(auto &p:plan){
                d.cells[p.i].r=p.goal;vel[p.i]={};
            }
        }
        DemandMap demand(d,setting("PITCH",15));
        double penalty=setting("RUDY",0);
        double target=setting("TARGET",.55);
        double adjust=setting("HOT_PUSH",1);
        double overload=setting("HOT_BUDGET",.8);
        vector<int> ports;
        vector<double> orig;
        double pull=setting("MPULL",0);
        if(pull)for(int j=0;j<int(d.nets.size());j++){
            auto &n=d.nets[j];
            if(!n.clk&&any_of(n.pins.begin(),n.pins.end(),[&](Term t){return d.cells[t.i].m->block;})){
                ports.push_back(j);orig.push_back(n.weight);
            }
        }
        Field field(d,setting("FINE",14),rho);
        double aniso=setting("ANISO",1),hot=setting("INFLATE",0);
        auto base=field.area;
        double pressure=setting("POISSON",0);
        double length=setting("SMOOTH",9);
        double onset=setting("ONSET",1.);
        double maxstep=setting("MAX_STEP",4);
        double dt=setting("TIME_STEP",1.28);
        double gain=setting("FIELD_GAIN",1.);
        double inertia=setting("INERTIA",.89);
        for(int k=0;k<steps;k++){
            double t=1.*k/steps;
            for(int v=0;v<int(ports.size());v++)
                d.nets[ports[v]].weight=orig[v]*(1+pull*max(0.,1-t*1.8));
            if(k%20==0)decompose();
            double g=(fresh?length:2.)*pow(.16/(fresh?length:8.89),t)+.16;
            if(!pressure)g=(fresh?9.:2.)*pow(.018,t)+.16;
            double f=clamp(t*1.8+.08,0.,1.);
            wire(g,f);
            for(auto [a,b,w]:arcs)edge(a,b,g,w);
            if(anchor>0){
                double strength=anchor*max(0.,1.-(fresh?t:t+.66)*setting("FACE_FADE",1.25));
                for(auto &p:plan){
                    auto delta=d.cells[p.i].r-p.goal;
                    grad[p.i]+=Pt{smooth(delta.x,g),smooth(delta.y,g)}*(p.force*strength);
                }
            }
            if(aniso!=1)for(int i:d.logic)grad[i].y*=aniso;
            matrix.apply(grad,t);
            if(penalty>0){
                if(k%5==0){
                    demand.refresh(k%20==0);
                    if(hot){
                        double thresh=setting("REDUCE",.67);
                        for(int i:d.logic){
                            auto r=d.cells[i].r;
                            int x=clamp(int((r.x-d.core.xl)/demand.dx),0,demand.nx-1);
                            int y=clamp(int((r.y-d.core.yl)/demand.dy),0,demand.ny-1);
                            double sum=0;
                            for(int u=max(0,x-1);u<=min(demand.nx-1,x+1);u++)
                                for(int v=max(0,y-1);v<=min(demand.ny-1,y+1);v++){
                                    auto b=demand.bins[u+v*demand.nx];
                                    auto p=demand.usage(b);
                                    sum+=max(0.,max(p.x,p.y)-thresh)*(1.-b.obs*.8);
                                }
                            double factor=1+min(1.2,hot*sum/9.)*clamp((t-.18)*3.,fresh?0.:.6,1.);
                            field.area[i]=.85*field.area[i]+.15*base[i]*factor;
                        }
                    }
                    demand.compute(target);
                    if(adjust>1.){
                        auto prev=std::move(demand.force);
                        demand.refresh(false);demand.force.resize(prev.size());
                        demand.compute(overload);
                        for(int i:d.logic)demand.force[i]=demand.force[i]*(adjust-1.)+prev[i];
                    }
                }
                for(int i:d.logic){
                    Pt v=demand.force[i]*penalty;
                    if(v.norm2()>6.25)v=v*(2.5/sqrt(v.norm2()));
                    grad[i]+=v*((fresh?.65:.9)*min(1.,t*5.)*(1.-.5*pow(t,6)));
                }
            }
            if(pressure>0){
                double w=fresh?min(1.,(.08+t*2)*onset):1.;
                field.apply(d,grad,pressure*w*pow(gain,t));
            }
            for(int q=0;q<(int)bins.size();q++){
                if(pressure&&q>=3)break;
                double p=clamp((t-.07*(3-q))*2.7,.02,1.);
                double force=(fresh?p:1.)*min(1.,.12+t*2)*(.55+.75*t);
                double scales[]={2.7,2.2,2.2,1.9,1.4};
                bins[q].apply(d,grad,force*scales[q]*setting("SPREAD",1.));
            }
            double cap=clamp(1.4*g,.18,maxstep);
            double eta=min(g*.74,dt)*(1-.8*pow(t,8));
            for(int i:d.logic)move(i,eta,inertia-.44*pow(t,4),cap,min(1.,.04+t*2)*(project==1?1.:min(1.,project*(.1+t*2.))));
            if(k%100==99||k==steps-1)d.report("GP "+to_string(k));
        }
    }
};
