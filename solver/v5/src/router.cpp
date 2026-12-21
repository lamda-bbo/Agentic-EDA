#include "tracks.hpp"
// Negotiated-congestion detailed routing. Occupancy is measured at all nodes
// in the spacing window. History is stored where a conflict was observed.
struct Terminal {
    int z,x,y,side,id;
};
struct Segment {int z,x,y,a,b;};
struct Route {
    string name;
    bool clk=false;
    vector<Terminal> pins;
    vector<int> points,vias;
    vector<pair<int,int>> edges;
    vector<Segment> segs;
    int hp=0;
    vector<int> forbiddenCuts;
    long length=0;
};
struct Key {
    int f,v;
    bool operator<(const Key &b)const{return f>b.f;}
};
#include "guide.hpp"
struct Router:Grid {
    GuideMap guides;
    vector<int> relief;
    vector<Route> nets;
    vector<Key> heap;
    vector<int> seen;
    int iter=0,penalty=0;
    long long expanded=0;
    long long total=0,via_count=0;
    int retries=0;
    bool hard=false,polishing=false;
    int via_cost=1600;
    int pressure=int(256*setting("PRESSURE",1.0));
    double mult=1.5;
    int proximity=int(256*setting("PARALLEL",0));
    int effective[11];
    // Spend more search effort closing detours on short branches,
    // where a lower heuristic weight still fits a small node budget.
    double shortWeight=setting("LOCAL_ASTAR",0);
    bool adaptive=setting("ADAPT",0);
    bool crowded=false;
    int repairBudget=0;
    int increment=0;
    vector<double> priority, switching, treeWeight;
    vector<int> fastLines;
    double boost=0;
    void reserve(Route &r,int amt){
        for(auto t:r.pins){
            auto a=nodes[t.id];
            for(int v=t.id-a.before;v<=t.id+a.after;v++)state[v].occ+=amt;
        }
    }
    void setup(istream &is){
        read(is);
        int n;is>>n;nets.resize(n);
        int blocked=0;
        for(auto &r:nets){
            int k;is>>r.name>>r.clk>>k;
            r.pins.resize(k);
            Box b;
            for(auto &t:r.pins){
                is>>t.z>>t.x>>t.y>>t.side;
                int z=max(t.z,2);
                int x=t.x,y=t.y;
                if(t.side){
                    x+=t.side*(rule[z].width*4+rule[z].space);
                }else if(z==6){
                    y+=y<yh/2?2*rule[z].width:-2*rule[z].width;
                }else if(z==5){
                    x+=x<xh/2?2*rule[z].width:-2*rule[z].width;
                }
                t.id=layer[z].nearest(x,y);
                auto a=nodes[t.id];
                if((z&1)?a.y!=t.y:a.x!=t.x)
                    throw runtime_error("Off-grid pin "+r.name+" "+to_string(x)+" "+to_string(y));
                if(z==2&&a.y!=y)throw runtime_error("Off-track via1");
                if(z==5||z==6){
                    // The boundary landing pad and its stub can cover track
                    // intersections outside the first maze-search node.
                    int dir=z==5?(x<t.x?1:-1):(y<t.y?1:-1);
                    int v=t.id;
                    while(dir>0?!nodes[v].end2:!nodes[v].end1){
                        v+=dir;state[v].occ=BLOCK;
                    }
                }
                if(state[t.id].occ){
                    if(++blocked<=6)cerr<<"Blocked "<<r.name<<" at "<<z<<" "<<a.x<<" "<<a.y<<" "<<state[t.id].occ<<"\n";
                }
                b.add({(double)t.x,(double)t.y});
            }
            if(k>1)reserve(r,100);
            r.hp=b.hp();
        }
        cerr<<"Blocked terminals "<<blocked<<endl;
        if(blocked)throw runtime_error("Input access conflict");
        via_cost=setting("VIA",1450);
        mult=setting("ASTAR",1.52);
        priority.assign(nets.size(),0.);
        treeWeight.assign(nets.size(),0.);
        switching.assign(nets.size(),.20);
        int rows=0;
        if(is>>rows){
            unordered_map<string,int> index;
            for(int i=0;i<n;i++)index[nets[i].name]=i;
            while(rows--){
                string name;
                double slack,hold,slew,length;
                if(!(is>>name>>slack>>hold>>slew>>length))throw runtime_error("Invalid timing metadata");
                if(hold<setting("SAFE_HOLD",.14))continue;
                if(slack<setting("PROMOTE_SLACK",.015)&&length>setting("LONG_LINE",240))
                    fastLines.push_back(index.at(name));
                double stress=.75*max(slew-.10,0.)+.00028*max(length-210.,0.);
                if(hold>.16&&length>110&&slack<.66)treeWeight[index.at(name)]=clamp(.74+stress-slack,.15,1.);
                double weight=clamp((setting("PROTECT_SLACK",.31)-slack+stress)*5.,0.,1.);
                priority.at(index.at(name))=weight*clamp(length/145.,.25,1.);
            }
            if(is>>rows)while(rows--){
                string name;double alpha;
                if(!(is>>name>>alpha))throw runtime_error("Invalid activity metadata");
                switching[index.at(name)]=alpha;
            }
            if(is>>rows)readLoads(is,rows,index);
        }
    }
    void stamp(const Route &r,int k){
        for(int v:r.points)occupy(v,k);
        for(int v:r.vias)cut(v,k);
        total+=k*r.length;
        via_count+=k*(long)r.vias.size();
    }
    void addpoint(Route &r,int v){
        if(!state[v].tree){state[v].tree=true;r.points.push_back(v);}
    }
    void tree_via(int v,bool occupied){
        via_near(v,[&](int w){state[w].selfvia=occupied;});
    }
    // Ensure cut spacing also holds between vias in the proposed path.
    template<class Store> bool cutConflict(const Store &state,int cur,int x,int y,int z,int level)const{
        if(z>=7)return false;
        int separation=rule[z].cut+rule[z].cspace;
        // The proposed via has the same planar location as the current
        // search node. Remember each predecessor layer for the next edge.
        for(int n=0;n<16;n++){
            int prev=state[cur].from;
            if(!prev)return false;
            auto b=nodes[prev];
            int delta=max(abs(x-b.x),abs(y-b.y));
            if(delta>2*separation)return false;
            if(delta<separation&&b.z!=level&&min(b.z,level)==z)return true;
            cur=prev;
            level=b.z;
        }
        return false;
    }
    int search(int start,int dest,double weight,int quota,int scale,const vector<int>*extra=nullptr){
        if(state.view)return findPath(*state.view,start,dest,weight,quota,scale,extra);
        return findPath(state.dense,start,dest,weight,quota,scale,extra);
    }
    template<class Store> int findPath(Store &state,int start,int dest,double weight,int quota,int scale,const vector<int>*extra){
        auto target=nodes[dest];
        int current=0;
        int wm=int(256*weight);
        auto visit=[&](int v,int cost,int prev,int x,int y,int z){
            auto &s=state[v];
            s.dist=cost;s.from=prev;
            int dx=abs(x-target.x),dy=abs(y-target.y);
            int dz=abs(z-target.z);
            if(!dz&&((z&1)?dy:dx))dz=2;
            int estimate=cost;
            if(!s.tree)estimate+=int((int64_t(dx+dy)*wm)>>8)+via_cost*dz;
            if(guides.current.axis>=0&&!s.tree)
                estimate+=int((int64_t(guides.deviation(x,y))*guides.steer)>>8);
            heap.push_back({estimate,v});push_heap(heap.begin(),heap.end());
        };
        auto seed=[&](int v){
            auto a=nodes[v];
            visit(v,0,0,a.x,a.y,a.z);
        };
        seed(start);
        if(extra)for(int v:*extra)if(v!=start)seed(v);
        while(heap.size()&&(int)seen.size()<quota){
            int v=heap.front().v;
            pop_heap(heap.begin(),heap.end());heap.pop_back();
            auto &s=state[v];
            if(s.closed)continue;
            current=v;seen.push_back(v);s.closed=true;
            if(s.tree)break;
            // Decode the Cartesian grid once per expanded vertex.
            // A planar neighbor changes only the along-track coordinate.
            // A layer change preserves both planar coordinates.
            auto g=nodes.plane(v);
            int z=g->z,k=v-g->start,track=k/g->length,pos=k%g->length;
            const auto &ax=g->horizontal[z&1?pos:track];
            const auto &ay=g->vertical[z&1?track:pos];
            const auto *axis=z&1?&ax:&ay;
            auto advance=[&](int w,int level){
                auto &t=state[w];
                if(t.closed||t.occ>=90||(hard&&t.occ))return;
                int x=ax.pos,y=ay.pos,cost=s.dist;
                if(level!=z){
                    auto &q=state[level>z?v:w];
                    if(q.selfvia||q.vocc>=CUT_BLOCK||(hard&&q.vocc))return;
                    cost+=via_cost+(((polishing?0:history[q.history].cut)+(q.vocc?penalty:0))>>scale);
                }else{
                    const auto &next=axis[w-v];
                    int len=abs(axis->pos-next.pos);
                    (z&1?x:y)=next.pos;
                    int tile=next.tile+(z&1?ay.tile:ax.tile);
                    int costPerUnit=effective[z];
                    if(pressure)costPerUnit+=(pressure*tiles[tile].cost)>>8;
                    if(!relief.empty())costPerUnit+=relief[tile/11];
                    if(proximity&&scale<5){
                        int stride=g->length;
                        if(w>=g->start+stride&&state[w-stride].used)costPerUnit+=proximity;
                        if(w+stride<g->start+g->nx*g->ny&&state[w+stride].used)costPerUnit+=proximity;
                    }
                    cost+=len*costPerUnit>>8;
                }
                if(cost>=t.dist)return;
                cost+=((polishing?0:history[t.history].metal)+(t.occ?penalty:0))>>scale;
                if(cost<t.dist&&(level==z||!cutConflict(state,v,x,y,min(level,z),z)))visit(w,cost,v,x,y,level);
            };
            if(pos)advance(v-1,z);
            if(pos+1<g->length)advance(v+1,z);
            if(int up=ax.up+ay.up;up>0)advance(up,z+1);
            if(int dn=ax.dn+ay.dn;dn>0)advance(dn,z-1);
        }
        expanded+=seen.size();
        if(searchLog)searchLog->insert(searchLog->end(),seen.begin(),seen.end());
        for(auto p:heap)state[p.v].dist=INT_MAX;
        heap.clear();
        for(int v:seen){state[v].dist=INT_MAX;state[v].closed=false;}
        seen.clear();
        return state[current].tree?current:0;
    }
    void trace(Route &r,int v){
        int begin=v;
        while(state[v].from){
            auto a=nodes[v];
            int w=state[v].from;
            auto b=nodes[w];
            r.edges.emplace_back(v,w);
            if(a.z!=b.z){
                if(v!=begin){
                    Node p=nodes[begin];
                    r.segs.push_back({int(p.z),p.x,p.y,a.x,a.y});
                    r.length+=p.distance(a.x,a.y);
                }
                int q=a.z<b.z?v:w;
                r.vias.push_back(q);
                tree_via(q,true);
                begin=w;
            }
            addpoint(r,w);
            v=w;
        }
        if(begin!=v){
            Node p=nodes[begin],a=nodes[v];
            r.segs.push_back({int(p.z),p.x,p.y,a.x,a.y});
            r.length+=p.distance(a.x,a.y);
        }
    }
    bool route(Route &r,int quota=0,int root=0){
        reserve(r,-100);
        r.points.clear();r.vias.clear();r.edges.clear();r.segs.clear();r.length=0;
        for(int z=2;z<=10;z++)effective[z]=256;
        if(r.hp>25*u){
            effective[2]=305;effective[3]=292;effective[4]=273;
            if(r.clk||r.hp>150*u)effective[2]=355,effective[3]=315;
        }
        if(boost>0){
            for(int z=2;z<=6;z++)effective[z]+=int(256*boost*(z<=3?1.7:1.));
            effective[10]+=int(256*boost*.45);
        }
        for(auto t:r.pins){
            auto a=nodes[t.id];
            if(t.z>1){
                r.segs.push_back({t.z,t.x,t.y,a.x,a.y});
                r.length+=a.distance(t.x,t.y);
            }
        }
        int n=r.pins.size();
        vector<int> dist(n,INT_MAX),goal(n,0);

        addpoint(r,r.pins[root].id);
        dist[root]=-1;
        int prev=0;
        for(int k=1;k<n;k++){
            int mind=INT_MAX,sel=-1;
            for(int j=0;j<n;j++)if(dist[j]>=0){
                auto &p=r.pins[j];auto a=nodes[p.id];
                // Incremental point-to-tree Prim. Sample long trunks for large fanout.
                for(int h=prev;h<(int)r.points.size();h+=n>80?4:1){
                    int v=r.points[h];auto b=nodes[v];
                    int cost=b.distance(a.x,a.y)+abs(a.z-b.z)*via_cost/2;
                    if(cost<dist[j])dist[j]=cost,goal[j]=v;
                }
                if(dist[j]<mind)mind=dist[j],sel=j;
            }
            prev=r.points.size();dist[sel]=-1;
            int start=r.pins[sel].id,g=goal[sel];if(state[start].tree)continue;
            int cap=quota?quota:45000;
            if(!quota&&iter<=1)guides.use(int(&r-nets.data()),sel,nodes[start],nodes[g]);
            double weight=mult;
            if(polishing&&shortWeight>0&&mult<1.4&&mind<18*u)weight=min(weight,shortWeight);
            int end=search(start,g,weight,cap,0);
            guides.current.axis=-1;
            if(quota){
                if(!end){
                    for(int v:r.points)state[v].tree=false;
                    for(int v:r.vias)tree_via(v,false);
                    reserve(r,100);
                    return false;
                }
                trace(r,end);
                continue;
            }
            hard=false;
            if(!end)end=search(start,g,1.95,32000,0);
            if(!end){
                retries++;
                end=search(start,g,2.7,250000,1);
                if(!end)end=search(start,g,5.,800000,5);
                if(!end){hard=false;end=search(start,g,1.5,3000000,8);}
                if(!end){
                    // A weighted forward search can stall near a terminal.
                    // Search in reverse, seeding from the current tree.
                    for(int v:r.points)state[v].tree=false;
                    state[start].tree=true;
                    end=search(g,start,2.2,2000000,8,&r.points);
                    state[start].tree=false;
                    for(int v:r.points)state[v].tree=true;
                    if(end)addpoint(r,start);
                    cerr<<"Reverse search "<<r.name<<" result "<<end<<" points "<<r.points.size()<<endl;
                }
                if(!end){
                    auto a=nodes[start],b=nodes[g];
                    cerr<<"Search failed "<<r.name<<" from "<<int(a.z)<<" "<<a.x<<" "<<a.y<<" -> "<<int(b.z)<<" "<<b.x<<" "<<b.y<<endl;
                    throw runtime_error("Unreachable terminal");
                }
            }
            trace(r,end);
        }
        for(int v:r.points)state[v].tree=false;
        for(int v:r.vias)tree_via(v,false);
        stamp(r,1);reserve(r,100);
        return true;
    }
    // Untouched routes can become dirty only by contact with a changed
    // route. Record possible contact points during the first scan. A
    // coarse bit can only cause extra exact checks, never hide contact.
    vector<uint64_t> contact;
    bool recording=false;
    void mark(int v){contact[v>>8]|=1ULL<<((v>>2)&63);}
    bool touches(const Route &r)const{
        for(int v:r.points)if((contact[v>>8]>>((v>>2)&63))&1)return true;
        return false;
    }
    int conflict(Route &r,bool update){
        // Remove the net's own spacing footprints before testing other nets.
        reserve(r,-100);
        stamp(r,-1);
        int c=0,inc=increment?increment:iter>5?int(setting("LATEHIST",7800)):int(setting("HIST",1100));
        for(int v:r.points)if(state[v].occ){
            if(recording)for(int j=v-nodes[v].before;j<=v+nodes[v].after;j++)mark(j);
            if(update){
                for(int j=v-nodes[v].before;j<=v+nodes[v].after;j++)penalize(j).metal+=j==v?inc:inc/3;
            }
            c++;
        }
        for(int v:r.vias)if(state[v].vocc){
            if(recording)via_near(v,[&](int w){mark(w);});
            if(update)penalize(v).cut+=inc;
            c++;
        }
        // A branch may pass through the spacing window of an unjoined
        // component during tree repair. Check every cut in the finished tree.
        r.forbiddenCuts.clear();
        if(!c){
            for(int v:r.vias){
                if(state[v].selfvia){
                    r.forbiddenCuts.push_back(v);c++;
                    if(update)penalize(v).cut+=inc;
                }
                tree_via(v,true);
            }
            for(int v:r.vias)tree_via(v,false);
        }
        stamp(r,1);
        reserve(r,100);
        return c;
    }
#include "repair.hpp"
    chrono::steady_clock::time_point start=chrono::steady_clock::now();
    double limit=setting("ROUTE_SECONDS",1530);
    bool expired()const{
        return chrono::duration<double>(chrono::steady_clock::now()-start).count()>=limit;
    }
#include "batch.hpp"
#include "polish.hpp"
#include "elevate.hpp"
#include "relief.hpp"
#include "elmore.hpp"
    void stats(){
        int w=xh/(u*10)+1,h=yh/(u*10)+1;
        struct Bucket {int occ=0,bad=0,obs=0,total=0;};
        vector<array<Bucket,11>> bins(w*h);
        for(int v=1;v<(int)state.size();v++){
            auto a=nodes[v];auto &s=state[v];
            auto &b=bins[a.x/(u*10)+(a.y/(u*10))*w][a.z];
            b.total++;
            b.occ+=s.used>0;
            b.obs+=s.occ>=BLOCK;
            b.bad+=s.used>1;
        }
        ofstream os("heat"+to_string(iter));
        for(int j=0;j<h;j++)for(int i=0;i<w;i++)for(int z=2;z<=10;z++){
            auto &b=bins[i+j*w][z];
            os<<i<<" "<<j<<" "<<z<<" "<<b.occ<<" "<<b.bad<<" "<<b.obs<<" "<<b.total<<"\n";
        }
    }
    void solve(){
        guides.plan(*this,nets);
        vector<int> todo;
        for(int i=0;i<(int)nets.size();i++)if(nets[i].pins.size()>=2)todo.push_back(i);
        stable_sort(todo.begin(),todo.end(),[&](int a,int b){
            return nets[a].hp>nets[b].hp;
        });
        if(setting("ORDER",0)>0){
            int sep=setting("ORDER",0)*u;
            stable_partition(todo.begin(),todo.end(),[&](int j){return nets[j].hp<=sep;});
        }
        int maxiter=setting("ITERS",60);
        vector<int> previous;
        int lastProgress=0,best=INT_MAX;
        // A whole-net rip-up can briefly increase conflicts just before
        // timeout. Snapshot only the geometry needed by the DEF emitter.
        struct Saved {vector<int> vias; vector<Segment> segs;};
        vector<Saved> checkpoint;
        bool local=setting("LOCAL_SCAN",1);
        vector<unsigned char> scanned(nets.size());
        int retained=INT_MAX,savedIter=-1;
        long long savedLength=0,savedVias=0;
        for(iter=0;iter<maxiter;iter++){
            if(setting("RELIEVE",0)&&iter>=15&&iter%15==0&&todo.size()>=4&&todo.size()<setting("RELIEF_QUEUE",400))relieve(todo);
            if(iter==1)pressure/=3;
            penalty=iter>5?int(setting("LATEPEN",5000)):min(26000,int(setting("PEN",6500))+iter*1200);
            crowded=adaptive&&iter>=2&&todo.size()>setting("LARGE_QUEUE",250);
            increment=0;
            repairBudget=0;
            if(crowded){
                penalty=setting("NEGOTIATE",3600);
                increment=setting("ACCRUE",1350);
                repairBudget=setting("REPAIR_NODES",14500);
                pressure=setting("REPAIR_PRESSURE",.18)*256;
            }
            expanded=0;retries=0;
            int count=0;
            bool strict=iter>=3 && (iter<=6?iter%4!=0:iter%3!=0);
            if(crowded)strict=iter%4==3;
            for(int i:todo){
                if(iter&&expired())break;
                auto &r=nets[i];
                if(iter){
                    if(!conflict(r,false))continue;
                    stamp(r,-1);
                }
                if(iter<2)route(r);
                else {
                    hard=strict;
                    bool success=repair(r);
                    hard=false;
                    if(!success){
                        if(!strict && iter%12==0 && todo.size()<600)route(r);
                        else stamp(r,1);
                    }
                }
                count++;
            }
            previous=todo;todo.clear();int problems=0;
            // No new conflicts can involve nets outside the last repair queue
            // after a strict pass.
            auto check=[&](int i){
                int c=conflict(nets[i],!strict);problems+=c;
                if(c)todo.push_back(i);
            };
            if(strict){for(int i:previous)check(i);}
            else if(local&&previous.size()*3<nets.size()){
                contact.assign((state.size()+255)/256,0);
                fill(scanned.begin(),scanned.end(),0);recording=true;
                for(int i:previous){check(i);scanned[i]=1;}
                recording=false;
                for(int i=0;i<int(nets.size());i++)if(!scanned[i]&&touches(nets[i]))check(i);
                sort(todo.begin(),todo.end());
                if(setting("VERIFY_SCAN",0)){
                    int count=0;vector<int> all;
                    for(int i=0;i<int(nets.size());i++)if(nets[i].pins.size()>1){
                        int c=conflict(nets[i],false);
                        count+=c;if(c)all.push_back(i);
                    }
                    if(count!=problems||all!=todo)throw runtime_error("Conflict scan mismatch");
                }
            }
            else for(int i=0;i<(int)nets.size();i++)if(nets[i].pins.size()>1)check(i);
            cerr<<"Iteration "<<iter<<" t="<<seconds()<<" wl="<<total/u<<" via="<<via_count<<" expanded="<<expanded<<" retries="<<retries<<" routed="<<count<<" bad="<<todo.size()<<" conflicts="<<problems<<endl;
            if(getenv("HEAT"))stats();
            if(!problems){
                if(!expired()&&(setting("POLISH",1)||setting("PROTECT",0)))prepareWorkers();
                for(int pass=0;pass<setting("POLISH",1)&&!expired();pass++)polish(pass);
                for(int pass=0;pass<setting("PROTECT",0)&&!expired();pass++)protect(pass);
                workers.clear();changed.clear();
                for(int pass=0;pass<setting("ELEVATE",0)&&!expired();pass++)elevate(pass);
                if(int rounds=setting("TREE_RC",0))reduceDelay(rounds);
                break;
            }
            if(problems<retained){
                checkpoint.resize(nets.size());
                for(size_t i=0;i<nets.size();i++){
                    checkpoint[i].vias=nets[i].vias;
                    checkpoint[i].segs=nets[i].segs;
                }
                retained=problems;savedIter=iter;
                savedLength=total;savedVias=via_count;
            }
            if(expired())break;
            // Hundreds of unresolved nets after repeated repair sweeps
            // signal a global capacity problem. Reserve the remaining
            // wall time for another placement and alternate routing costs.
            if(problems<.97*best)lastProgress=iter,best=problems;
            if(problems>500&&todo.size()>100&&iter-lastProgress>=setting("STALL",15)){
                cerr<<"Persistent congestion, requesting a new trial"<<endl;
                break;
            }
            mt19937 rng(iter);shuffle(todo.begin(),todo.end(),rng);
            if(todo.size()<10&&iter%8==0){for(int i:todo)cerr<<" "<<nets[i].name;cerr<<endl;}
        }
        if(!todo.empty()&&savedIter>=0){
            for(size_t i=0;i<nets.size();i++){
                nets[i].vias.swap(checkpoint[i].vias);
                nets[i].segs.swap(checkpoint[i].segs);
            }
            cerr<<"Retained iteration "<<savedIter<<" wl="<<savedLength/u
                <<" via="<<savedVias<<" conflicts="<<retained<<endl;
        }
    }
#include "restart.hpp"
    void write(ostream &os,istream &terms){
        string header;
        for(auto &r:nets){
            getline(terms,header);os<<header;
            bool first=true;
            auto start=[&](int z,int x,int y){
                os<<(first?"\n  + ROUTED metal":"\n    NEW metal")<<z<<" ( "<<x<<" "<<y<<" ) ";
                first=false;
            };
            // Merge overlapping collinear runs including terminal stubs.
            map<pair<int,int>,vector<pair<int,int>>> spans;
            for(auto s:r.segs){
                if(s.z&1)spans[{s.z,s.y}].push_back(minmax(s.x,s.a));
                else spans[{s.z,s.x}].push_back(minmax(s.y,s.b));
            }
            // A via stack can end next to a wire or another stack on
            // the same track. On the upper layers a via landing is a
            // square of wire width. Include its center in the interval
            // sweep, filling only positive gaps smaller than spacing.
            // Touching landings and isolated stacks need no extra wire.
            map<pair<int,int>,vector<pair<int,int>>> landings;
            for(int v:r.vias){
                auto p=nodes[v];
                for(int z=max(4,p.z);z<=p.z+1;z++){
                    int pos=(z&1)?p.x:p.y,fixed=(z&1)?p.y:p.x;
                    landings[{z,fixed}].push_back({pos,pos});
                }
            }
            for(auto &[line,parts]:landings){
                auto it=spans.find(line);
                if(it!=spans.end())parts.insert(parts.end(),it->second.begin(),it->second.end());
                sort(parts.begin(),parts.end());
                int h=parts.front().second;
                auto &metal=rule[line.first];
                for(auto [lo,hi]:parts){
                    int gap=lo-h-metal.width;
                    if(gap>0&&gap<metal.space)spans[line].push_back({h,lo});
                    h=max(h,hi);
                }
            }
            for(auto &[line,parts]:spans){
                auto [z,fixed]=line;
                sort(parts.begin(),parts.end());
                for(int k=0;k<(int)parts.size();){
                    auto [l,h]=parts[k++];
                    int gap=rule[z].space+rule[z].width+(z<4?rule[z].width:0);
                    while(k<(int)parts.size()&&parts[k].first<h+gap){
                        h=max(h,parts[k].second);k++;
                    }
                    if(z&1){start(z,l,fixed);os<<"( "<<h<<" "<<fixed<<" )";}
                    else{start(z,fixed,l);os<<"( "<<fixed<<" "<<h<<" )";}
                }
            }
            for(auto v:r.vias){
                auto a=nodes[v];int z=a.z;
                start(z,a.x,a.y);
                os<<"via"<<z<<"_"<<(z==2?5:z==3?2:0);
            }
            if(r.pins.size()>1)for(auto p:r.pins)if(p.z==1){
                start(1,p.x,p.y);os<<"via1_4";
            }
            os<<" ;\n";
        }
        os<<"END NETS\nEND DESIGN\n";
    }
};
int main(int argc,char **argv){
    ios::sync_with_stdio(false);cin.tie(nullptr);
    if(argc!=2&&(argc!=3||(string(argv[2])!="--patch"&&string(argv[2])!="--restore"))){cerr<<"Usage: router TERMS [--patch|--restore] < route.db > routes\n";return 2;}
    Router r;r.setup(cin);
    ifstream terms(argv[1]);
    if(argc==3){
        if(string(argv[2])=="--restore"){
            r.geometry(true);
            long long conflicts=0;
            for(auto &net:r.nets)if(net.pins.size()>1){
                if(net.points.empty())throw runtime_error("Missing checkpoint path");
                conflicts+=r.conflict(net,false);
            }
            cerr<<"Restored grid conflicts="<<conflicts<<endl;
            if(conflicts)return 1;
            r.write(cout,terms);
        }else r.patch(terms,cout);
        return cout.flush()?0:1;
    }
    r.solve();
    if(setting("SAVE_ROUTES",0))r.geometry(false);
    r.write(cout,terms);
    if(!cout.flush()){
        cerr<<"Failed to write complete routes"<<endl;
        return 1;
    }
}
