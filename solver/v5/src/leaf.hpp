// Included in Clock. A direct register arc can often avoid several delay
// stages if its endpoints share the last clock driver. Trade the saved
// uncertainty against the change in estimated clock tree length. Limit
// the fanout, insertion radius and load of the receiving leaf.
void groupRegisters(const vector<int>& leaves,double reward){
    int k=leaves.size();
    if(k<2||reward<=0)return;
    vector<vector<Term>> groups;
    vector<Pt> origin;
    vector<double> budget;
    for(int id:leaves){
        auto &v=d.nets[id].pins;
        groups.emplace_back(v.begin()+1,v.end());
        auto &src=d.cells[v.front().i];
        origin.push_back(src.r);
        budget.push_back(setting("CK_LOAD",13.)*src.m->drive);
    }
    const int n=d.cells.size();
    vector<int> owner(n,-1);
    vector<vector<int>> links(n);
    vector<Term> order;
    vector<double> costs(k);
    int lim=max(4,int(ceil(setting("CLK_FO",26)*setting("FLEX",1.28))));
    double reach=setting("LEAF_REACH",45.);
    auto merit=[&](const vector<Term>& group,int index){
        Pt p=origin[index];
        double cap=load(group,p);
        double radius=0;
        for(auto t:group)radius=max(radius,(d.pos(t)-p).len());
        return cap+1.8*max(0.,cap-budget[index])+.025*radius;
    };
    for(int a=0;a<k;a++){
        costs[a]=merit(groups[a],a);
        for(Term t:groups[a]){
            auto m=d.cells[t.i].m;
            if(m->seq&&!m->block)owner[t.i]=owner[t.i]==-1?a:-2;
        }
    }
    for(auto &g:groups)for(Term t:g){
        auto &c=d.cells[t.i];
        if(owner[t.i]<0)continue;
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];auto &port=c.m->ports[p];
            if(j<0||port.clk||port.out||d.nets[j].clk||d.nets[j].pins.empty())continue;
            int i=d.nets[j].pins.front().i;
            if(i==t.i||owner[i]<0||(c.r-d.cells[i].r).len()>reach)continue;
            links[t.i].push_back(i);
            links[i].push_back(t.i);
        }
        order.push_back(t);
    }
    // Process the shortest inter-group arcs first.
    stable_sort(order.begin(),order.end(),[&](Term x,Term y){
        auto distance=[&](int i){
            double w=1e9;
            for(int v:links[i])if(owner[i]!=owner[v])
                w=min(w,(d.cells[v].r-d.cells[i].r).len());
            return w;
        };
        return distance(x.i)<distance(y.i);
    });
    int merges=0,changed=0;
    double initial=accumulate(costs.begin(),costs.end(),0.);
    for(int pass=0;pass<2;pass++)for(auto t:order){
        int i=t.i,a=owner[i],target=-1;
        auto &g=groups[a];
        if(links[i].empty()||g.size()<=2)continue;
        map<int,int> count;
        for(int v:links[i])count[owner[v]]++;
        double bestGain=0.,left=-1.,right=0.;
        vector<Term> smaller;
        count.try_emplace(a,0);
        for(auto [b,num]:count){
            if(a==b||num<=count[a]||int(groups[b].size())>=lim)continue;
            if(left<0){
                for(auto x:g)if(x.i!=i)smaller.push_back(x);
                left=merit(smaller,a);
            }
            auto &h=groups[b];
            h.push_back(t);
            double packed=merit(h,b);
            h.pop_back();
            double gain=reward*(num-count[a])+costs[a]+costs[b]-left-packed;
            if(gain>bestGain)target=b,bestGain=gain,right=packed;
        }
        if(target<0)continue;
        merges+=count[target]-count[a];
        changed++;
        costs[a]=left;costs[target]=right;
        g=move(smaller);
        groups[target].push_back(t);
        owner[i]=target;
    }
    for(int a=0;a<k;a++){
        auto &pins=d.nets[leaves[a]].pins;
        pins.resize(1);
        pins.insert(pins.end(),groups[a].begin(),groups[a].end());
    }
    if(changed)cerr<<"Joined "<<merges<<" direct arcs by moving "<<changed
        <<" clock pins, load cost delta "<<accumulate(costs.begin(),costs.end(),0.)-initial<<endl;
}
