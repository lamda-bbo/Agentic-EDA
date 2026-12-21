    // Cut only disputed parts of a tree, keep the clean forest, and reconnect
    // its terminal-bearing components with multi-source maze searches.
    int lower(int a,int b)const{return nodes[a].z<nodes[b].z?a:b;}
    void rebuild(Route &r){
        // Prune unneeded leaf stubs, compress maximal straight runs.
        int m=r.points.size();
        struct Adj {int nbr[6],n=0;bool pin=false;};
        vector<Adj>a(m);
        for(int i=0;i<m;i++)state[r.points[i]].from=i;
        for(auto p:r.pins)a[state[p.id].from].pin=true;
        for(auto [v,w]:r.edges){
            int i=state[v].from,j=state[w].from;
            a[i].nbr[a[i].n++]=j;a[j].nbr[a[j].n++]=i;
        }
        for(int k=0;k<m;k++){
            int i=k;
            while(!a[i].pin&&a[i].n==1){
                int j=a[i].nbr[0];a[i].n=0;
                for(int u=0;u<a[j].n;u++)if(a[j].nbr[u]==i){
                    a[j].nbr[u]=a[j].nbr[--a[j].n];break;
                }
                i=j;
            }
        }
        vector<int> verts;
        r.edges.clear();r.vias.clear();r.segs.clear();r.length=0;
        for(auto p:r.pins)if(p.z>1){
            auto b=nodes[p.id];r.segs.push_back({int(p.z),p.x,p.y,b.x,b.y});r.length+=b.distance(p.x,p.y);
        }
        vector<bool> along(m);
        for(int i=0;i<m;i++)if(a[i].n||a[i].pin){
            int v=r.points[i];verts.push_back(v);
            for(int k=0;k<a[i].n;k++){
                int j=a[i].nbr[k];if(j<=i)continue;
                int w=r.points[j];r.edges.emplace_back(v,w);
                if(nodes[v].z!=nodes[w].z)r.vias.push_back(lower(v,w));
                else along[state[min(v,w)].from]=true;
            }
        }
        for(int v:verts){
            auto p=nodes[v];
            if(!along[state[v].from])continue;
            if(!p.end1&&state[v-1].tree&&along[state[v-1].from]&&a[state[v-1].from].n)continue;
            int w=v;
            while(along[state[w].from])w++;
            auto b=nodes[w];
            r.segs.push_back({int(p.z),p.x,p.y,b.x,b.y});r.length+=p.distance(b.x,b.y);
        }
        r.points=move(verts);
    }
    bool repair(Route &r){
        reserve(r,-100);
        int m=r.points.size();
        vector<int> uf(m);
        for(int i=0;i<m;i++){uf[i]=i;state[r.points[i]].from=i;}
        auto find=[&](int i){while(uf[i]!=i){uf[i]=uf[uf[i]];i=uf[i];}return i;};
        using Edge=pair<int,int>;
        vector<Edge> good;
        int clearance=(iter%4==0?8:iter%3==0?3:0);
        if(crowded&&iter%4==1)clearance=int(setting("WINDOW",35));
        vector<char> bad(m);
        for(int v:r.points)if(state[v].occ){
            bad[state[v].from]=1;
            if(clearance)for(int u:{-1,1}){
                int w=v;
                for(int t=0;t<clearance;t++){
                    if(u<0?nodes[w].end1:nodes[w].end2)break;
                    w+=u;
                    int q=state[w].from;
                    if(q<0||q>=m||r.points[q]!=w)break;
                    bad[q]=1;
                }
            }
        }
        for(auto [v,w]:r.edges){
            int i=state[v].from,j=state[w].from;
            if(bad[i]||bad[j])continue;
            if(nodes[v].z!=nodes[w].z){
                int q=lower(v,w);
                if(state[q].vocc||std::find(r.forbiddenCuts.begin(),r.forbiddenCuts.end(),q)!=r.forbiddenCuts.end())continue;
            }
            uf[find(i)]=find(j);good.emplace_back(v,w);
        }
        struct Piece {vector<int> verts;vector<Edge> edges;bool joined=false;};
        vector<int> group(m,-1);
        vector<Piece> pieces;
        for(auto p:r.pins){
            int k=find(state[p.id].from);
            if(group[k]<0){group[k]=pieces.size();pieces.emplace_back();}
        }
        for(int v:r.points){
            int k=group[find(state[v].from)];
            if(k>=0)pieces[k].verts.push_back(v);
        }
        for(auto e:good){
            int k=group[find(state[e.first].from)];
            if(k>=0)pieces[k].edges.push_back(e);
        }
        Route out;
        out.pins=r.pins;
        auto join=[&](Piece &part){
            part.joined=true;
            for(int v:part.verts)addpoint(out,v);
            for(auto [v,w]:part.edges){
                out.edges.emplace_back(v,w);
                if(nodes[v].z!=nodes[w].z){
                    int cut=lower(v,w);out.vias.push_back(cut);tree_via(cut,true);
                }
            }
        };
        for(int z=2;z<=10;z++)effective[z]=256;
        // Block other floating components while connecting a selected pair.
        for(auto &part:pieces)for(int v:part.verts)state[v].occ+=BLOCK;
        auto unlock=[&](Piece &part){for(int v:part.verts)state[v].occ-=BLOCK;};
        Piece &root=pieces[iter%pieces.size()];unlock(root);join(root);
        bool ok=true;
        for(int k=1;k<(int)pieces.size();k++){
            int best=INT_MAX,src=0,dest=0,sel=-1;
            int jump=max(1,int(out.points.size()/350));
            for(int i=0;i<(int)pieces.size();i++)if(!pieces[i].joined){
                auto &vv=pieces[i].verts;
                int step=max(1,int(vv.size()/300));
                for(int u=0;u<(int)vv.size();u+=step){
                    int v=vv[u];auto a=nodes[v];
                    for(int j=0;j<(int)out.points.size();j+=jump){
                        int w=out.points[j];auto b=nodes[w];
                        int l=a.distance(b.x,b.y)+via_cost*abs(a.z-b.z)/2;
                        if(l<best){best=l;src=v;dest=w;sel=i;}
                    }
                }
            }
            auto &part=pieces[sel];unlock(part);
            for(auto [v,w]:part.edges)if(nodes[v].z!=nodes[w].z)tree_via(lower(v,w),true);
            int budget=repairBudget?repairBudget:20000+min(iter,10)*2000;
            int result=search(src,dest,crowded?setting("REPAIR_WEIGHT",1.97):(iter%3?1.62:2.1),budget,0,&part.verts);
            if(!result){
                for(auto [v,w]:part.edges)if(nodes[v].z!=nodes[w].z)tree_via(lower(v,w),false);
                retries++;ok=false;
                for(auto &b:pieces)if(!b.joined&& &b!=&part)unlock(b);
                break;
            }
            join(part);
            trace(out,result);
        }
        for(int v:out.vias)tree_via(v,false);
        if(ok){
            auto verts=out.points;
            rebuild(out);
            for(int v:verts)state[v].tree=false;
            out.name=r.name;out.clk=r.clk;out.hp=r.hp;
            r=move(out);
            stamp(r,1);
        }else for(int v:out.points)state[v].tree=false;
        reserve(r,100);
        return ok;
    }
