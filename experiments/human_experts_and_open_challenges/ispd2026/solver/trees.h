#pragma once
#include "prune.h"

namespace Routing {

// Candidate solutions live in local vectors, so enumeration is embarrassingly
// parallel. Nonnegative indices denote original pins, ~k denotes buffer k.
struct Node {
    Point pos;
    vector<int> children;
    int master=-1;
    RF load{};
    float pressure=0;
    Timing data;
};
struct Plan{
    vector<Node> gates;
    Node root;
    int reason=0;
};
vector<int> bufferOptions;
vector<int> relaySet;

float length(Point src,const Point *p,int n){
    if(n==1)return src.dist(p[0]);
    Box b;b.add(src);
    for(int k=0;k<n;k++)b.add(p[k]);
    if(n<=2)return b.hp();
    Point pts[48];float dist[48];
    for(int k=0;k<n;k++){pts[k]=p[k];dist[k]=src.dist(p[k]);}
    float len=0;
    while(n){
        int best=0;
        for(int j=1;j<n;j++)if(dist[j]<dist[best])best=j;
        len+=dist[best];Point a=pts[best];--n;
        dist[best]=dist[n];pts[best]=pts[n];
        for(int j=0;j<n;j++)dist[j]=min(dist[j],a.dist(pts[j]));
    }
    return max(b.hp(),len*.92f);
}
struct Candidate {
    int rootId,d;
    Point src;
    float power,weight;
    int maxN;
    vector<int> sinks;
    struct DriverChoice{int master;float delta,damp;};
    vector<DriverChoice> drive;
    void prepareDriver(){
        int i=owner(d);
        auto &g=inst[i];auto &m=g.cell();
        if(g.fixed||m.tie||m.np()!=m.ni+1)return;
        const float current=energyCost(i,g.m);
        for(int k:candidates[m.group]){
            if(k==g.m)continue;
            auto &alt=lib[k];
            if(alt.w>2*m.w+4*sx)continue;
            float score=energyCost(i,k)-current;
            float damp=abs(score);
            for(int t=0;t<m.ni;t++){
                int p=g.base+t,src=source[p];
                if(src<0)continue;
                for(int r=0;r<2;r++){
                    float dc=alt.ports[t].cap[r]-m.ports[t].cap[r];
                    float dx=dc*smoothed[src].load[r];
                    if(m.seq){
                        float slew=sta[p].slew[r];
                        dx+=smoothed[p].arrival[r]*(alt.ports[t].check(r,slew)-m.ports[t].check(r,slew));
                    }
                    score+=dx;damp+=abs(dx);
                }
            }
            drive.push_back({k,score,.12f*damp+.02f*abs(alt.w-m.w)/sx});
        }
    }
    float drivePrice(Node &n){
        int i=owner(d);auto &g=inst[i];auto &z=smoothed[d];
        auto trial=[&](int k,float price){
            auto &m=lib[k];
            auto t=outputTiming(i,m,d-g.base,n.load,sta.data()+g.base);
            float cost=price+violationCost(m.ports[d-g.base],n.load,t.slew);
            float value=cost;
            for(int r=0;r<2;r++){
                float da=t.at[r]-sta[d].at[r],ds=t.slew[r]-sta[d].slew[r];
                value+=z.arrival[r]*da+z.slew[r]*ds;
                float ov=max(0.f,da+.2f*ds-max(3.f,.85f*(sta[d].req[r]-sta[d].at[r])));
                value+=.01f*ov*ov;
            }
            return pair(value,cost);
        };
        n.master=g.m;
        auto best=trial(g.m,0);
        for(auto [k,delta,damp]:drive){
            auto test=trial(k,delta+damp);
            if(test.first<best.first-.03f){n.master=k;best=test;}
        }
        n.data=outputTiming(i,lib[n.master],d-g.base,n.load,sta.data()+g.base);
        return best.second;
    }
    Plan best;
    double bestCost=1e30;
    int oldCount=0;
    Point position(int s,Plan &plan)const{return s>=0?loc(s):plan.gates[~s].pos;}
    RF capacitance(int s,Plan &plan)const{return s>=0?port(s).cap:lib[plan.gates[~s].master].ports[0].cap;}
    float pressure(int s,Plan &plan)const{
        auto &z=smoothed[max(0,s)];
        return s>=0?z.arrival[0]+z.arrival[1]:plan.gates[~s].pressure;
    }
    int read(int j){
        vector<int> kids;
        for(int s:net[j].sinks){
            if(owner(s)<nOrig){kids.push_back(s);sinks.push_back(s);}
            else kids.push_back(read(pin[gate(s).out()].net));
        }
        if(j==rootId){best.root={src,move(kids)};return 0;}
        int k=best.gates.size();
        auto &g=gate(net[j].drv);
        best.gates.push_back({g.center(),move(kids),g.m});return ~k;
    }
    Candidate(int j):rootId(j),d(net[j].drv),src(loc(d)),
        power(dynWeight*activeScale(d)),weight(smoothed[d].arrival[0]+smoothed[d].arrival[1]),maxN(min(maxFanout,40)){
        read(rootId);oldCount=best.gates.size();
    }
    int choose(RF c,float importance)const{
        int sel=bufferOptions[0];float low=INF;
        for(int k:bufferOptions){
            auto &m=lib[k];auto &q=m.ports[1];auto &a=q.arcs.front();
            float capIn=m.sumCap;
            float load=meanrf(c);
            float slew=.5f*(a.slew[0].get(22,load)+a.slew[1].get(22,load));
            float delay=.5f*(a.delay[0].get(22,load)+a.delay[1].get(22,load));
            float price=power*(capIn+4.08f*q.energy)+leakageWeight*m.leak;
            price+=importance*(delay+.24f*slew+capIn*3.25f)+violationCost(q,c,{slew,slew});
            if(price<low){low=price;sel=k;}
        }
        return sel;
    }
    double evaluate(Plan &a,bool original,bool fixed=false){
        double score=0;
        int size=a.gates.size();
        for(int k=0;k<=size;k++){
            auto &n=k<size?a.gates[k]:a.root;
            int nf=n.children.size();
            if(nf>maxN||nf==0)return 1e18;
            Point pts[48];
            RF cap={0,0};n.pressure=0;
            for(int h=0;h<nf;h++){
                int u=n.children[h];
                pts[h]=position(u,a);
                auto c=capacitance(u,a);
                cap[0]+=c[0];cap[1]+=c[1];
                n.pressure+=pressure(u,a);
            }
            float wc=length(n.pos,pts,nf)*wireC*wireFactor+.062f*nf;
            n.load={cap[0]+wc,cap[1]+wc};
            score+=wc*power;
            if(k<size){
                if(!original&&!fixed)n.master=choose(n.load,n.pressure);
                auto &m=lib[n.master];
                score+=leakageWeight*m.leak+power*(m.sumCap+4.08f*m.ports[1].energy);
            }
        }
        int ownerId=owner(d);auto &g=inst[ownerId];
        auto &root=a.root;
        if(original||drive.empty()){
            root.data=outputTiming(ownerId,g.cell(),d-g.base,root.load,sta.data()+g.base);
            score+=violationCost(port(d),root.load,root.data.slew);
        }else score+=drivePrice(root);
        for(int k=size;k>=0;k--){
            auto &n=k<size?a.gates[k]:a.root;
            if(k<size){
                auto &q=lib[n.master].ports[1];
                auto &arc=q.arcs.front();
                for(int r=0;r<2;r++){
                    float s=n.data.slew[r];
                    n.data.at[r]+=arc.delay[r].get(s,n.load[r]);
                    n.data.slew[r]=arc.slew[r].get(s,n.load[r]);
                }
                score+=violationCost(q,n.load,n.data.slew);
            }
            float total=meanrf(n.load);
            float slow=0;
            float far=0,wc=total-.062f*n.children.size();
            for(int s:n.children){
                far=max(far,n.pos.dist(position(s,a))*wireFactor);
                wc-=meanrf(capacitance(s,a));
            }
            float share=clamp(far*wireC/max(.0001f,wc),.05f,1.f);
            for(int s:n.children){
                float len=n.pos.dist(position(s,a))*wireFactor;
                float sinkCap=meanrf(capacitance(s,a));
                float load=sinkCap+.5f*len*wireC+max(0.f,total-sinkCap-len*wireC)*share*.34f;
                float w=wireR*len*(.74f+.26f/(1.f+.025f*len))*load;
                slow=max(slow,wireSlew(w));
                if(s<0){
                    auto &v=a.gates[~s];
                    for(int r=0;r<2;r++){
                        v.data.at[r]=n.data.at[r]+w;
                        v.data.slew[r]=n.data.slew[r]+wireSlew(w);
                    }
                }else{
                    auto &t=sta[s];auto &z=smoothed[s];
                    for(int r=0;r<2;r++){
                        float da=n.data.at[r]+w-t.at[r];
                        float ds=n.data.slew[r]+wireSlew(w)-t.slew[r];
                        score+=z.arrival[r]*da+z.slew[r]*ds;
                        float risk=max(0.f,da+.24f*ds-max(.85f*(t.req[r]-t.at[r]),6.f));
                        score+=.0018f*risk*risk*(1+min(z.arrival[r],4.f));
                    }
                }
            }
            score+=distalPenalty(slow+worst(n.data.slew));
        }
        return score;
    }
    void consider(Plan &a,int reason){
        double val=evaluate(a,false);
        if(val<bestCost-1.e-3){
            bestCost=val;best=move(a);best.reason=reason;
        }
    }
    void splitTrials(){
        vector<int> byNeed=sinks;
        auto priority=[&](int s){return sta[s].slack()-.48f*src.dist(loc(s));};
        sort(byNeed.begin(),byNeed.end(),[&](int a,int b){return priority(a)<priority(b);});
        for(int h=0;h<min(6,int(byNeed.size()));h++){
            if(h>=maxN||int(byNeed.size())-h>maxN)continue;
            Box b;for(int k=h;k<int(byNeed.size());k++)b.add(loc(byNeed[k]));
            Point tgt={clamp(src.x,b.x,b.u),clamp(src.y,b.y,b.v)};
            if(b.hp()>145)break;
            for(float f:{0.f,.15f,.45f}){
                Plan a;
                Point pt=src+(tgt-src)*f+(b.center()-tgt)*(.25f*f);
                a.gates.push_back({pt,vector<int>(byNeed.begin()+h,byNeed.end())});
                a.root.pos=src;
                a.root.children.assign(byNeed.begin(),byNeed.begin()+h);
                a.root.children.push_back(-1);
                consider(a,2);
            }
        }
    }
    struct Vertex {Point loc;float key=INF,path=0;int parent=0;vector<int> sons;};
    // Shallow-light spanning tree. The root-distance term trades shared
    // wire against arrival time at the most distant receivers.
    vector<Vertex> route(float alpha){
        const int n=sinks.size();
        vector<Vertex> v(n+1);v[0].loc=src;
        vector<int> q(n);iota(q.begin(),q.end(),1);
        for(int h=1;h<=n;h++)v[h].loc=loc(sinks[h-1]);
        int u=0;
        for(int len=n;len>0;len--){
            int choice=0;float best=INF;
            for(int j=0;j<len;j++){
                int h=q[j];
                float cost=v[u].loc.dist(v[h].loc)+v[u].path*alpha;
                if(cost<v[h].key){v[h].key=cost;v[h].parent=u;}
                if(v[h].key<best){best=v[h].key;choice=j;}
            }
            u=q[choice];q[choice]=q[len-1];
            auto &p=v[v[u].parent];
            v[u].path=p.path+p.loc.dist(v[u].loc);
            p.sons.push_back(u);
        }
        return v;
    }
    // Share monotone prefixes of L-shaped routes by introducing virtual
    // Steiner vertices. Bias merges against very long lateral connections.
    vector<Vertex> steiner(float bias){
        int n=sinks.size();
        vector<Vertex> v(n+1);v.reserve(2*n);
        v[0].loc=src;
        auto fork=[&](int a,int b){
            auto u=v[a].loc,z=v[b].loc;
            return Point{clamp(src.x,min(u.x,z.x),max(u.x,z.x)),
                         clamp(src.y,min(u.y,z.y),max(u.y,z.y))};
        };
        priority_queue<tuple<float,int,int>> pairs;
        vector<char> free(2*n,1);
        auto include=[&](int a){
            for(int b=1;b<a;b++)if(free[b]){
                float len=src.dist(fork(a,b));
                float score=len-bias*v[a].loc.dist(v[b].loc);
                pairs.emplace(score,a,b);
            }
        };
        for(int i=1;i<=n;i++){
            v[i].loc=loc(sinks[i-1]);
            include(i);
        }
        int root=0;
        while(!pairs.empty()){
            auto [penalty,a,b]=pairs.top();pairs.pop();
            if(!free[a]||!free[b])continue;
            free[a]=free[b]=0;
            root=v.size();
            Point f=fork(a,b);
            v.push_back({f,INF,0,0,{a,b}});
            include(root);
        }
        v[0].sons={root};
        return v;
    }

