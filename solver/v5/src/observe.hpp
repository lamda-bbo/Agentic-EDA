// Included by Shuffle. A decoder internal to a permutation network
// can remain idle when all of the network's results are masked.
struct RowSet { vector<int> outputs,products; };
vector<RowSet> fresh;
void observe(){
    if(fresh.empty())return;
    using Mask=set<pair<int,int>>;
    vector<int> driver(d.cells.size(),-1);
    for(int j=0;j<int(d.nets.size());j++)if(!args(j).empty())driver[d.nets[j].pins[0].i]=j;
    map<Mask,vector<int>> groups;
    set<int> internals;
    for(auto &rows:fresh){
        Mask active;
        bool ok=true;
        for(int j:rows.products)internals.insert(j);
        for(int j:rows.outputs){
            if(fo(j)<=0){ok=false;break;}
            auto &pins=d.nets[j].pins;
            for(int r=1;r<int(pins.size());r++){
                auto [i,p]=pins[r];
                int k=driver[i];
                if(k<0){ok=false;break;}
                auto v=args(k);
                auto &indices=inputs[d.cells[i].m];
                int q=find(indices.begin(),indices.end(),p)-indices.begin();
                if(q>=int(v.size())){ok=false;break;}
                int best=24,x=-1,on=0;
                for(int h=0;h<int(v.size());h++){
                    if(q==h||fo(v[h])<best)continue;
                    int mask=0;
                    for(int b=0;b<(1<<v.size());b++)if(bit(tt(k),b)!=bit(tt(k),b^(1<<q)))
                        mask|=1<<((b>>h)&1);
                    if(mask==1||mask==2)x=v[h],on=mask-1,best=fo(v[h]);
                }
                if(x<0){ok=false;break;}
                if(active.count({x,1-on})){ok=false;break;}
                active.emplace(x,on);
            }
            if(!ok)break;
        }
        // An intervening logic rewrite could have exposed one of the
        // shared products elsewhere. Require every path out of the
        // product cone to cross one of the screened outputs.
        set<int> inside(rows.outputs.begin(),rows.outputs.end());
        vector<int> work=rows.products;
        while(ok&&!work.empty()){
            int j=work.back();work.pop_back();
            if(!inside.insert(j).second)continue;
            auto &pins=d.nets[j].pins;
            for(size_t i=1;i<pins.size();i++){
                int k=driver[pins[i].i];
                if(k<0){ok=false;break;}
                work.push_back(k);
            }
        }
        if(ok&&!active.empty()&&active.size()<=4)groups[active].insert(groups[active].end(),rows.products.begin(),rows.products.end());
    }
    // The source of an enable must be independent of all adjusted nodes,
    // including other banks using this same optimization.
    set<int> seen;
    function<bool(int)> safe=[&](int j){
        if(j<0)return false;
        if(!seen.insert(j).second)return true;
        if(internals.count(j))return false;
        auto &src=d.cells[d.nets[j].pins.front().i];
        if(src.io||src.m->seq)return true;
        auto v=args(j);
        if(v.empty())return false;
        for(int z:v)if(!safe(z))return false;
        return true;
    };
    double before=d.area();
    int changed=0;
    for(auto &[mask,products]:groups){
        if(products.size()<48)continue;
        vector<int> v;
        bool ok=true;
        int disabled=0;
        for(auto [x,on]:mask){
            seen.clear();
            if(!safe(x)){ok=false;break;}
            if(!on)disabled|=1<<v.size();
            v.push_back(x);
        }
        if(!ok)continue;
        int en=gate(full(v.size())^(Word(1)<<disabled),v);
        if(en<0)continue;
        map<int,int> gated;
        for(int j:products){
            auto pins=args(j);
            if(pins.size()!=4||tt(j)!=0x0777)continue;
            for(int i:{1,3}){
                int x=pins[i];
                if(!gated.count(x))gated[x]=gate(8,{x,en});
                pins[i]=gated[x];
            }
            emit(lookup.at({4,0x0777}),pins,j);
            changed++;
        }
        cerr<<"Observation mask "<<v.size()<<" terms "<<products.size()<<" controls "<<gated.size()<<endl;
    }
    prune();cerr<<"Isolated permutation products "<<changed<<" area change "<<d.area()-before<<endl;
}
