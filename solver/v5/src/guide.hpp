#pragma once
// Plan coarse rectilinear paths with separate horizontal and vertical
// capacity. Use a soft cost during maze search, so the track router can
// always leave a guide to reach the nearest actual tree segment.
struct GuideMap {
    struct Pattern {int axis=-1,line=0;};
    struct Branch {int i,k,x,y,a,b;Pattern best;};
    struct Tile {double occ[2]={},cap[2]={};};
    int w,h,pitch;
    vector<Tile> bins;
    vector<vector<Pattern>> guide;
    int steer=0,price=0;
    Pattern current;
    int startA=0,startB=0,endA=0,endB=0;
    template<class Node>void use(int i,int k,const Node &p,const Node &q){
        if(guide.empty()||k<0){current.axis=-1;return;}
        current=guide[i][k];
        startA=p.x;startB=p.y;endA=q.x;endB=q.y;
        if(current.axis==1){swap(startA,startB);swap(endA,endB);}
        if(current.axis>=0){
            // A nearby existing branch can supersede the original target.
            int lo=min(startA,endA),hi=max(startA,endA);
            current.line=clamp(current.line,lo-4*pitch,hi+4*pitch);
        }
    }
    int deviation(int x,int y)const{
        if(current.axis<0)return 0;
        if(current.axis==1)swap(x,y);
        auto segment=[](int x,int a,int b){return abs(x-clamp(x,min(a,b),max(a,b)));};
        int m=current.line;
        int d=min({abs(y-startB)+segment(x,startA,m),abs(x-m)+segment(y,startB,endB),
                   abs(y-endB)+segment(x,m,endA)});
        return min(d,pitch*2);
    }
    // Sum edge prices along a horizontal or vertical segment.
    double segment(int x,int y,int a,int b,int amt){
        if(x==a&&y==b)return 0;
        int dir=(x==a),step=dir?w:1;
        int l=y*w+x,r=b*w+a;
        if(l>r)swap(l,r);
        double val=0;
        for(int z=l;z<=r;z+=step){
            auto &t=bins[z];double factor=z==l||z==r?.5:1.;
            if(amt)t.occ[dir]+=amt*factor;
            else{
                double u=(t.occ[dir]+.5)/t.cap[dir];
                double delta=max(0.,u-.49);
                val+=factor*(1.+price*.01*delta*delta);
            }
        }
        return val;
    }
    double path(Branch &e,Pattern p,int amt=0){
        auto [i,k,x,y,a,b,v]=e;
        int m=p.line;
        if(!p.axis)return segment(x,y,m,y,amt)+segment(m,y,m,b,amt)+segment(m,b,a,b,amt);
        return segment(x,y,x,m,amt)+segment(x,m,a,m,amt)+segment(a,m,a,b,amt);
    }
    template<class Grid,class Routes>void plan(const Grid &g,const Routes&nets){
        steer=int(setting("GUIDE",0)*256);
        if(!steer)return;
        price=setting("GUIDE_PRICE",1800);
        pitch=14*g.u;w=g.xh/pitch+1;h=g.yh/pitch+1;
        bins.resize(w*h);
        int stride=g.xh/(7*g.u)+1;
        for(int k=0;k<int(g.tiles.size());k++){
            int z=k%11;
            if(z<2)continue;
            int x=(k/11%stride)/2,y=(k/11/stride)/2;
            auto &plane=g.layer[z];
            double dx=double(g.xh)/plane.nx,dy=double(g.yh)/plane.ny;
            bins[y*w+x].cap[(z&1)?0:1]+=g.tiles[k].n*((z&1)?dx:dy)/pitch;
        }
        for(auto &t:bins)for(int k:{0,1})t.cap[k]=max(12.,t.cap[k]*setting("RESOURCES",.78));
        assign(nets);
    }
    template<class Routes>void assign(const Routes&nets){
        guide.resize(nets.size());
        vector<Branch> tasks;
        for(int i=0;i<int(nets.size());i++){
            auto &r=nets[i];
            int n=r.pins.size();
            if(n<2)continue;
            guide[i].resize(n);
            for(auto t:r.pins){
                auto &b=bins[t.x/pitch+t.y/pitch*w];
                b.occ[0]+=.09;b.occ[1]+=.08;
            }
            vector<int> dist(n,INT_MAX),par(n);
            int p=0;
            for(int k=1;k<n;k++){
                dist[p]=-1;
                int v=-1;
                for(int j=1;j<n;j++)if(dist[j]>=0){
                    auto a=r.pins[j],b=r.pins[p];
                    int d=abs(a.x-b.x)+abs(a.y-b.y);
                    if(d<dist[j])dist[j]=d,par[j]=p;
                    if(v<0||dist[j]<dist[v])v=j;
                }
                auto a=r.pins[v],b=r.pins[par[v]];p=v;
                int x=a.x/pitch,y=a.y/pitch,q=b.x/pitch,z=b.y/pitch;
                if(q==x&&y==z)continue;
                tasks.push_back({i,v,x,y,q,z,{}});
            }
        }
        stable_sort(tasks.begin(),tasks.end(),[](auto &a,auto &b){
            return abs(a.x-a.a)+abs(a.y-a.b)<abs(b.x-b.a)+abs(b.y-b.b);
        });
        mt19937 rng(489);
        int detour=setting("DETOUR",3);
        for(int pass=0;pass<setting("GUIDE_PASSES",4);pass++){
            if(pass)shuffle(tasks.begin(),tasks.end(),rng);
            for(auto &e:tasks){
                if(pass)path(e,e.best,-1);
                double score=1e20;
                int span=abs(e.x-e.a)+abs(e.y-e.b);
                for(int k:{0,1}){
                    int x=k?e.y:e.x,a=k?e.b:e.a;
                    int extra=pass&&span>=5?detour:0;
                    for(int m=max(0,min(x,a)-extra);m<=min((k?h:w)-1,max(x,a)+extra);m++){
                        Pattern p{k,m};
                        double v=path(e,p)+(m==x||m==a?0.:.21);
                        if(v<score){score=v;e.best=p;}
                    }
                }
                path(e,e.best,1);
            }
        }
        vector<double> loads;
        for(auto &b:bins)loads.push_back(max(b.occ[0]/b.cap[0],b.occ[1]/b.cap[1]));
        sort(loads.rbegin(),loads.rend());
        cerr<<"Guide "<<tasks.size()<<" edges demand "<<loads[0]<<" p99 "<<loads[loads.size()/100]<<endl;
        for(auto &e:tasks){
            if(abs(e.x-e.a)+abs(e.y-e.b)<4)continue;
            Pattern p=e.best;
            p.line=p.line*pitch+pitch/2;
            auto &pins=nets[e.i].pins;
            int x=p.axis?pins[e.k].y:pins[e.k].x;
            if(x/pitch==e.best.line)p.line=x;
            guide[e.i][e.k]=p;
        }
    }
};