    struct Cluster {
        vector<int> terms;
        float cap=0;
        void add(Cluster &v){
            terms.insert(terms.end(),v.terms.begin(),v.terms.end());cap+=v.cap;
        }
        void isolate(Point pos,Plan &a){
            if(terms.empty())return;
            int k=a.gates.size();
            a.gates.push_back({pos,move(terms)});
            terms={~k};cap=1.15f;
        }
    };
    Cluster combine(int id,const vector<Vertex>& v,Plan& a,float limit,int fo,float stem){
        auto &node=v[id];
        vector<Cluster> pending;
        for(int i:node.sons){
            auto c=combine(i,v,a,limit,fo,stem);
            auto b=v[i].loc;
            float distance=b.dist(node.loc);
            float wire=wireFactor*wireC*distance;
            if(wire+c.cap>limit){
                int count=max(1,int(ceilf((wire+c.cap-limit)/(limit-1.15f))));
                float first=max(0.f,min(wire,limit-c.cap));
                first=min(first,wire/(count+1)*1.07f);
                float step=(wire-first)/count;
                if(wire>0){
                    for(int k=0;k<count;k++){
                        float at=(first+k*step)/wire;
                        c.isolate(b+(node.loc-b)*at,a);
                    }
                    wire=step;
                }
            }
            c.cap+=wire;pending.push_back(move(c));
        }
        if(id)pending.push_back({{sinks[id-1]},cap(sinks[id-1])+.062f});
        // Keep the lightest subtrees bundled, separate the heavier ones.
        sort(pending.begin(),pending.end(),[](auto &x,auto &y){return x.cap>y.cap;});
        Cluster all;
        float total=0;int pins=0;
        for(auto &c:pending){total+=c.cap;pins+=c.terms.size();}
        for(auto &c:pending){
            if((total>limit||pins>fo)&&c.terms.size()>1){
                total-=c.cap-1.15f;pins-=int(c.terms.size())-1;
                c.isolate(node.loc,a);
            }
            if(all.terms.size()+c.terms.size()>size_t(fo)||all.cap+c.cap>limit*1.2f)
                all.isolate(node.loc,a);
            all.add(c);
        }
        if(!id&&(all.cap>stem||int(all.terms.size())>maxN))all.isolate(src,a);
        return all;
    }
    // Repeater insertion by bottom-up dynamic programming on a rooted tree.
    // A state describes the unshielded load reaching the parent, fanout and
    // price of a buffered subtree. Keep just those alternatives which win
    // under a range of hypothetical upstream drive strengths.
    struct Frontier {
        Candidate &trial;
        struct Choice {
            float c,cost,room,slope;
            int fan,trace;
        };
        struct Back {
            int a,b,master;
            Point at;
        };
        struct Bundle {
            vector<Choice> options;
            float weight=0;
        };
        vector<Back> path;
        int fo;
        float power;
        float risk(float room)const{
            float shortfall=max(0.f,8-room);
            return .018f*shortfall*shortfall;
        }
        int append(int left,int right,int m=-1,Point pos={}){
            int k=path.size();
            path.push_back({left,right,m,pos});return k;
        }
        void trim(Bundle &b){
            auto &v=b.options;
            if(v.size()<=5)return;
            int pick[6]={};float best[6];fill_n(best,6,1.e30f);
            float w=max(.01f,max(b.weight,trial.weight*.12f));
            for(int k=0;k<int(v.size());k++){
                auto &x=v[k];
                float raw=x.cost+20*x.slope+risk(x.room),l=x.c;
                float metric[6]={raw,raw+l*w,raw+l*w*3,raw+l*w*10,raw+l*w*40,
                                     raw+l*5*w+(x.fan-1)*(power+3*w)};
                for(int h=0;h<6;h++)if(metric[h]<best[h]){best[h]=metric[h];pick[h]=k;}
            }
            sort(pick,pick+6);
            int kept=0;
            for(int h=0;h<6;h++)if(!h||pick[h]!=pick[h-1])v[kept++]=v[pick[h]];
            v.resize(kept);
        }
        Bundle terminal(int s){
            auto &z=smoothed[s];
            float room=INF;
            for(int r=0;r<2;r++)if(sta[s].req[r]<INF/2&&sta[s].at[r]>-INF/2){
                float gap=sta[s].req[r]-sta[s].at[r];
                room=min(room,sta[s].at[r]+max(.8f*gap,6.f)-sta[trial.d].at[r]);
            }
            float w=z.arrival[0]+z.arrival[1];
            return {{{cap(s)+.062f,0,room,z.slew[0]+z.slew[1],1,~s}},w};
        }
        void insert(Bundle &b,Point at){
            int count=b.options.size();
            if(!count)return;
            Choice best{};
            float bestVal=1.e30f;
            int prev=0,sel=0;
            for(int i=0;i<count;i++){
                auto &x=b.options[i];
                if(x.c>78||x.fan>fo||x.c<1.25f)continue;
                // Use representative unate buffers for the DP, then let the
                // full forward simulation reselect the drive and threshold.
                for(int k:relaySet){
                    auto &m=lib[k];auto &q=m.ports[1];
                    auto &a=q.arcs[0];
                    if(x.c>.83f*q.limit)continue;
                    float tr=.5f*(a.slew[0].get(22,x.c)+a.slew[1].get(22,x.c));
                    if(tr>.71f*maxTransition)continue;
                    float delay=.5f*(a.delay[0].get(22,x.c)+a.delay[1].get(22,x.c));
                    float cell=power*(m.sumCap+.062f+4.08f*q.energy)+m.leak*leakageWeight;
                    float cost=x.cost+b.weight*delay+x.slope*tr+cell;
                    float slope=b.weight*.18f;
                    float room=x.room-delay;
                    float score=cost+slope*22+risk(room)+m.sumCap*trial.weight*3;
                    if(score<bestVal){
                        bestVal=score;
                        prev=x.trace;sel=k;
                        best={m.sumCap+.062f,cost,room,slope,1,0};
                    }
                }
            }
            if(bestVal<1.e29f){
                best.trace=append(prev,0,sel,at);
                b.options.push_back(best);
            }
            trim(b);
        }
        Bundle merge(Bundle a,Bundle b){
            Bundle out;
            out.options.reserve(a.options.size()*b.options.size());
            out.weight=a.weight+b.weight;
            for(auto &x:a.options)for(auto &y:b.options){
                if(x.fan+y.fan>fo||x.c+y.c>140)continue;
                out.options.push_back({x.c+y.c,x.cost+y.cost,min(x.room,y.room),
                    x.slope+y.slope,x.fan+y.fan,append(x.trace,y.trace)});
            }
            trim(out);
            return out;
        }
        void extend(Bundle &b,Point a,Point dst){
            float length=a.dist(dst)*wireFactor;
            int steps=clamp(int(ceilf(length/36)),1,48);
            float seg=length/steps;
            float delta=seg*wireC;
            for(int k=0;k<steps;k++){
                if(k||seg>10)insert(b,a+(dst-a)*(float(k)/steps));
                for(auto &x:b.options){
                    float w=wireR*seg*(.74f+.26f/(1.f+.025f*seg))*(x.c+.5f*delta);
                    x.room-=w;x.cost+=(w*b.weight+wireSlew(w)*x.slope)+delta*power;
                    x.c+=delta;
                }
            }
        }
        Bundle collect(int v,const vector<Vertex> &tree){
            auto &loc=tree[v].loc;
            Bundle out;
            bool first=true;
            if(v&&v<=int(trial.sinks.size())){out=terminal(trial.sinks[v-1]);first=false;}
            for(int child:tree[v].sons){
                auto part=collect(child,tree);
                extend(part,tree[child].loc,loc);
                if(tree[child].sons.size()||tree[child].loc.dist(loc)>7)insert(part,loc);
                if(first){out=move(part);first=false;}
                else out=merge(move(out),move(part));
                if(out.options.empty())return out;
                if(tree[v].sons.size()>1)insert(out,loc);
            }
            if(!v)insert(out,loc);
            return out;
        }
        void reconstruct(Plan &a,int at,vector<int>& terms){
            if(at<0){terms.push_back(~at);return;}
            auto &x=path[at];
            if(x.master<0){
                reconstruct(a,x.a,terms);reconstruct(a,x.b,terms);return;
            }
            vector<int> sub;
            reconstruct(a,x.a,sub);
            terms.push_back(~int(a.gates.size()));
            a.gates.push_back({x.at,move(sub),x.master});
        }
        void run(const vector<Vertex>& tree){
            path.clear();fo=trial.maxN;power=trial.power;
            Bundle root=collect(0,tree);
            for(auto &x:root.options){
                if(x.fan>fo)continue;
                Plan a;a.root.pos=trial.src;
                reconstruct(a,x.trace,a.root.children);
                trial.consider(a,6);
            }
        }
    };
    // Coordinate descent on a candidate with an explicit branch structure.
    // Only reassign a leaf to another branch when the entire resulting
    // circuit segment, including the root driver, benefits.
    void refine(){
        int count=best.gates.size();
        if(!count||count>12||sinks.size()>80)return;
        auto improve=[&](Plan &a,bool fixed){
            double score=evaluate(a,false,fixed);
            if(score>=bestCost-.01)return;
            bestCost=score;
            best=a;
            best.reason=6;
        };
        auto branch=[&](Plan &a,int k)->Node&{return k==count?a.root:a.gates[k];};
        Plan trial=best;
        improve(trial,false);
        for(int i=0;i<count;i++){
            int up=i+1;
            while(up<=count){
                auto &v=branch(best,up).children;
                if(find(v.begin(),v.end(),~i)!=v.end())break;
                up++;
            }
            if(up>count)fail("No parent in trial topology");
            auto parent=branch(best,up).pos;
            Box b;for(int s:best.gates[i].children)b.add(position(s,best));
            Point corner={clamp(parent.x,b.x,b.u),clamp(parent.y,b.y,b.v)};
            auto from=best.gates[i].pos;
            for(Point pos:{parent,corner,(parent+corner)*.5f,(corner+from)*.5f}){
                if(pos.dist(best.gates[i].pos)<.8f)continue;
                trial=best;
                trial.gates[i].pos=pos;
                improve(trial,false);
            }
        }
        for(int p:sinks){
            int at=0;
            for(;at<=count;at++){
                auto &v=branch(best,at).children;
                if(find(v.begin(),v.end(),p)!=v.end())break;
            }
            if(at>count||branch(best,at).children.size()<2)continue;
            float previous=loc(p).dist(branch(best,at).pos);
            int choice=at;
            for(int j=0;j<=count;j++){
                if(j==choice||int(branch(best,j).children.size())>=maxN)continue;
                if(loc(p).dist(branch(best,j).pos)>previous*1.4f+14)continue;
                trial=best;
                erase(branch(trial,choice).children,p);
                branch(trial,j).children.push_back(p);
                double prev=bestCost;
                improve(trial,false);
                if(bestCost<prev)choice=j;
            }
        }
        // Revisit branch sizing with the actual downstream slew sensitivity.
        for(int i=count-1;i>=0;i--){
            trial=best;
            for(int k:relaySet){
                if(k==best.gates[i].master)continue;
                auto &m=lib[k];
                if(worst(best.gates[i].load)>m.ports[1].limit)continue;
                trial.gates[i].master=k;
                improve(trial,true);
            }
        }
    }
    void search(){
        int n=sinks.size();if(!n||n>1024)return;
        for(int p:sinks)if(gate(p).io||port(p).clk)return;
        if(!oldCount&&n<=maxN&&worst(rc[rootId].c)<4.0f)return;
        prepareDriver();
        bestCost=evaluate(best,true);
        double baseline=bestCost;
        if(n<=maxN&&oldCount>0){
            Plan a;a.root={src,sinks};consider(a,1);
        }
        if(n<=32&&(weight>.01f||oldCount>0))splitTrials();
        if(n>2||oldCount>0){
            Frontier dp{*this};
            if(n>2&&n<=96){
                dp.run(steiner(.22f));
                if(n>6&&weight>.08f)dp.run(steiner(.85f));
            }
            int tries=n>6?3:1;
            for(int h=0;h<tries;h++){
                auto tree=route(array{.18f,.68f,.01f}[h]);
                if((h!=1||weight>.05f)&&(n>=4||oldCount))dp.run(tree);
                for(float limit:{10.f,16.f,24.f,34.f}){
                    float stem=clamp(port(d).limit*.25f,6.f,19.f);
                    int fo=min(maxN,int(limit*1.2f));
                    Plan a;a.root.pos=src;
                    a.root.children=combine(0,tree,a,limit,fo,stem).terms;
                    consider(a,3+h);
                }
            }
        }
        refine();
        if(bestCost>baseline-(.05f*power+.03f))best.reason=0;
    }
    void install(vector<unsigned char>& erased){
        auto &root=net[rootId];
        if(best.root.master>=0)centerSwap(owner(d),best.root.master);
        vector<int> del;
        for(int p:root.sinks)if(owner(p)>=nOrig)del.push_back(owner(p));
        while(!del.empty()){
            int i=del.back();del.pop_back();erased[i]=1;
            for(int p:net[pin[inst[i].out()].net].sinks)if(owner(p)>=nOrig)del.push_back(owner(p));
        }
        int begin=inst.size();
        auto translate=[&](vector<int>& v){for(int &p:v)if(p<0)p=inst[begin+(~p)].base;};
        for(auto &n:best.gates){
            translate(n.children);newBuffer(rootId,n.children,n.pos,n.master);
        }
        translate(best.root.children);
        net[rootId].sinks=move(best.root.children);net[rootId].edited=true;
        for(int p:net[rootId].sinks)pin[p].net=rootId;
    }
};
void rebuild(){
    relaySet.clear();bufferOptions.clear();
    for(const char *name:{"BUFx2","BUFx3","BUFx4f","BUFx5","BUFx6f","BUFx8","BUFx10","BUFx12f","BUFx16f","BUFx24"})
        for(const char *vt:{"R","L","SL"})bufferOptions.push_back(mid.at(string(name)+"_ASAP7_75t_"+vt));
    for(const char *name:{"BUFx2","BUFx4","BUFx5","BUFx8","BUFx12","BUFx16f"})
        for(const char *vt:{"R","SL"})relaySet.push_back(mid.at(string(name)+"_ASAP7_75t_"+vt));
    vector<unique_ptr<Candidate>> plans(nOrigNet);
    #pragma omp parallel for schedule(dynamic,64)
    for(int j=0;j<nOrigNet;j++){
        auto &n=net[j];
        if(n.clock||n.unsafe||n.drv<0||gate(n.drv).cell().tie||n.sinks.empty())continue;
        if(!n.edited&&worst(rc[j].c)<4)continue;
        Candidate a(j);a.search();
        if(a.best.reason)plans[j]=make_unique<Candidate>(move(a));
    }
    vector<unsigned char> erased(inst.size(),0);
    array<int,7> changed{};
    for(auto &c:plans)if(c){
        changed[c->best.reason]++;
        c->install(erased);
    }
    erased.resize(inst.size());
    compactTrees(erased);
    logmsg("Tree substitutions: direct ",changed[1]," split ",changed[2]," light ",changed[3],"/",changed[4],"/",changed[5]," DP ",changed[6],", buffers ",inst.size()-nOrig);
    legalize();
    prepareTiming();parasitics();propagate();
}
}
