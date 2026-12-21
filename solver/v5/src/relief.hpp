// Free tracks through an overloaded patch by moving clean through-routes.
// Hard blockage mode keeps a trial from introducing violations. Only
// commit changes that free more contested track length than they consume.
void relieve(const vector<int>&todo){
    int stride=xh/(7*u)+1;
    vector<int> heat(tiles.size()/11);
    vector<char> busy(nets.size());
    for(int i:todo){
        busy[i]=1;
        auto &r=nets[i];
        reserve(r,-100);stamp(r,-1);
        for(int v:r.points)if(state[v].occ){
            int t=nodes[v].tile/11;
            for(int y=-2;y<=2;y++)for(int x=-2;x<=2;x++){
                int k=t+y*stride+x;
                if(k>=0&&k<int(heat.size()))heat[k]+=(3-abs(x))*(3-abs(y));
            }
        }
        stamp(r,1);reserve(r,100);
    }
    auto penalty=[&](int v){return min(1.,heat[nodes[v].tile/11]/35.);};
    auto hot=[&](Route &r){
        double len=0;
        for(auto [v,w]:r.edges){
            auto p=nodes[v],q=nodes[w];
            len+=penalty(v)*(p.distance(q.x,q.y)+u*.6*abs(p.z-q.z));
        }
        return len;
    };
    vector<pair<double,int>> choices;
    for(int i=0;i<int(nets.size());i++){
        auto &r=nets[i];
        if(busy[i]||r.clk||r.hp<12*u||r.pins.size()>8)continue;
        bool touches=false;
        for(auto v:r.points)if(heat[nodes[v].tile/11]){touches=true;break;}
        if(!touches)continue;
        double saved=hot(r);
        if(saved<3*u)continue;
        double pins=0;
        for(auto p:r.pins)pins+=penalty(p.id);
        choices.emplace_back(-saved/(1.+pins+r.hp*.0000025),i);
    }
    sort(choices.begin(),choices.end());
    int tried=0,kept=0,oldpressure=pressure,oldprox=proximity;
    double oldmult=mult;
    pressure=proximity=0;hard=polishing=true;mult=1.64;
    relief.resize(heat.size());
    for(int k=0;k<int(heat.size());k++)relief[k]=int(860*min(1.,heat[k]/35.));
    long len=total;
    for(auto [score,i]:choices){
        if(++tried>setting("RELIEF_TRIALS",450)||expired())break;
        auto &r=nets[i];
        double orig=hot(r);
        stamp(r,-1);
        Route alt;alt.name=r.name;alt.pins=r.pins;alt.hp=r.hp;
        if(route(alt,20000,iter/15%2?0:int(alt.pins.size())-1)){
            bool ok=!conflict(alt,false);
            stamp(alt,-1);
            if(ok&&hot(alt)+.4*max(0L,alt.length-r.length)+.8*u<orig){
                kept++;r=move(alt);
            }
        }
        stamp(r,1);
    }
    mult=oldmult;pressure=oldpressure;proximity=oldprox;
    relief.clear();hard=polishing=false;
    cerr<<"Relief "<<kept<<"/"<<tried<<" length delta "<<double(total-len)/u<<endl;
}
