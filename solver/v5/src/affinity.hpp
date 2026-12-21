// Included by Floorplan. Exchange equal-size memories when their data
// cones overlap. Assign a strong attraction for a common gate in the first
// stage and weaker attraction for shared logic at increasing depth.
void affinity(){
    int n=blocks.size();
    if(n<2||n>160)return;
    vector<vector<double>> attraction(n,vector<double>(n));
    vector<vector<pair<int,double>>> hits(d.cells.size());
    for(int k=0;k<n;k++){
        vector<int> distance(d.cells.size(),9);
        vector<int> q{d.macros[k]};distance[q[0]]=0;
        for(int h=0;h<int(q.size());h++){
            int i=q[h];
            auto &c=d.cells[i];
            for(int a:c.nets)if(a>=0&&d.nets[a].pins.size()<=10&&!d.nets[a].clk){
                for(auto pin:d.nets[a].pins){
                    int m=pin.i;
                    auto &v=d.cells[m];
                    if(v.io||v.m->block||distance[m]!=9)continue;
                    int dep=distance[m]=distance[i]+1;
                    double wt=pow(setting("FALLOFF",.29),dep-1);
                    hits[m].emplace_back(k,wt);
                    if(dep<3&&!v.m->seq)q.push_back(m);
                }
            }
        }
    }
    for(auto &v:hits)if(v.size()>=2&&v.size()<=8){
        for(auto [a,u]:v)for(auto [b,w]:v)if(a!=b)
            attraction[a][b]+=sqrt(u*w)/(v.size()-1);
    }
    vector<Pt> face;
    for(int i=0;i<n;i++)
        face.push_back(best[i].r+Pt{(best[i].f&1?1.:-1.)*blocks[i]->m->w/2,0});
    vector<int> perm(n);
    iota(perm.begin(),perm.end(),0);
    double anchor=setting("HIER",0)?setting("M_ANCHOR",2.):0.;
    auto score=[&](){
        double s=0;
        for(int j=0;j<n;j++){
            Pt a=face[perm[j]];
            s+=weight[j]*((a-targets[j]).len()+anchor*(a-face[j]).len());
            for(int k=0;k<j;k++)s+=attraction[j][k]*(a-face[perm[k]]).len();
        }
        return s;
    };
    double original=score(),value=original;
    auto saved=perm;
    map<Master*,vector<int>> families;
    for(int i=0;i<n;i++)families[blocks[i]->m].push_back(i);
    mt19937 rng{312};
    for(auto &[m,ids]:families){
        if(ids.size()<2)continue;
        int steps=ids.size()<=8?50000:max(100,8000000/(n*n));
        for(int it=0;it<steps;it++){
            if(ids.size()<=8){
                if(!it)continue;
                if(!next_permutation(ids.begin(),ids.end()))break;
                int p=0;
                for(int j=0;j<n;j++)if(blocks[j]->m==m)perm[j]=ids[p++];
            }else{
                perm=saved;
                for(int k=0;k<(it%7==0?3:1);k++)
                    swap(perm[ids[rng()%ids.size()]],perm[ids[rng()%ids.size()]]);
            }
            double v=score();
            if(v<value)value=v,saved=perm;
        }
        perm=saved;
    }
    if(value<original*.995){
        auto before=best;
        for(int i=0;i<n;i++)best[i]=before[saved[i]];
        cerr<<"Memory affinity "<<original<<" -> "<<value<<"\n";
    }
}
