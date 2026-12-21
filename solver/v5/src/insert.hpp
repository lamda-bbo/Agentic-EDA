// One-row insertion with simultaneous displacement of both neighbors.
// The target and any occupants shoved aside are charged for their
// incident spanning-tree edges, with both endpoints at the new sites.
// Tap and macro boundaries are hard barriers for the shoves.
void insert(int passes){
    struct Edge {int pin;Term mate;double cost;};
    struct Move {int i,x,y,f;};
    auto order=d.logic;
    double drag=setting("IDRAG",.03),span=setting("ISPAN",3.2);
    int maxCells=clamp(int(setting("IPUSH",4)),0,10);
    vector<int> touched(d.cells.size(),-1);
    for(int pass=0;pass<passes;pass++){
        vector<vector<Edge>> adj(d.cells.size());
        for(auto &n:d.nets){
            if(n.pins.size()<2)continue;
            double cost=n.clk?setting("ICLOCK",.65):clamp(n.weight,.7,1.7);
            if(!cost)continue;
            for(auto [s,t]:d.mst(n.pins)){
                auto a=n.pins[s],b=n.pins[t];
                if(a.i==b.i)continue;
                adj[a.i].push_back({a.p,b,cost});adj[b.i].push_back({b.p,a,cost});
            }
        }
        int moves=0,shoves=0;
        shuffle(order.begin(),order.end(),d.rng);
        int dx=lround(span/d.sx),dy=max(1,int(span/d.sy));
        int stride=max(1,int(setting("ISTRIDE",3)));
        for(int i:order){
            if(!movable[i]||adj[i].empty())continue;
            int x=l.x[i],y=l.y[i],width=l.w[i];
            fill_n(&l.occ[y][x],width,-1);
            double best=-.018;
            Move proposal[12],saved[12]={{i,x,y,d.cells[i].flip}};
            int count=1;
            auto score=[&](int n){
                double val=0;
                for(int k=0;k<n;k++){
                    auto &p=proposal[k];
                    auto &cell=d.cells[p.i];
                    auto r=l.coord(p.x,p.y,l.w[p.i]);
                    double a=drag*(r-cell.r).len(),b=a;
                    for(auto &e:adj[p.i]){
                        auto t=e.mate;
                        auto target=d.pos(t);
                        int m=touched[t.i];
                        if(m>=0){
                            auto &z=proposal[m];auto off=d.cells[z.i].m->ports[t.p].offset;
                            if(z.f&1)off.x=-off.x;
                            if(z.f&2)off.y=-off.y;
                            auto u=l.coord(z.x,z.y,l.w[z.i])+off;
                            target=u;
                        }
                        auto q=cell.m->ports[e.pin].offset;
                        if(p.y&1)q.y=-q.y;
                        double diff=e.cost*((r+q-target).len()-(cell.r+cell.offset(e.pin)-target).len());
                        a+=diff;b+=diff+e.cost*(abs(r.x-q.x-target.x)-abs(r.x+q.x-target.x));
                    }
                    val+=min(a,b);p.f=2*(p.y&1)+(b<a);
                    touched[p.i]=k;
                }
                for(int k=0;k<n;k++)touched[proposal[k].i]=-1;
                if(val<best)best=val,count=n,copy_n(proposal,n,saved);
            };
            for(int b=max(0,y-dy);b<=min(l.ny-1,y+dy);b++){
                auto &row=l.occ[b];
                int lo=max(x-dx,0),hi=min(x+dx,l.nx-width);
                for(int a=lo;a<=hi;a++){
                    if(a!=x&&a!=hi&&a!=lo&&(a-x)%stride&&
                       row[a-1]==row[a]&&row[a+width-1]==row[a+width])continue;
                    proposal[0]={i,a,b,0};int n=1;
                    int cut=a+width/2;
                    if(row[cut]>=0){
                        int t=row[cut];
                        if(2*l.x[t]+l.w[t]<=2*a+width)cut=l.x[t]+l.w[t];
                        else cut=l.x[t];
                    }
                    bool feasible=true;
                    for(int dir:{-1,1}){
                        int k=dir<0?cut-1:cut,stop=dir<0?a-1:a+width;
                        while((stop-k)*dir>0){
                            if(k<0||k>=l.nx){feasible=false;break;}
                            int j=row[k];
                            if(j==-1){k+=dir;continue;}
                            if(j<0||n>maxCells||!movable[j]){feasible=false;break;}
                            proposal[n++]={j,dir<0?stop+1-l.w[j]:stop,b,0};
                            k=dir<0?l.x[j]-1:l.x[j]+l.w[j];stop+=dir*l.w[j];
                        }
                        if(!feasible)break;
                    }
                    if(feasible)score(n);
                }
            }
            for(int k=1;k<count;k++){
                int j=saved[k].i;fill_n(&l.occ[l.y[j]][l.x[j]],l.w[j],-1);
            }
            if(best<-.018){moves++;shoves+=count-1;}
            for(int k=0;k<count;k++){
                auto &p=saved[k]; l.assign(p.i,p.x,p.y,p.f);
            }
        }
        cerr<<"Insertion moves "<<moves<<" displaced "<<shoves<<endl;
        d.report("refined");
    }
}
