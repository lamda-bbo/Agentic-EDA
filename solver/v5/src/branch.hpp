// Included by Trees. Grow a rooted rectilinear tree, interpolating
// between Prim and Dijkstra to control path stretch. Cut subtrees in
// postorder, keeping only a repeater input on their parent tree.
bool branchTree(int j,int degree){
    auto v=d.nets[j].pins;
    int n=v.size();
    if(n<setting("BR_MIN",18)||n>setting("BR_MAX",3500))return false;
    int cap=degree?degree:setting("SIGNAL_FO",45);
    if(n<=cap+1)return false;
    double stretch=setting("STRETCH",.10);
    if(!degree)stretch*=.5;
    vector<double> dist(n,1e30),travel(n),wire(n),load(n);
    vector<int> prev(n),order{0};
    vector<Pt> xy(n);
    vector<vector<Term>> sinks(n);
    for(int i=0;i<n;i++){
        xy[i]=d.pos(v[i]);
        if(i){load[i]=d.port(v[i]).cap;sinks[i].push_back(v[i]);}
    }
    for(int i=0;i<n-1;i++){
        int a=order[i];dist[a]=-1;
        int sel=-1;
        for(int b=1;b<n;b++)if(dist[b]>=0){
            double score=(xy[a]-xy[b]).len()+stretch*travel[a];
            if(score<dist[b])prev[b]=a,dist[b]=score;
            if(sel<0||dist[b]<dist[sel])sel=b;
        }
        travel[sel]=travel[prev[sel]]+(xy[sel]-xy[prev[sel]]).len();
        order.push_back(sel);
    }
    vector<int> depth(n);
    vector<Term> trunks;
    int levels=setting("BR_DEPTH",2);
    if(int limit=setting("BR_TALL",0)){
        if(n>=limit)levels=min(levels,int(setting("BR_ROOT",2)));
        if(d.cells[v[0].i].io)levels=1;
    }
    double budget=degree?setting("BR_CAP",68):setting("BR_LIGHT",103);
    double threshold=setting("BR_FILL",.72);
    for(int k=n-1;k>=1;k--){
        int i=order[k],a=prev[i];
        auto &u=sinks[i];
        double length=(xy[i]-xy[a]).len(),cost=load[i]+.165*wire[i];
        if(u.size()>1&&(int(u.size())>=threshold*cap||cost>threshold*budget||
            (cost>.38*budget&&length>155))){
            double displacement=min(.25*length,setting("BR_MOVE",6));
            Pt loc=xy[i]+(xy[a]-xy[i])*(displacement/max(.1,length));
            int drive=degree?(cost>45?8:4):(cost>60?4:2);
            auto t=buffer(move(u),drive,loc,false);
            if(depth[i]+1>=levels){
                trunks.push_back(t);
                continue;
            }
            depth[a]=max(depth[a],depth[i]+1);
            sinks[a].push_back(t);
            wire[a]+=length-displacement;
            load[a]+=d.cells[t.i].m->ports[0].cap;
        }else{
            depth[a]=max(depth[a],depth[i]);
            sinks[a].insert(sinks[a].end(),u.begin(),u.end());
            wire[a]+=length+wire[i];load[a]+=load[i];
        }
    }
    if(!trunks.empty()){
        trunks.insert(trunks.end(),sinks[0].begin(),sinks[0].end());
        int fan=setting("BR_FAN",12);
        while((int)trunks.size()>fan){
            vector<Term> nextTier;
            for(auto &group:split(trunks,(trunks.size()+fan-1)/fan)){
                Box b;for(auto t:group)b.add(d.pos(t));
                Pt p=median(group)*.66+b.clip(xy[0])*.34;
                nextTier.push_back(buffer(group,8,p));
            }
            trunks=move(nextTier);
        }
        sinks[0]=move(trunks);
        load[0]=40;
    }
    auto &out=d.nets[j].pins;
    out.resize(1);out.insert(out.end(),sinks[0].begin(),sinks[0].end());
    int i=out.front().i;
    auto &c=d.cells[i];
    if(!c.io&&!c.m->block&&!c.m->seq&&load[0]+.16*wire[0]>20&&c.m->drive<4){
        auto *m=size(i,4);
        if(c.m==m&&m->drive<2)m=size(i,2);
        change(i,m);
    }
    return true;
}
