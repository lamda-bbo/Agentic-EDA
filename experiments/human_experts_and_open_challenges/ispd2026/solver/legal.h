#pragma once
#include "core.h"

// Row fragments use half-open intervals in integer site indices.
struct Region {
    int l,r; bool soft;
};
int x0,rowY,nx,ny;
vector<vector<Region>> regions;
vector<unsigned char> flipRow;
vector<unsigned char> available;
long long capacity=0,softCapacity=0;
int divFloor(int a,int b){return int(floor(double(a)/b));}
int divCeil(int a,int b){return -divFloor(-a,b);}
void prepareRows(){
    x0=rowY=INT_MAX;
    int x1=INT_MIN,y1=INT_MIN;
    for(auto r:rows){
        x0=min(x0,r.x);rowY=min(rowY,r.y);
        x1=max(x1,r.x+sx*r.n);y1=max(y1,r.y+sy);
    }
    nx=divCeil(x1-x0,sx);ny=divCeil(y1-rowY,sy);
    available.assign(nx*ny,0);
    flipRow.resize(ny);
    for(auto r:rows){
        int x=(r.x-x0)/sx,y=(r.y-rowY)/sy;
        if(x*sx+x0!=r.x||y*sy+rowY!=r.y)fail("Incompatible row grids");
        fill_n(available.begin()+y*nx+x,r.n,1);
        flipRow[y]=r.fs?2:0;
    }
    auto block=[](Rect b){
        int xl=max(0,divFloor(b.x-x0,sx)),xr=min(nx,divCeil(b.u-x0,sx));
        if(xl>=xr)return;
        for(int y=max(0,divFloor(b.y-rowY,sy));y<min(ny,divCeil(b.v-rowY,sy));y++){
            auto t=available.data()+y*nx;
            if(b.soft){for(int x=xl;x<xr;x++)if(t[x])t[x]=2;}
            else fill(t+xl,t+xr,0);
        }
    };
    for(auto r:blocks)block(r);
    long long demand=0,flex=0,minArea=0;
    for(auto &g:inst){
        auto &m=g.cell();
        if(g.io)continue;
        if(g.fixed)block({g.x,g.y,g.x+m.w,g.y+m.h,false});
        else{
            if(m.h!=sy||m.w%sx)fail("Unexpected cell size "+m.name);
            demand+=m.w/sx;
            if(m.softOK())flex+=m.w/sx;
            int w=m.w;for(int k:groups[m.group])w=min(w,lib[k].w);
            minArea+=w/sx;
        }
    }
    regions.resize(ny);
    for(int y=0;y<ny;y++){
        auto t=available.data()+y*nx;
        for(int x=0;x<nx;){
            if(!t[x]){x++;continue;}
            int l=x;while(x<nx&&t[x]==t[l])x++;
            bool soft=t[l]==2;
            regions[y].push_back({l,x,soft});
            (soft?softCapacity:capacity)+=x-l;
        }
    }
    logmsg("Rows ",nx,"x",ny," sites, usable ",capacity,", soft ",softCapacity,", utilization ",1.*demand/capacity,", flex ",1.*flex/capacity,", minimum ",1.*minArea/capacity);
}
void verifyPlacement(){
    auto grid=available;
    double disp=0;float mx=0;int count=0;
    for(int i=0;i<int(inst.size());i++){
        auto &g=inst[i];
        auto &m=g.cell();
        if(g.fixed){
            if(g.x!=orig[i].x||g.y!=orig[i].y||g.m!=orig[i].m)fail("Fixed cell changed");
            continue;
        }
        int x=(g.x-x0)/sx,y=(g.y-rowY)/sy,w=m.w/sx;
        if(g.x!=x*sx+x0||g.y!=y*sy+rowY||y<0||y>=ny||x<0||x+w>nx||(g.flip&2)!=flipRow[y])fail("Off grid "+iname(i));
        for(int j=x;j<x+w;j++){
            auto &z=grid[y*nx+j];
            if(!z||(z==2&&!m.softOK()))fail("Illegal site "+iname(i));
            z=0;
        }
        if(i<nOrig){
            if(m.group!=lib[orig[i].m].group)fail("Illegal master "+iname(i));
            float d=scale*(abs(g.x-orig[i].x)+abs(g.y-orig[i].y));
            mx=max(mx,d);disp+=d;count++;
        }else if(!m.repeater())fail("Illegal new cell");
    }
    logmsg("Placement checked, average displacement ",disp/max(1,count)," um, maximum ",mx);
}

