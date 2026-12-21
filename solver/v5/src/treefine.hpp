// Included by Exchange. Hold a rectilinear tree for one sweep, find a
// weighted median site for each cell and evaluate nearby legal sites.
// With fixed neighbors the incident edge cost is an upper bound on the
// cost of rebuilding the tree after a move. Refresh edges each sweep.
void refineTrees(int passes,bool finalPass=false){
    struct Link {int pin;Term remote;double weight;};
    auto order=d.logic;
    double clk=setting("TREE_CLOCK",1.4),step=setting("TREE_STEP",3.0);
    double movement=setting("TREE_DRAG",.08);
    if(finalPass){step=setting("FINAL_STEP",10.);movement=setting("FINAL_DRAG",.035);}
    for(int pass=0;pass<passes;pass++){
        vector<vector<Link>> adj(d.cells.size());
        for(auto &net:d.nets){
            auto &v=net.pins;
            if(v.size()<2)continue;
            double wt=net.clk?clk:clamp(net.weight,.72,1.85);
            for(auto [a,b]:d.mst(v)){
                auto u=v[a],w=v[b];
                if(u.i==w.i)continue;
                adj[u.i].push_back({u.p,w,wt});
                adj[w.i].push_back({w.p,u,wt});
            }
        }
        shuffle(order.begin(),order.end(),d.rng);
        int moves=0;
        for(int i:order){
            if(!movable[i]||adj[i].empty())continue;
            auto &c=d.cells[i];
            Pt old=c.r,ideal=old;
            for(int axis:{0,1}){
                vector<pair<double,double>> locations;
                double total=0;
                for(auto &e:adj[i]){
                    locations.emplace_back((d.pos(e.remote)-c.offset(e.pin))[axis],e.weight);
                    total+=e.weight;
                }
                sort(locations.begin(),locations.end());
                double sum=0;
                for(auto [v,w]:locations){
                    if(2*sum<=total)ideal[axis]=v;
                    sum+=w;
                }
                ideal[axis]=clamp(ideal[axis],old[axis]-step,old[axis]+step);
            }
            auto cost=[&](Pt r,int flip){
                double value=(old-r).len()*movement;
                for(auto &e:adj[i]){
                    Pt p=c.m->ports[e.pin].offset;
                    if(flip&1)p.x=-p.x;
                    if(flip&2)p.y=-p.y;
                    value+=e.weight*(r+p-d.pos(e.remote)).len();
                }
                return value;
            };
            int tx=l.x[i],ty=l.y[i],mirror=c.flip&1;
            double best=cost(old,c.flip)-.012;
            auto trySite=[&](int a,int b){
                auto r=l.coord(a,b,l.w[i]);
                if((r-old).len()>2*step)return;
                for(int f:{0,1}){
                    double z=cost(r,(b%2)*2+f);
                    if(z<best)best=z,tx=a,ty=b,mirror=f;
                }
            };
            fill_n(&l.occ[ty][tx],l.w[i],-1);
            double radius=step;
            l.candidates(i,old,0,radius,trySite);
            if((ideal-old).len()>.1)l.candidates(i,ideal,0,radius,trySite);
            moves+=tx!=l.x[i]||ty!=l.y[i]||mirror!=(c.flip&1);
            l.assign(i,tx,ty,mirror);
        }
        cerr<<"Tree refinement "<<pass<<" moves "<<moves<<endl;
        d.report("refined");
        if(!moves)break;
    }
}
