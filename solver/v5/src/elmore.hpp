// Included by Router. Estimate Elmore delay on the actual routed tree,
// including pin loads and first-order adjacent track capacitance. Use
// only after convergence, when occupancy describes completed nets.
struct RCWire {double r,c,cutBelow;};
array<RCWire,11> metal{};
struct LoadRecord {int id;vector<double> loads;};
vector<LoadRecord> loads;
void readLoads(istream &is,int count,const unordered_map<string,int> &index){
    for(int z=2;z<=10;z++){
        auto &m=metal[z];
        if(!(is>>m.r>>m.c>>m.cutBelow))throw runtime_error("Missing routing RC");
    }
    for(int k=0;k<count;k++){
        string name;
        if(!(is>>name))throw runtime_error("Missing load record");
        int i=index.at(name);
        LoadRecord record{i,vector<double>(nets[i].pins.size())};
        for(size_t p=1;p<record.loads.size();p++)
            if(!(is>>record.loads[p]))throw runtime_error("Invalid load list");
        if(treeWeight[i]>0&&!nets[i].clk)loads.push_back(move(record));
    }
}

struct DelayEstimate {double peak=0,mean=0,cap=0;int far=0;};
DelayEstimate delayEstimate(const Route &r,const vector<double> &pins){
    struct Edge {int node,next;double resistance;};
    struct Point {int first=-1,parent=-1;double r=0,cap=0,delay=0;};
    vector<Point> points;
    vector<Edge> edges;
    unordered_map<int,int> index;
    points.reserve(r.points.size());index.reserve(r.points.size());
    edges.reserve(2*r.edges.size());
    auto id=[&](int v){
        auto [it,added]=index.emplace(v,int(points.size()));
        if(added)points.emplace_back();
        return it->second;
    };
    auto connect=[&](int a,int b,double resistance){
        edges.push_back({b,points[a].first,resistance});
        points[a].first=int(edges.size())-1;
    };
    for(auto [v,w]:r.edges){
        int a=id(v),b=id(w);
        auto p=nodes[v],q=nodes[w];
        double resistance;
        if(p.z==q.z){
            int z=p.z;
            auto &g=layer[z];
            double len=double(p.distance(q.x,q.y))/u;
            int near=0;
            for(int step:{-g.length,g.length}){
                int x=v+step;
                if(x>=g.start&&x<g.start+g.nx*g.ny&&state[x].used&&state[w+step].used)near++;
            }
            double cap=len*(min(.18,metal[z].c)+.045*near);
            points[a].cap+=.5*cap;points[b].cap+=.5*cap;
            resistance=len*metal[z].r;
        }else resistance=metal[max(p.z,q.z)].cutBelow;
        connect(a,b,resistance);connect(b,a,resistance);
    }
    for(int k=0;k<int(pins.size());k++)points[id(r.pins[k].id)].cap+=pins[k];
    int root=id(r.pins[0].id);
    vector<int> order{root};
    points[root].parent=root;
    for(size_t k=0;k<order.size();k++){
        int i=order[k];
        for(int e=points[i].first;e>=0;e=edges[e].next){
            auto &edge=edges[e];auto &p=points[edge.node];
            if(p.parent!=-1)continue;
            p.parent=i;p.r=edge.resistance;
            order.push_back(edge.node);
        }
    }
    if(order.size()!=points.size())return {};
    for(int k=int(order.size())-1;k>0;k--){
        auto &p=points[order[k]];
        points[p.parent].cap+=p.cap;
    }
    for(int i:order){
        auto &p=points[i];
        p.delay=points[p.parent].delay+.001*p.cap*p.r;
    }
    DelayEstimate est;
    est.cap=points[root].cap;
    for(int k=1;k<int(pins.size());k++){
        double delay=points[id(r.pins[k].id)].delay;
        est.mean+=delay;
        if(delay>est.peak){est.far=k;est.peak=delay;}
    }
    est.mean/=pins.size()-1;
    return est;
}

// Try new trees rooted at both ends of the slowest driver-to-sink
// path. Require a drop in peak delay and charge for increased total
// capacitance, extra length, cuts and mean delay over all sinks.
void reduceDelay(int rounds){
    if(loads.empty())return;
    double threshold=setting("TREE_DELAY",.08);
    double gainLimit=setting("TREE_GAIN",.012);
    vector<pair<double,int>> order;
    for(int k=0;k<int(loads.size());k++){
        auto &[i,pins]=loads[k];
        auto &r=nets[i];
        if(r.length<120*u||r.pins.size()<3)continue;
        stamp(r,-1);
        auto e=delayEstimate(r,pins);
        stamp(r,1);
        if(e.peak>=threshold)order.emplace_back(-e.peak*treeWeight[i],k);
    }
    sort(order.begin(),order.end());
    int tried=0,kept=0,limit=setting("TREE_BUDGET",150);
    long prev=total,cuts=via_count;
    double saved=0,change=0;
    expanded=0;polishing=hard=true;pressure=0;
    for(int pass=0;pass<rounds&&!expired();pass++){
        boost=setting("TREE_BOOST",.67)*(pass%3==2?1.8:1.);
        mult=1.45;
        via_cost=int(1.15*u);
        proximity=int(.55*256);
        for(auto [risk,k]:order){
            if(tried>=limit||expired())break;
            auto &[i,pins]=loads[k];
            auto &r=nets[i];
            stamp(r,-1);
            auto old=delayEstimate(r,pins);
            if(old.peak<threshold){stamp(r,1);continue;}
            tried++;
            Route alt;alt.name=r.name;alt.hp=r.hp;alt.pins=r.pins;
            if(route(alt,65000,pass%2?old.far:0)){
                bool ok=!conflict(alt,false);
                stamp(alt,-1);
                if(ok&&alt.length<=r.length*1.045+u&&alt.vias.size()<=r.vias.size()+24){
                    auto best=delayEstimate(alt,pins);
                    double gain=old.peak-best.peak;
                    double cost=max(0.,best.cap-old.cap)*.00095
                        +max(0L,alt.length-r.length)*.00009/u
                        +max(0,int(alt.vias.size())-int(r.vias.size()))*.0004;
                    if(best.peak>0&&gain>.005&&gain+.45*(old.mean-best.mean)>gainLimit+cost){
                        saved+=gain;change+=best.cap-old.cap;
                        kept++;r=move(alt);
                    }
                }
            }
            stamp(r,1);
        }
        if(tried>=limit)break;
    }
    boost=0;polishing=hard=false;
    cerr<<"Tree RC "<<kept<<"/"<<tried<<" on "<<order.size()<<" nets t="<<seconds()<<" saved "<<saved
        <<" ns cap delta "<<change<<" fF length delta "<<double(total-prev)/u<<" cuts "<<via_count-cuts
        <<" wl="<<total/u<<" via="<<via_count<<endl;
}
