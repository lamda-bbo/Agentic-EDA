#pragma once
#include <bits/stdc++.h>
using namespace std;
inline double setting(string key,double value) {
    if (auto s=getenv(key.c_str())) return atof(s);
    return value;
}
inline double seconds(){return clock()*1./CLOCKS_PER_SEC;}
struct Pt {
    double x=0,y=0;
    Pt operator+(Pt b)const{return {x+b.x,y+b.y};}
    Pt operator-(Pt b)const{return {x-b.x,y-b.y};}
    Pt operator*(double k)const{return {x*k,y*k};}
    void operator+=(Pt b){x+=b.x;y+=b.y;}
    double len()const{return abs(x)+abs(y);}
    double norm2()const{return x*x+y*y;}
    double& operator[](int i){return i?y:x;}
};
#include "octants.hpp"
struct Box {
    double xl=1e10,yl=1e10,xh=-1e10,yh=-1e10;
    void add(Pt p) {
        xl=min(xl,p.x); yl=min(yl,p.y); xh=max(xh,p.x); yh=max(yh,p.y);
    }
    Pt center()const{return {(xl+xh)/2,(yl+yh)/2};}
    double w()const{return xh-xl;}
    double h()const{return yh-yl;}
    double hp()const{return max(0.,w()+h());}
    Pt clip(Pt p)const{return {clamp(p.x,xl,xh),clamp(p.y,yl,yh)};}
    double dist(Pt p)const{return (p-clip(p)).len();}
    Box pad(double x,double y)const{return {xl-x,yl-y,xh+x,yh+y};}
};
struct Port {string name; bool out; Pt offset; double cap; bool clk;};
struct Master {
    string name,func,base;
    double w=0,h=0;
    bool block=false,seq=false;
    int drive=1;
    vector<Port> ports;
    int find(string p)const{
        for(int k=0;k<(int)ports.size();k++)if(ports[k].name==p)return k;
        throw runtime_error("Unknown terminal "+name+" "+p);
    }
    double area()const{return w*h;}
};
struct Term {int i,p;};
struct Cell {
    string name;
    Master *m;
    Pt r;
    int flip=0; // bit 0 = reflect x, bit 1 = reflect y
    bool io=false;
    double delay=0;
    vector<int> nets;
    double minDelay=0;
    Pt offset(int p)const{
        Pt d=m->ports[p].offset;
        return {flip&1?-d.x:d.x,flip&2?-d.y:d.y};
    }
    Box box()const{return Box{r.x,r.y,r.x,r.y}.pad(m->w/2,m->h/2);}
};
struct Net {
    string name;
    bool clk=false;
    vector<Term> pins;
    double weight=1;
};
struct Circuit {
    map<string,Master> lib;
    map<int,Master*> buf;
    set<string> forbidden;
    vector<Cell> cells;
    vector<Net> nets;
    vector<int> macros,logic,ios;
    double u,period,sx,sy,halo;
    Box core;
    int initCells,initNets;
    mt19937 rng{1234};
    double rnd(){return rng()*(1./4294967296.);}
    Pt pos(Term t)const{auto &c=cells[t.i];return c.r+c.offset(t.p);}
    Port& port(Term t)const{return cells[t.i].m->ports[t.p];}
    Box bounds(int j)const{Box b;for(auto t:nets[j].pins)b.add(pos(t));return b;}
    double area()const{double a=0;for(auto &c:cells)if(!c.io)a+=c.m->area();return a;}
    void read(istream &is) {
        int nm,nc,ni,nn;
        is>>u>>period>>core.xl>>core.yl>>core.xh>>core.yh>>sx>>sy>>halo;
        core={core.xl/u,core.yl/u,core.xh/u,core.yh/u};
        sx/=u;sy/=u;halo/=u;
        is>>nm;
        for(int k=0;k<nm;k++){
            string name; int np;
            is>>name;
            Master &m=lib[name];m.name=name;
            is>>m.w>>m.h>>m.block>>m.seq>>m.func>>np;
            m.w/=u;m.h/=u;
            auto div=name.rfind("_X"); m.base=name.substr(0,div);
            if(div!=string::npos)m.drive=atoi(name.c_str()+div+2);
            m.ports.resize(np);
            for(auto &p:m.ports){
                is>>p.name>>p.out>>p.offset.x>>p.offset.y>>p.cap>>p.clk;
                p.offset={p.offset.x/u-m.w/2,p.offset.y/u-m.h/2};
            }
            if(np==2 && !m.seq && m.func==m.ports[0].name && m.ports[1].out){
                if(!buf.count(m.drive)||m.base.size()<buf[m.drive]->base.size())buf[m.drive]=&m;
            }
        }
        int bad;is>>bad;while(bad--){string name;is>>name;forbidden.insert(name);}
        is>>nc>>ni>>nn;
        unordered_map<string,int> idx;
        cells.resize(nc+ni); nets.resize(nn);
        for(int i=0;i<nc+ni;i++){
            auto &c=cells[i];
            is>>c.name;
            if(i<nc){
                string m;is>>m;
                c.m=&lib.at(m); c.r=core.center();
                (c.m->block?macros:logic).push_back(i);
            }else{
                bool out;is>>out>>c.r.x>>c.r.y>>c.delay;
                string extra;getline(is,extra);
                if(!(istringstream(extra)>>c.minDelay))c.minDelay=c.delay;
                c.r=c.r*(1/u); c.io=true; ios.push_back(i);
                c.m=&lib[out?"#in":"#out"];
                c.m->ports={{"@",out,{},0,false}};
            }
            idx[c.name]=i;
        }
        for(auto &n:nets){
            int np;is>>n.name>>n.clk>>np;
            n.pins.resize(np);
            for(auto &t:n.pins){
                string i,p; is>>i>>p;
                t.i=idx.at(i); t.p=cells[t.i].m->find(p);
            }
            for(int k=0;k<np;k++)if(port(n.pins[k]).out){swap(n.pins[0],n.pins[k]);break;}
        }
        initCells=cells.size(); initNets=nn;
        cells.reserve(initCells*2);nets.reserve(nn*2);
        link();
        cerr<<"Read "<<nc<<" cells, "<<ni<<" IOs, "<<nn<<" nets. Area "<<fixed<<setprecision(2)<<area()<<endl;
    }
    void link(){
        for(auto &c:cells)c.nets.assign(c.m->ports.size(),-1);
        for(int j=0;j<(int)nets.size();j++)for(auto t:nets[j].pins)cells[t.i].nets[t.p]=j;
    }
    // Rectilinear Prim tree, ordered root before children.
    vector<pair<int,int>> mst(const vector<Term>&v,int root=0)const{
        int n=v.size();
        vector<double>d(n,1e30); vector<int> p(n,-1); vector<Pt> xy;
        for(auto t:v)xy.push_back(pos(t));
        if(n>=2048){
            auto tree=octantTree(xy,root);
            if(int(tree.size())==n-1)return tree;
        }
        vector<pair<int,int>> edges;
        int i=root;
        for(int k=1;k<n;k++){
            int best=-1; double cost=1e40;d[i]=-1;
            for(int j=0;j<n;j++)if(d[j]>=0){
                double w=(xy[i]-xy[j]).len();
                if(w<d[j])d[j]=w,p[j]=i;
                if(d[j]<cost)best=j,cost=d[j];
            }
            edges.emplace_back(p[best],best);i=best;
        }
        return edges;
    }
    void report(string title){
        double hp=0,r=0,clk=0,hi=0,io=0,mac=0;
        for(int j=0;j<(int)nets.size();j++){
            auto &n=nets[j];if(n.pins.size()<2)continue;
            hp+=bounds(j).hp();double w=0;
            for(auto [a,b]:mst(n.pins))w+=(pos(n.pins[a])-pos(n.pins[b])).len();
            r+=w;
            if(n.clk)clk+=w;
            else if(n.pins.size()>40)hi+=w;
            else if(any_of(n.pins.begin(),n.pins.end(),[&](Term t){return cells[t.i].io;}))io+=w;
            else if(any_of(n.pins.begin(),n.pins.end(),[&](Term t){return cells[t.i].m->block;}))mac+=w;
        }
        cerr<<title<<" t="<<seconds()<<" hpwl="<<long(hp)<<" MST="<<long(r)<<" (clk "<<long(clk)<<", high "<<long(hi)<<", io "<<long(io)<<", mem "<<long(mac)<<") area="<<area()<<"\n";
    }
};
