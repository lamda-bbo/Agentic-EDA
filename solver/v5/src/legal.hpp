#pragma once
#include "circuit.hpp"
struct Row {int y,l,h;};
struct Legal {
    Circuit &d;
    int nx,ny;
    vector<Row> rows;
    vector<pair<int,int>> taps;
    vector<vector<int>> occ;
    vector<int> x,y,w;
    double tapdist;
    Pt coord(int a,int b,int width){
        return {d.core.xl+(a+.5*width)*d.sx,d.core.yl+(b+.5)*d.sy};
    }
    void addrow(int b,int l,int h){
        if(h-l<12)return;
        rows.push_back({b,l,h});
        fill(occ[b].begin()+l,occ[b].begin()+h,-1);
        int n=1+int((h-l-1)*d.sx/tapdist);
        for(int j=0;j<=n;j++){
            int a=l+(h-l-1)*j/n;
            taps.emplace_back(a,b);occ[b][a]=-2;
        }
    }
    Legal(Circuit& d):d(d){
        nx=lround(d.core.w()/d.sx);ny=lround(d.core.h()/d.sy);
        tapdist=setting("TAP_DISTANCE",119.5);
        occ.assign(ny,vector<int>(nx,-2));
        for(int b=0;b<ny;b++){
            double v=d.core.yl+b*d.sy;
            vector<pair<int,int>> cut;
            for(int i:d.macros){
                Box r=d.cells[i].box().pad(d.halo,d.halo);
                if(v+d.sy>r.yl+1e-5&&v<r.yh-1e-5)
                    cut.emplace_back(floor((r.xl-d.core.xl)/d.sx+1e-6),ceil((r.xh-d.core.xl)/d.sx-1e-6));
            }
            sort(cut.begin(),cut.end());
            int t=0;
            for(auto [l,h]:cut){addrow(b,t,l);t=max(t,h);}
            addrow(b,t,nx);
        }
        cerr<<rows.size()<<" subrows, "<<taps.size()<<" taps\n";
    }
    template<class F>
    void candidates(int i,Pt r,int pad,double&limit,F fn){
        double a0=(r.x-d.core.xl)/d.sx-.5*w[i],b0=(r.y-d.core.yl)/d.sy-.5;
        int bc=clamp(int(round(b0)),0,ny-1);
        for(int off=0;off<ny&&off*d.sy<=limit+d.sy;off++)for(int b:{bc-off,bc+off}){
            if(b<0||b>=ny)continue;
            int l=max(0,int(a0-limit/d.sx)),h=min(nx-w[i],int(a0+limit/d.sx));
            auto &o=occ[b];
            int ac=clamp(int(round(a0)),0,nx-w[i]);
            // Check both sides of the nearest gap before proceeding to the next row.
            for(int dir:{-1,1}){
                int a=dir==-1?ac:ac+1;
                while(l<=a&&a<=h&&abs(a-a0)*d.sx<=limit){
                    int fail=-1;
                    if(dir>0){
                        for(int t=a+w[i]+pad-1;t>=a-pad;t--)if(t>=nx||t<0||o[t]!=-1){fail=t;break;}
                    }else{
                        for(int t=a-pad;t<a+w[i]+pad;t++)if(t>=nx||t<0||o[t]!=-1){fail=t;break;}
                    }
                    if(fail>=0){a=dir>0?fail+1+pad:fail-w[i]-pad;continue;}
                    if(a>=pad&&a+w[i]+pad<=nx)fn(a,b);
                    break;
                }
            }
            if(!off)break;
        }
    }
    // Return a free site for a prospective appended cell. The caller
    // commits the site with assign only after the cell has been created.
    pair<int,int> vacancy(int i,Master *m,Pt target,double radius){
        x.resize(i+1);y.resize(i+1);w.resize(i+1);
        w[i]=lround(m->w/d.sx);
        pair<int,int> result{-1,-1};
        if(w[i]<=nx)candidates(i,target,0,radius,[&](int a,int b){
            double distance=(coord(a,b,w[i])-target).len();
            if(distance<radius){result={a,b};radius=distance;}
        });
        return result;
    }
    void assign(int i,int a,int b,int flip){
        auto &c=d.cells[i];x[i]=a;y[i]=b;
        c.r=coord(a,b,w[i]);c.flip=(b%2)*2+(flip&1);
        fill_n(&occ[b][a],w[i],i);
    }
    void run(){
        x.resize(d.cells.size());y.resize(x.size());w.resize(x.size());
        for(int i:d.logic)w[i]=lround(d.cells[i].m->w/d.sx);
        auto order=d.logic;
        stable_sort(order.begin(),order.end(),[&](int i,int j){return w[i]>w[j];});
        double total=0,mx=0;
        for(int i:order){
            auto &c=d.cells[i];
            double best=1e30;
            int ax=-1,by=-1;
            for(int pad=setting("PADDING",1);pad>=0&&ax<0;pad--){
                for(double radius=3;radius<4*(d.core.hp()+10)&&ax<0;radius*=2){
                    double limit=radius;
                    candidates(i,c.r,pad,limit,[&](int a,int b){
                        double e=(coord(a,b,w[i])-c.r).norm2();
                        if(e<best){best=e;ax=a;by=b;limit=sqrt(e);}
                    });
                    if(pad&&radius>=6&&ax<0)break;
                }
            }
            if(ax<0)throw runtime_error("placement failed "+c.name);
            total+=sqrt(best);mx=max(mx,sqrt(best));assign(i,ax,by,c.flip);
        }
        cerr<<"Displacement mean "<<total/order.size()<<" max "<<mx<<"\n";
        d.report("legal");
    }
    // Local HPWL refinement with pin offsets, mirroring and bounded movement.
    void refine(int passes){
        struct Local {int p; Box b; double w;};
        double compact=setting("CLOCK_FINE",0);
        double align=setting("CLOCK_ALIGN",0);
        double next=setting("CLOCK_NEXT",.20);
        vector<int> order=d.logic;
        for(int pass=0;pass<passes;pass++){
            shuffle(order.begin(),order.end(),d.rng);
            int moves=0;
            for(int i:order){
                Cell &c=d.cells[i];
                vector<Local> nbr;vector<double> xx,yy;
                int ck=-1;
                vector<Pt> leaves;
                for(int p=0;p<(int)c.nets.size();p++){
                    int j=c.nets[p];if(j<0)continue;
                    auto &n=d.nets[j];int k=n.pins.size();if(k<=1||k>100)continue;
                    Box b;
                    for(auto t:n.pins)if(t.i!=i)b.add(d.pos(t));
                    if(b.xl>b.xh)continue;
                    double r=n.weight*(k>16?.22:k>5?.72:1.);
                    if(n.clk)r*=.7;
                    // The interior sinks of a wide clock leaf have zero
                    // HPWL gradient. Encourage neighboring clock pins to
                    // share a track, using the two nearest leaf sinks.
                    if(compact&&n.clk&&c.m->seq&&k>=6&&n.pins[0].i!=i){
                        ck=p;
                        for(int q=1;q<k;q++)if(n.pins[q].i!=i)
                            leaves.push_back(d.pos(n.pins[q]));
                    }
                    nbr.push_back({p,b,r});
                    if(k<=10){
                        xx.push_back(b.xl);xx.push_back(b.xh);
                        yy.push_back(b.yl);yy.push_back(b.yh);
                    }
                }
                auto old=c.r;int ori=c.flip;
                double best=1e30;int ax=x[i],by=y[i],of=ori;
                auto test=[&](int a,int b){
                    for(int f=0;f<2;f++){
                        c.flip=(b%2)*2+f;
                        Pt r=coord(a,b,w[i]);double cost=(old-r).len()*.10;
                        for(auto &u:nbr)cost+=u.w*u.b.dist(r+c.offset(u.p));
                        if(ck>=0&&leaves.size()>=2){
                            Pt pin=r+c.offset(ck);
                            double first=1e9,second=1e9;
                            for(auto q:leaves){
                                auto delta=pin-q;
                                double dist=delta.len()+align*min(1.,abs(delta.x));
                                if(dist<first)second=first,first=dist;
                                else second=min(second,dist);
                            }
                            cost+=compact*(first+next*second);
                        }
                        if(cost<best){best=cost;ax=a;by=b;of=c.flip;}
                    }
                };
                fill_n(&occ[y[i]][x[i]],w[i],-1);test(x[i],y[i]);
                double limit=(pass==0?3.3:2.);
                candidates(i,old,0,limit,test);
                if(xx.size()){
                    sort(xx.begin(),xx.end());sort(yy.begin(),yy.end());int k=xx.size()/2;
                    Pt target=Box{xx[k-1],yy[k-1],xx[k],yy[k]}.clip(old);
                    Pt delta=target-old;
                    if(delta.len()>5)target=old+delta*(5/delta.len());
                    if(delta.len()>.4)candidates(i,target,0,limit,test);
                }
                moves+=ax!=x[i]||by!=y[i];assign(i,ax,by,of);
            }
            cerr<<"Detailed pass "<<pass<<" moved "<<moves<<"\n";
        }
        d.report("refined");
    }
    void write(ostream &os){
        for(auto [b,l,h]:rows)os<<"R "<<l<<" "<<h<<" "<<b<<"\n";
        for(auto [a,b]:taps)os<<"T "<<a<<" "<<b<<"\n";
        for(auto &c:d.cells)if(!c.io){
            auto b=c.box();
            os<<"C "<<c.name<<" "<<c.m->name<<" "<<lround(b.xl*d.u)<<" "<<lround(b.yl*d.u)<<" "<<c.flip<<"\n";
        }
        for(auto &n:d.nets)if(n.pins.size()){
            os<<"N "<<n.name<<" "<<n.clk;
            for(auto t:n.pins){
                Cell &c=d.cells[t.i];
                if(c.io)os<<" PIN "<<c.name;
                else os<<" "<<c.name<<" "<<d.port(t).name;
            }
            os<<"\n";
        }
    }
};
