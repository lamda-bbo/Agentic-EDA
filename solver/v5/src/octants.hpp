#pragma once
// Sparse Manhattan MST for large fanout. For one octant, a candidate j
// satisfies y[j] <= y[i] and x[j]-y[j] <= x[i]-y[i]. The nearest such
// candidate maximizes x[j]+y[j]. Sweep on the latter constraint and
// maintain prefix maxima on y. Four reflections cover undirected pairs.
inline vector<pair<int,int>> octantTree(const vector<Pt> &points,int root){
    using Candidate=pair<long double,int>;
    const int n=points.size();
    vector<tuple<double,int,int>> edges;
    vector<int> order(n);
    iota(order.begin(),order.end(),0);
    for(int flip:{-1,1})for(int axis:{0,1}){
        vector<double> ys;
        vector<tuple<long double,double,int>> keys;
        for(int i:order){
            auto a=points[i];
            double x=a[axis],y=flip*a[1-axis];
            ys.push_back(y);
            keys.emplace_back((long double)x-y,y,i);
        }
        sort(keys.begin(),keys.end());
        sort(ys.begin(),ys.end());
        vector<Candidate> prefix(n+1,{-numeric_limits<long double>::infinity(),-1});
        for(auto [diff,y,i]:keys){
            int rank=lower_bound(ys.begin(),ys.end(),y)-ys.begin()+1;
            Candidate best=prefix[0];
            for(int k=rank;k;k-=k&-k)best=max(best,prefix[k]);
            int j=best.second;
            if(j>=0)edges.emplace_back((points[i]-points[j]).len(),i,j);
            Candidate score{diff+2*y,i};
            for(int k=rank;k<=n;k+=k&-k)prefix[k]=max(prefix[k],score);
        }
    }
    sort(edges.begin(),edges.end());
    vector<int> parent=order;
    auto find=[&](int i){
        while(parent[i]!=i)i=parent[i]=parent[parent[i]];
        return i;
    };
    vector<vector<int>> adj(n);
    for(auto [w,i,j]:edges){
        int a=find(i),b=find(j);
        if(a==b)continue;
        parent[b]=a;
        adj[i].push_back(j);adj[j].push_back(i);
    }
    vector<pair<int,int>> result;
    vector<int> queue{root};
    parent[root]=-1;
    for(size_t k=0;k<queue.size();k++){
        int i=queue[k];
        for(int j:adj[i])if(j!=parent[i]){
            result.emplace_back(i,j);
            queue.push_back(j);parent[j]=i;
        }
    }
    return result;
}