// Abacus legalization. Each segment keeps an isotonic regression of the
// desired x coordinates after subtracting cumulative cell widths.
struct Segment {
    struct Cluster {
        int first,sumW,weight;
        double sum,err;
        int x;
    };
    Region reg;
    vector<int> cells;
    vector<Cluster> clusters;
    int used=0;
    double price(int i,int w,int weight,double target,bool commit){
        Cluster c{int(cells.size()),w,weight,weight*target,0,0};
        int k=clusters.size();
        double penalty=0;
        while(true){
            c.x=clamp(int(floor(c.sum/c.weight+.5)),reg.l,reg.r-c.sumW);
            double offset=c.x-c.sum/c.weight;
            if(k==0||clusters[k-1].x+clusters[k-1].sumW<=c.x){
                penalty+=c.err+c.weight*offset*offset;break;
            }
            auto &a=clusters[--k];
            double dx=a.x-a.sum/a.weight;
            penalty-=a.err+a.weight*dx*dx;
            double dist=a.sum/a.weight+a.sumW-c.sum/c.weight;
            c.err+=a.err+dist*dist*a.weight*c.weight/(c.weight+a.weight);
            c.sum+=a.sum-double(a.sumW)*c.weight;
            c.sumW+=a.sumW;c.weight+=a.weight;c.first=a.first;
        }
        if(commit){
            used+=w;cells.push_back(i);
            clusters.resize(k);clusters.push_back(c);
        }
        return penalty;
    }
    void place(int y){
        int idx=0;
        for(auto &c:clusters){
            int pos=c.x;
            for(int end=c.x+c.sumW;pos<end;){
                auto &g=inst[cells[idx++]];
                g.x=x0+pos*sx;g.y=rowY+y*sy;g.flip=(g.flip&1)|flipRow[y];
                pos+=g.cell().w/sx;
            }
        }
    }
};
bool abacus(){
    vector<vector<Segment>> segments(ny);
    for(int y=0;y<ny;y++)for(auto &r:regions[y])segments[y].push_back({r});
    vector<int> order;
    long long area=0;
    for(int i=0;i<int(inst.size());i++)if(!inst[i].fixed){
        order.push_back(i);area+=inst[i].cell().w/sx;
    }
    if(area>capacity+softCapacity)return false;
    sort(order.begin(),order.end(),[](int i,int j){
        auto &a=inst[i],&b=inst[j];
        int x=2*a.x+a.cell().w,u=2*b.x+b.cell().w;
        return tie(x,a.y,i)<tie(u,b.y,j);
    });
    for(int i:order){
        auto &g=inst[i];auto &m=g.cell();int w=m.w/sx;
        double tx=double(g.x-x0)/sx,ty=double(g.y-rowY)/sy;
        int iy=clamp(int(round(ty)),0,ny-1);
        int wt=i<nOrig?2:1;
        bool flex=m.softOK();
        double best=1e30;Segment *choice=nullptr;
        for(int dy=0;dy<ny;dy++){
            if(dy&&pow(max(0.,dy-.5)*sy/sx,2)*wt>=best)break;
            for(int y:{iy-dy,iy+dy}){
                if(y<0||y>=ny)continue;
                double dycost=(ty-y)*sy/sx;dycost=dycost*dycost*wt;
                if(dycost>=best)continue;
                auto &ss=segments[y];
                auto it=lower_bound(ss.begin(),ss.end(),tx,[](auto &s,double x){return s.reg.r<x;});
                auto trial=[&](Segment &s){
                    auto r=s.reg;
                    double dx=max({0.,r.l-tx,tx+w-r.r});
                    if(dycost+dx*dx*wt>=best)return false;
                    if(r.r-r.l-s.used<w||(!flex&&r.soft))return true;
                    double price=dycost+s.price(i,w,wt,tx,false);
                    if(price<best){choice=&s;best=price;}
                    return true;
                };
                for(auto j=it;j!=ss.end()&&trial(*j);++j){}
                for(auto j=it;j!=ss.begin();)if(!trial(*--j))break;
                if(dy==0)break;
            }
        }
        if(!choice)return false;
        choice->price(i,w,wt,tx,true);
    }
    for(int y=0;y<ny;y++)for(auto &s:segments[y])s.place(y);
    logmsg("Legalized ",order.size()," cells, utilization ",1.*area/capacity);
    return true;
}

// Under severe row fragmentation an x-ordered sweep can consume all
// fragments long enough to hold a remaining large gate. Repack rigid
// cells first, in order of width, using best fit. This is a last resort.
bool packByWidth(){
    struct Bin {
        int row;
        Region region;
        vector<int> items;
    };
    vector<Bin> bins;
    using Slots=set<pair<int,int>>;
    Slots hard,soft;
    for(int y=0;y<ny;y++)for(auto r:regions[y]){
        (r.soft?soft:hard).emplace(r.r-r.l,int(bins.size()));
        bins.push_back({y,r});
    }
    vector<int> order;
    for(int i=0;i<int(inst.size());i++)if(!inst[i].fixed)order.push_back(i);
    sort(order.begin(),order.end(),[](int i,int j){
        auto key=[](auto &g){return tuple(g.cell().softOK(),-g.cell().w,g.y,g.x);};
        return key(inst[i])<key(inst[j]);
    });
    for(int i:order){
        auto &g=inst[i];int w=g.cell().w/sx;
        auto assign=[&](Slots &free){
            auto p=free.lower_bound({w,0});
            if(p==free.end())return false;
            auto [room,k]=*p;
            free.erase(p);
            bins[k].items.push_back(i);
            if(room>w)free.emplace(room-w,k);
            return true;
        };
        if(g.cell().softOK()&&assign(soft))continue;
        if(!assign(hard))return false;
    }
    for(auto &[y,r,items]:bins){
        sort(items.begin(),items.end(),[](int i,int j){return inst[i].x<inst[j].x;});
        Segment s{r};
        for(int i:items)s.price(i,inst[i].cell().w/sx,1,double(inst[i].x-x0)/sx,true);
        s.place(y);
    }
    return true;
}
struct NoSpace {};
void legalize(){
    if(abacus())return;
    // The timing graph is unaffected by shrinking equivalent masters.
    logmsg("Row assignment under pressure. Retrying with smaller footprints.");
    for(auto &g:inst)if(!g.fixed){
        int select=g.m;
        for(int k:groups[g.cell().group]){
            auto &m=lib[k];
            if((g.cell().buf&&!m.buf)||(g.cell().inv&&!m.inv))continue;
            if(m.w<lib[select].w||(m.w==lib[select].w&&m.vt==g.cell().vt&&m.sumCap<lib[select].sumCap))
                select=k;
        }
        g.m=select;
    }
    if(abacus()||packByWidth())return;
    throw NoSpace{};
}
