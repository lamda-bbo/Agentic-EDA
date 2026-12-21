// Use the extracted endpoint margins to choose data branches for a
// last attempt on the fully occupied grid after removing delay cells.
void condense(int budget){
    if(metal[2].c<=0)return;
    ifstream input("before.time");
    string line,name;
    getline(input,line);
    double length,cap,arrival,slew,setup,hold;
    double floor=setting("POST_CLEAN_SLACK",-.47);
    double early=setting("POST_CLEAN_HOLD",.15);
    // Avoid exposing critical neighbors to new parallel runs.
    vector<bool> sensitive(state.size());
    unordered_set<string> protectedNets, safe;
    while(input>>name>>length>>cap>>arrival>>slew>>setup>>hold){
        if(setup>=floor&&hold>=early&&setup<1e3&&hold<1e3&&slew<=.145)
            safe.insert(name);
        if(setup<floor-.02||hold<early*.75)protectedNets.insert(name);
    }
    vector<int> todo;
    for(int i=0;i<int(nets.size());i++){
        auto &r=nets[i];
        if(r.clk||protectedNets.count(r.name)){
            for(auto v:r.points)sensitive[v]=true;
            continue;
        }
        if(r.pins.size()<2||r.pins.size()>12||r.length>310*u||!r.hp)continue;
        if(r.pins.size()==2&&r.length-r.hp<u/2&&r.vias.size()<=2)continue;
        if(safe.count(r.name))todo.push_back(i);
    }
    // The checkpoint retains segments, not search predecessor lists.
    // Walk the adjacent tracks along each span with the net removed.
    // Compare wire capacitance and total resistance on the same grid.
    struct Quality {double cap=0,resistance=0;long close=0;};
    auto quality=[&](const Route &r){
        Quality q;
        for(auto [z,x,y,a,b]:r.segs){
            const auto &g=layer[z];
            auto begin=g.nearest(x,y),end=g.nearest(a,b);
            if(begin>end)swap(begin,end);
            if((begin-g.start)/g.length!=(end-g.start)/g.length)continue;
            int length=abs(x-a)+abs(y-b);
            q.cap+=min(.18,metal[z].c)*length;
            q.resistance+=metal[z].r*length;
            for(int step:{-g.length,g.length}){
                if(begin+step<g.start||end+step>=g.start+g.nx*g.ny)continue;
                for(int v=begin+step;v<end+step;v++)if(state[v].used&&state[v+1].used){
                    auto n=nodes[v],m=nodes[v+1];
                    int d=m.distance(n.x,n.y);
                    q.cap+=.045*d;
                    if(sensitive[v]&&sensitive[v+1])q.close+=d;
                }
            }
        }
        for(int v:r.vias)q.resistance+=u*metal[nodes[v].z+1].cutBelow;
        return q;
    };
    auto waste=[&](const Route &r){
        return r.length-r.hp+long(r.vias.size())*u;
    };
    stable_sort(todo.begin(),todo.end(),[&](int i,int j){return waste(nets[i])>waste(nets[j]);});
    // Never increase cut count, estimated capacitance or overlap
    // with the protected tracks. Limit each detour to one extra µm.
    long oldLength=total,oldVia=via_count;
    int improved=0,trials=0;
    long long first=expanded;
    double bias=setting("POST_CLEAN_COST",1.55);
    via_cost=int(u*bias);
    mult=setting("POST_CLEAN_ASTAR",1.23);
    proximity=int(256*setting("POST_CLEAN_COUPLE",.24));
    double via=setting("POST_CLEAN_BIAS",.15)*u;
    int steps=setting("POST_CLEAN_STEPS",5600);
    double rc=setting("POST_CLEAN_RC",.15);
    double saved=0;
    for(int pass=0;pass<2;pass++){
        for(int i:todo){
            if(expanded-first>1000000LL*budget)break;
            auto &r=nets[i];
            Route alt;
            alt.name=r.name;alt.hp=r.hp;alt.pins=r.pins;
            stamp(r,-1);
            trials++;
            if(route(alt,steps,pass?int(alt.pins.size())-1:0)){
                long dc=long(r.vias.size())-long(alt.vias.size());
                bool possible=dc>=0&&alt.length<=r.length+u&&!conflict(alt,false);
                stamp(alt,-1);
                if(possible){
                    auto src=quality(r),dst=quality(alt);
                    double gain=src.cap-dst.cap;
                    if(dst.close<=src.close&&gain>=0&&
                       dst.resistance<=1.18*src.resistance+u*.010&&
                       alt.length-r.length<via*dc+rc*gain){
                        r=move(alt);
                        saved+=gain;
                        improved++;
                    }
                }
            }
            stamp(r,1);
        }
    }
    cerr<<"Reduced vias "<<improved<<"/"<<trials<<" expanded "<<expanded-first
        <<" saved "<<double(oldLength-total)/u<<" um "<<oldVia-via_count<<" vias, cap "<<saved/u<<" fF"<<endl;
}
