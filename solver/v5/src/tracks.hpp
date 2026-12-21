#pragma once
#include "circuit.hpp"
// Track intersection graph. Odd layers are contiguous along X.
// A vertex's spacing window consists of other vertices on its track.
// Across neighboring tracks only the cut spacing rule is tighter than the pitch.
struct Node {
    int x,y,up,dn,tile,z,before,after;
    bool end1,end2;
    int distance(int a,int b)const{return abs(x-a)+abs(y-b);}
};
// Only search and congestion state are stored per intersection.
// The geometry of a vertex is the product of two 1-D records.
struct State {
    int dist=INT_MAX,from=0;
    unsigned history:29,tree:1,closed:1,selfvia:1;
    short occ=0;
    unsigned char vocc=0,used=0;
    State():history(0),tree(0),closed(0),selfvia(0){}
};
#include "overlay.hpp"
struct Axis {
    int pos,up,dn,tile;
    int low=0,high=0;
};
struct Plane {
    int z=0,start=0,nx=0,ny=0;
    vector<int> x,y;
    vector<Axis> horizontal,vertical;
    int length=0;
    Node at(int v)const{
        int k=v-start,track=k/length,t=k%length;
        const auto &a=horizontal[z&1?t:track];
        const auto &b=vertical[z&1?track:t];
        const auto &cur=z&1?a:b;
        return {a.pos,b.pos,max(0,a.up+b.up),max(0,a.dn+b.dn),
                a.tile+b.tile,z,cur.low,cur.high,t==0,t+1==length};
    }
    void prepare(Plane *prev,Plane *next,int size,int stride,int sep){
        auto build=[&](const vector<int>&axis,vector<Axis>&out,bool isX){
            // Each coordinate contributes one summand of an adjacent
            // layer's vertex ID. Missing tracks map to a negative sum.
            auto part=[&](Plane *p,int pos){
                if(!p)return -INT_MAX/2;
                auto &w=isX?p->x:p->y;
                auto it=lower_bound(w.begin(),w.end(),pos);
                if(it==w.end()||*it!=pos)return -INT_MAX/2;
                int index=it-w.begin();
                return isX?p->id(index,0):p->id(0,index)-p->start;
            };
            for(int pos:axis){
                int tile=isX?pos/size*11+z:pos/size*stride*11;
                out.push_back({pos,part(next,pos),part(prev,pos),tile});
            }
        };
        build(x,horizontal,true);build(y,vertical,false);
        auto &line=(z&1)?horizontal:vertical;
        length=line.size();
        for(int i=0;i<length;i++){
            auto &a=line[i];
            while(i>a.low&&a.pos-line[i-a.low-1].pos<sep)a.low++;
            while(i+a.high+1<length&&line[i+a.high+1].pos-a.pos<sep)a.high++;
        }
    }
    int id(int a,int b)const{return start+((z&1)?b*nx+a:a*ny+b);}
    int nearest(int px,int py)const{
        auto ix=[](const vector<int>&v,int t){
            int j=lower_bound(v.begin(),v.end(),t)-v.begin();
            if(j==int(v.size())||(j>0&&v[j]-t>t-v[j-1]))--j;
            return j;
        };
        return id(ix(x,px),ix(y,py));
    }
    template<class F>void rect(int a,int b,int c,int d,F visit)const{
        int l=lower_bound(x.begin(),x.end(),a)-x.begin();
        int h=upper_bound(x.begin(),x.end(),c)-x.begin();
        int r=lower_bound(y.begin(),y.end(),b)-y.begin();
        int t=upper_bound(y.begin(),y.end(),d)-y.begin();
        if(z&1){for(int j=r;j<t;j++)for(int i=l;i<h;i++)visit(id(i,j));}
        else for(int i=l;i<h;i++)for(int j=r;j<t;j++)visit(id(i,j));
    }
};
struct Rule {int width,space,cut,cspace;};
struct Grid {
    int u,xl,yl,xh,yh;
    Plane layer[11];
    Rule rule[11]{};
    struct Demand {int n=0,occ=0,cost=0;};
    vector<Demand> tiles;
    struct Geometry {
        // Index planes by coarse blocks. Only blocks spanning the
        // boundary of two layers require a correction.
        vector<const Plane*> pages;
        void init(Plane *layer,int n){
            int z=2;
            for(int v=0;v<n;v+=4096){
                while(z<10&&layer[z+1].start<=v)z++;
                pages.push_back(&layer[z]);
            }
        }
        const Plane *plane(int v)const{
            auto p=pages[v>>12];
            while(p->z<10&&p[1].start<=v)p++;
            return p;
        }
        Node operator[](int v)const{
            if(!v)return {};
            return plane(v)->at(v);
        }
    } nodes;
    StateArray state;
    bool snapshot=false;
    void copyGeometry(const Grid &source){
        u=source.u;xl=source.xl;yl=source.yl;xh=source.xh;yh=source.yh;
        copy_n(source.layer,11,layer);
        copy_n(source.rule,11,rule);
        nodes.init(layer,int(source.state.size()));
        snapshot=true;
    }
    // Most track nodes never participate in negotiation. They share
    // the read-only zero record. Allocate costs on the first conflict.
    struct Penalties {int metal=0,cut=0;};
    vector<Penalties> history{{}};
    Penalties &penalize(int v){
        unsigned slot=state[v].history;
        if(!slot){
            slot=history.size();
            if(slot>=(1U<<29))throw runtime_error("Too many history entries");
            state[v].history=slot;
            history.emplace_back();
        }
        return history[slot];
    }
    static constexpr int BLOCK=10000,CUT_BLOCK=128;
    vector<int> tracks(int start,int bound,int step,int w){
        vector<int> v;
        for(int x=start;x<=bound-w/2;x+=step)if(x>=w/2)v.push_back(x);
        return v;
    }
    void read(istream &in){
        int xa,dx,ya,dy,xb,bx,yb,by;
        in>>u>>xl>>yl>>xh>>yh>>xa>>dx>>ya>>dy>>xb>>bx>>yb>>by;
        for(int z=1;z<=10;z++){
            auto &r=rule[z];in>>r.width>>r.space>>r.cut>>r.cspace;
        }
        auto X=tracks(xa,xh,dx,rule[2].width),Y=tracks(ya,yh,dy,rule[3].width);
        auto U=tracks(xb,xh,bx,rule[4].width),V=tracks(yb,yh,by,rule[5].width);
        auto X3=X;
        X3.insert(X3.end(),U.begin(),U.end());
        sort(X3.begin(),X3.end());X3.erase(unique(X3.begin(),X3.end()),X3.end());
        auto X8=tracks(xb+bx,xh,3*bx,rule[8].width),Y7=tracks(yb+by,yh,3*by,rule[7].width);
        auto X10=tracks(xb+4*bx,xh,6*bx,rule[10].width),Y9=tracks(yb+4*by,yh,6*by,rule[9].width);
        int n=1;
        for(int z=2;z<=10;z++){
            auto &g=layer[z];g.z=z;g.start=n;
            g.x=z==2?X:z==3?X3:z<8?U:z<10?X8:X10;
            g.y=z<5?Y:z<7?V:z<9?Y7:Y9;
            g.nx=g.x.size();g.ny=g.y.size();
            if(!g.nx||!g.ny||n+int64_t(g.nx)*g.ny>=INT_MAX/2)
                throw runtime_error("Unsupported grid extent");
            n+=g.nx*g.ny;
        }
        cerr<<n<<" track intersections ("<<int64_t(n)*sizeof(State)/1000000<<" MB)\n";
        int size=u*7;
        int stride=xh/size+1;
        state.resize(n);
        nodes.init(layer,n);
        for(int z=2;z<=10;z++){
            auto &g=layer[z]; auto &r=rule[z];
            int sep=r.width+r.space+(z<=3?r.width:0);
            g.prepare(z>2?&layer[z-1]:nullptr,z<10?&layer[z+1]:nullptr,size,stride,sep);
        }
        int m;in>>m;
        while(m--){
            int z,a,b,c,d;in>>z>>a>>b>>c>>d;
            obstacle(z,a,b,c,d);
        }
        tiles.resize(stride*(yh/size+1)*11);
        for(int z=2;z<=10;z++){
            auto &g=layer[z];
            int half=rule[z].width/2;
            for(int v=g.start;v<g.start+g.nx*g.ny;v++){
                auto a=g.at(v);
                if(a.x<xl+half||a.x>xh-half||a.y<yl+half||a.y>yh-half)state[v].occ=BLOCK;
                if(!state[v].occ)tiles[a.tile].n++;
            }
        }
        cerr<<"Grid ready t="<<seconds()<<"\n";
    }
    void obstacle(int z,int a,int b,int c,int d){
        if(abs(z)<2||abs(z)>8)return;
        auto r=rule[abs(z)];
        if(z<0){
            int dist=r.cut/2+r.cspace-1;
            layer[-z].rect(a-dist,b-dist,c+dist,d+dist,[&](int v){state[v].vocc=CUT_BLOCK;});
        }else{
            int dist=r.width/2+r.space-1;
            // Include long axis of M2/M3 via enclosure.
            int dx=dist+(z==3?r.width/2:0);
            int dy=dist+(z==2?r.width/2:0);
            layer[z].rect(a-dx,b-dy,c+dx,d+dy,[&](int v){state[v].occ=BLOCK;});
        }
    }
    template<class F>void via_near(int v,F f)const{
        const auto a=nodes[v];int z=a.z;
        f(v);
        if(z==2){if(!a.end1)f(v-1);if(!a.end2)f(v+1);}
        if(z==3){
            int nx=layer[3].nx;
            if(a.y!=layer[3].y.front())f(v-nx);
            if(a.y!=layer[3].y.back())f(v+nx);
        }
        if(z==4||z==5||z==6){
            int d=rule[z].cut+rule[z].cspace-1;
            layer[z].rect(a.x-d,a.y-d,a.x+d,a.y+d,[&](int w){if(w!=v&&nodes[w].up)f(w);});
        }
    }
    void occupy(int v,int k){
        auto a=nodes[v];
        for(int t=v-a.before;t<=v+a.after;t++)state[t].occ+=k;
        state[v].used+=k;
        if(snapshot)return;
        auto &b=tiles[a.tile];
        b.occ+=k;
        int t=(b.occ*100)/max(1,b.n);
        b.cost=min(260,max(0,t-(a.z==2?27:a.z<=4?34:39))*5);
    }
    void cut(int v,int k){
        via_near(v,[&](int w){state[w].vocc+=k;});
    }
};
