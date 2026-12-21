// Included by Router. Only the last hard-blockage passes are speculative.
// Workers see one immutable batch snapshot, with private occupancy
// changes. Commit in the original order. Recompute every search that
// an earlier accepted replacement might have changed, including cases
// in which the private workspace could not hold the entire proposal.
struct Proposal {
    int id=0,root=0;
    double coupling=0;
    bool complete=false,overflow=false;
    Route alt;
    vector<int> reads;
};
vector<unique_ptr<Router>> workers;
vector<int> *searchLog=nullptr;
// Timestamped bit sets avoid clearing the whole grid on every batch.
struct Changes {
    uint32_t stamp=0,mask=0;
    void set(int v,uint32_t epoch){
        if(stamp!=epoch){stamp=epoch;mask=0;}
        mask|=1u<<(v&31);
    }
    bool test(int v,uint32_t epoch)const{
        return stamp==epoch&&(mask&(1u<<(v&31)));
    }
};
vector<Changes> changed;
unsigned batchId=0;
bool shared=false;

void prepareWorkers(){
    size_t bytes=state.size()*sizeof(State);
    // Limit all grid copies together. Leave room for cell, routing,
    // placement and process data in the 16 GiB container.
    int jobs=clamp(int(setting("ROUTE_JOBS",4)),1,4);
    if(nets.size()<1500)jobs=1;
    shared=jobs>1&&setting("SHARED_SEARCH",bytes*jobs>(6ULL<<30));
    if(!shared)while(jobs>1&&bytes*jobs>(6ULL<<30))jobs--;
    size_t scratch=clamp(int(setting("SCRATCH_MB",48)),4,192)*(1ULL<<20);
    if(shared)while(jobs>1&&bytes+jobs*(scratch+state.size()/4)>(11ULL<<30))jobs--;
    if(jobs==1)shared=false;
    for(int i=shared?0:1;i<jobs;i++){
        auto p=make_unique<Router>();
        p->copyGeometry(*this);
        if(shared)p->state.view=make_unique<Overlay>(state.dense,scratch);
        else p->state.dense=state.dense;
        p->hard=p->polishing=true;
        p->pressure=0;
        workers.push_back(move(p));
    }
    if(!workers.empty())changed.resize((state.size()+31)/32);
    if(shared)cerr<<"Shared cleanup "<<workers.size()<<" searches, state and scratch "
        <<(bytes+workers.size()*(scratch+state.size()/4))/1000000<<" MB"<<endl;
    else cerr<<"Cleanup grids "<<workers.size()+1<<" total state "
        <<bytes*(workers.size()+1)/1000000<<" MB"<<endl;
}
// Search only reads existing occupancy, via clearances and adjacent-track
// usage. Invert those lookups, marking every expansion that might differ.
// Recheck merit and full legality against current routes on the master.
void invalidate(const Route &r){
    auto mark=[&](int v){if(v>0&&v<int(state.size()))changed[v>>5].set(v,batchId);};
    for(int v:r.points){
        auto a=nodes[v];
        for(int w=v-a.before;w<=v+a.after;w++){
            auto b=nodes[w];
            mark(w-1);mark(w+1);mark(b.up);mark(b.dn);
        }
        int stride=layer[a.z].length;
        for(int w:{v-stride,v+stride}){mark(w-1);mark(w+1);}
    }
    for(int v:r.vias)via_near(v,[&](int w){mark(w);mark(nodes[w].up);});
}
void propose(Proposal &p,const Route &r,int quota,bool record){
    proximity=int(256*p.coupling);
    stamp(r,-1);
    auto &alt=p.alt;
    alt.name=r.name;alt.hp=r.hp;alt.pins=r.pins;
    searchLog=record?&p.reads:nullptr;
    p.complete=route(alt,quota,p.root);
    searchLog=nullptr;
    if(p.complete)stamp(alt,-1);
    stamp(r,1);
}
void improveBatch(const vector<int>& queue,int quota,int pass,bool protect,
                  double base,double slope,double cost){
    auto begin=chrono::steady_clock::now();
    int trials=0,success=0,accepted=0,stale=0,overflow=0;
    long original=total,cuts=via_count;
    for(auto &p:workers){
        p->via_cost=via_cost;p->mult=mult;p->expanded=0;
    }
    int size=workers.empty()?1:clamp(int(setting("ROUTE_BATCH",protect?20:36)),4,256);
    for(int off=0;off<int(queue.size())&&!expired();off+=size){
        ++batchId;
        int n=min(size,int(queue.size())-off);
        vector<Proposal> batch(n);
        for(int k=0;k<n;k++){
            auto &p=batch[k];
            int i=p.id=queue[off+k];
            p.root=pass%2?int(nets[i].pins.size())-1:0;
            if(!protect&&pass>1&&setting("ROOTS",0)&&nets[i].pins.size()>2){
                // Start some constructions close to the middle of the net.
                // With a new root, Prim can share different branches.
                auto &v=nets[i].pins;
                if(pass%2==0){
                    long long sx=0,sy=0;
                    for(auto t:v){sx+=t.x;sy+=t.y;}
                    int best=INT_MAX;
                    for(int j=0;j<int(v.size());j++){
                        int d=abs(v[j].x-int(sx/v.size()))+abs(v[j].y-int(sy/v.size()));
                        if(d<best)p.root=j,best=d;
                    }
                }else p.root=1+(unsigned(i)*2654435761U+pass)%(v.size()-2);
            }
            p.coupling=base;
            if(protect)p.coupling+=slope*priority[i];
            else if(slope>0)p.coupling=clamp(base+slope*(switching[i]-.20),.06,.48);
        }
        atomic<int> task{0};
        auto compute=[&](Router &grid){
            for(;;){
                int k=task.fetch_add(1,memory_order_relaxed);
                if(k>=n)break;
                auto &p=batch[k];
                if(shared)grid.state.view->restart();
                try{grid.propose(p,nets[p.id],quota,n>1);}
                catch(const Overlay::Full&){
                    // No write has reached the master. Retry serially.
                    p.overflow=true;
                    grid.heap.clear();grid.seen.clear();grid.searchLog=nullptr;
                }
            }
        };
        vector<thread> threads;
        for(size_t i=shared?1:0;i<workers.size();i++)threads.emplace_back(compute,ref(*workers[i]));
        compute(shared?*workers.front():*this);
        for(auto &t:threads)t.join();

        for(auto &p:batch){
            auto &r=nets[p.id];
            overflow+=p.overflow;
            if(p.overflow||any_of(p.reads.begin(),p.reads.end(),[&](int v){return changed[v>>5].test(v,batchId);})){
                stale++;propose(p,r,quota,false);
            }
            trials++;
            if(!p.complete)continue;
            success++;
            auto &alt=p.alt;
            if(protect&&alt.length>1.025*r.length+u)continue;
            stamp(r,-1);
            if(merit(alt,p.coupling,cost)<merit(r,p.coupling,cost)){
                stamp(alt,1);
                bool legal=!conflict(alt,false);
                stamp(alt,-1);
                if(legal){
                    if(!workers.empty()){
                        invalidate(r);invalidate(alt);
                        if(!shared)for(auto &w:workers){w->stamp(r,-1);w->stamp(alt,1);}
                    }
                    r=move(alt);accepted++;
                }
            }
            stamp(r,1);
        }
    }
    for(auto &w:workers)expanded+=w->expanded;
    cerr<<(protect?"Protect ":"Polish ")<<pass<<" t="<<seconds()
        <<" tried "<<trials<<" failed "<<trials-success<<" improved "<<accepted
        <<" wall="<<chrono::duration<double>(chrono::steady_clock::now()-begin).count()
        <<" repeats="<<stale<<" overflow="<<overflow<<" expanded="<<expanded<<" saved "<<double(original-total)/u
        <<" um "<<cuts-via_count<<" vias, wl="<<total/u<<" via="<<via_count<<endl;
}
