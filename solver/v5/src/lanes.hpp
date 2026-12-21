// Replicated memories bordering a shared channel. Fit either one or
// two columns per side. Reserve the front of the inner column for cells.
bool lanes(){
    map<string,vector<int>> groups;
    for(int k=0;k<int(blocks.size());k++)groups[blocks[k]->m->name].push_back(k);
    vector<int> family;double most=0;
    for(auto &[key,v]:groups){
        double a=v.size()*blocks[v.front()]->m->area();
        if(a>most)most=a,family=v;
    }
    if(family.size()<6)return false;
    auto m=blocks[family.front()]->m;
    int depth=clamp(int(setting("LANES",2)),1,2);
    int per=int(family.size())/2;
    int rows=(per+depth-1)/depth;
    double w=m->w,h=m->h;
    double pitch=h+2*gap+.5+setting("EXTRA_Y",0);
    double sep=max(gap*2+.4,setting("BAND",.18)*h);
    double wide=depth*w+(depth-1)*sep;
    double tall=rows*pitch;
    double margin=wide+channel/2+gap+.4;
    if(d.core.w()<margin*2||tall>d.core.h())return false;
    double x=clamp(cx,d.core.xl+margin,d.core.xh-margin);
    double y=clamp(cy,d.core.yl+tall/2,d.core.yh-tall/2);
    // When available, hierarchy ties a peripheral memory to a
    // replicated family. Common top-level components cancel out.
    bool hierarchy=setting("HIER",0);
    auto affinity=[&](int i,int j){
        auto &a=blocks[i]->name,&b=blocks[j]->name;
        int k=0,score=0;
        for(;k<int(min(a.size(),b.size()))&&a[k]==b[k];k++)
            if(a[k]=='.'||a[k]=='/')score++;
        return score;
    };
    if(hierarchy){
        stable_sort(family.begin(),family.end(),[&](int i,int j){return blocks[i]->name<blocks[j]->name;});
        if(family.size()%2){
            vector<pair<int,int>> rank;
            for(int k:family){
                int score=0;for(int i:family)if(i!=k)score+=affinity(i,k);
                rank.emplace_back(score,k);
            }
            int v=min_element(rank.begin(),rank.end())->second;
            family.erase(find(family.begin(),family.end(),v));family.push_back(v);
        }
    }
    Pt io;
    for(int i:d.ios)io+=d.cells[i].r;
    io=d.ios.empty()?d.core.center():io*(1./d.ios.size());
    int vert=io.y<d.core.center().y?1:-1;
    FreeSpace space;
    space.available.push_back(d.core);
    vector<Pose> plan(blocks.size());
    set<int> left;
    for(int i=0;i<int(blocks.size());i++)left.insert(i);
    for(int side:{0,1}){
        double sign=side?1:-1;
        for(int index=0;index<per;index++){
            int k=family[index+side*per];
            int row=index%rows,col=index/rows;
            double xx=x+sign*(channel/2+w/2+col*(w+sep));
            double yy=y-tall/2+pitch*(row+.5);
            plan[k]={{xx,yy},(1-side)^(col==0&&depth==2&&setting("OUTER",0))};
            left.erase(k);
        }
    }
    double extra=setting("HEAD",0)*d.core.h();
    space.take({x-margin,max(d.core.yl,y-tall/2-extra),x+margin,min(d.core.yh,y+tall/2+extra)});
    vector<int> rest(left.begin(),left.end());
    stable_sort(rest.begin(),rest.end(),[&](int i,int j){return blocks[i]->m->area()>blocks[j]->m->area();});
    for(int i:rest){
        auto &m=*blocks[i]->m;
        Pt half={m.w/2+gap+.1,m.h/2+gap+.1};
        double score=1e30; Pt pos;
        int side=0;
        if(hierarchy)for(int k=0;k<per;k++)side+=affinity(i,family[k+per])-affinity(i,family[k]);
        // Memories with no preferred side often belong to a third group.
        // Offer a compact pair of sites beyond the end of the array.
        // Keep a routing gap between these blocks and nearby logic.
        bool cluster=hierarchy&&!side&&setting("ANNEX",0)>0;
        if(cluster){
            double spaceX=setting("ANNEX_GAP",.012)*d.core.w();
            half.x+=spaceX;half.y+=spaceX;
        }
        for(auto b:space.available){
            Box q=b.pad(-half.x,-half.y);
            if(q.xl>q.xh||q.yl>q.yh)continue;
            for(int s:{-1,1}){
                Pt target{x+s*(channel/2+m.w/2),targets[i].y};
                if(hierarchy){
                    if(side)target.y=y+vert*tall/2;
                    else{
                        target.x=x+s*(channel/2+m.w/2+setting("DETACH",.04)*d.core.w());
                        target.y=y-vert*tall/2;
                        if(cluster){
                            target.x=x+s*setting("ANNEX",.11)*d.core.w();
                            target.y=d.core.center().y+vert*d.core.h()*setting("ANNEX_Y",.37);
                        }
                    }
                }
                Pt z=q.clip(target);
                double cost=(target-z).len()+.22*(targets[i]-z).len()-setting("TOP",.2)*(z.y-y);
                if(hierarchy){
                    cost=(target-z).len()+.10*(targets[i]-z).len();
                    if(side&&side*s<0)cost+=d.core.w();
                    if(!side)cost+=(cluster?.12:.48)*(io-z).len();
                    if(side)cost+=.55*abs(target.x-z.x);
                }
                if(cost<score)pos=z,score=cost;
            }
        }
        if(score>1e20)return false;
        plan[i]={pos,int(pos.x<x)};
        space.take(Box{pos.x,pos.y,pos.x,pos.y}.pad(half.x,half.y));
    }
    best=move(plan);
    cerr<<"Memory columns depth "<<depth<<" center "<<x<<","<<y<<" lane "<<channel<<" gap "<<sep<<"\n";
    return true;
}
