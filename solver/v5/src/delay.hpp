#pragma once
#include "sta.hpp"
#include "trees.hpp"
#include "legal.hpp"
#include "allocate.hpp"

// Useful skew and min-delay padding in the placed domain. Keep propagated
// clocks physically connected to their original source through positive buffers.
struct Delay {
    Trees &tr;
    Circuit &d;
    STA sta;
    Master *slow=nullptr;
    double step=0;
    Delay(Trees &tr,Library &lib):tr(tr),d(tr.d),sta(d,lib){
        // Choose a low-area delay element by its nominal chain delay.
        double score=0;
        for(auto &[name,m]:d.lib)if(!m.seq&&m.ports.size()==2&&m.func==m.ports[0].name&&m.ports[1].out&&
            !d.forbidden.count(name)&&!lib.arcs[&m][1].empty()){
            auto &a=lib.arcs[&m][1].front();
            double cap=m.ports[0].cap+.55;
            double delay=min(a.delay[0](.008,cap),a.delay[1](.008,cap));
            if(score<delay/m.area())score=delay/m.area(),slow=&m,step=delay;
        }
    }
#include "controls.hpp"
#include "latehold.hpp"
#include "capture.hpp"
    // Construct in reverse order so each new stage owns the previous sink.
    Term chain(vector<Term> sinks,int n,Pt p,bool clk){
        if(n<=0)throw runtime_error("Empty delay chain");
        Term t{-1,-1};
        for(int k=0;k<n;k++){
            int size=(clk&&k==0&&sinks.size()>2)?(sinks.size()>12?4:2):1;
            auto site=p+Pt{(k%5-2)*.9,(k/5-1)*1.4};
            t=tr.buffer(move(sinks),size,site,clk);
            if(size==1)d.cells[t.i].m=slow;
            sinks={t};
        }
        return t;
    }
    void insert(Term t,int n,Pt p,bool clk=false){
        int j=d.cells[t.i].nets[t.p];
        auto u=chain({t},n,p,clk);
        for(auto &x:d.nets[j].pins)if(x.i==t.i&&x.p==t.p){x=u;return;}
        throw runtime_error("Invalid buffer insertion");
    }
    // Late memory controls may be slower than the returning read data.
    // Spend only measured output setup headroom and bound the amount
    // of additional data padding on the early input pins.
    void memorySkew(double limit,double goal){
        int count=0;
        map<int,double> need;
        map<int,vector<double>> hold;
        for(auto e:sta.ends)if(d.cells[e.i].m->block&&e.slack<goal)
            need[e.i]=max(need[e.i],goal-e.slack);
        for(auto e:sta.shorts)if(need.count(e.i))hold[e.i].push_back(e.slack);
        for(auto [i,want]:need){
            auto &c=d.cells[i];
            double budget=limit;
            auto &h=hold[i];
            if(!h.empty())budget=min(budget,h[h.size()/max(2,int(setting("EARLY_QUANTILE",7)))]-setting("MEM_RESERVE",.065));
            int clock=-1;
            for(int k=0;k<int(c.nets.size());k++){
                int j=c.nets[k];if(j<0)continue;
                if(c.m->ports[k].out)budget=min(budget,sta.t[j].slack-.20);
                if(c.m->ports[k].clk)clock=k;
            }
            double lag=min(budget,want);
            if(lag<.055||clock<0)continue;
            Term pin{i,clock};
            int j=c.nets[clock];
            Pt p=d.pos(pin);
            Pt delta=d.pos(d.nets[j].pins.front())-p;
            p+=delta*min(1.,(d.halo+4.)/max(.1,delta.len()));
            int stages=max(1,int(round((lag-.037)/(step*1.14))));
            auto last=tr.buffer({pin},4,p,true);
            auto first=chain({last},stages,p,true);
            for(auto &x:d.nets[j].pins)if(x.i==i&&x.p==clock){x=first;break;}
            count++;
        }
        if(count){d.link();sta.analyze(0);}
        cerr<<"Memory clock adjustments "<<count<<endl;
    }
    void skew(double limit){
        sta.analyze(0);
        map<int,double> request;
        double goal=setting("GOAL",.08);
        if(double m=setting("MEM_DELAY",0))memorySkew(m,setting("MEM_GOAL",.065));
        if(int rounds=setting("LAG_ROUNDS",0)){
            request=ClockBudget(sta).run(rounds,goal,limit);
        }else for(auto e:sta.ends){
            auto &c=d.cells[e.i];
            if(c.io||c.m->block||!c.m->seq||e.slack>=goal)continue;
            request[e.i]=max(request[e.i],min(limit,goal-e.slack));
        }
        int before=d.logic.size();
        int num=d.nets.size();
        for(int j=0;j<num;j++)if(d.nets[j].clk){
            auto v=d.nets[j].pins;
            map<int,vector<Term>> groups;
            vector<Term> keep{v.at(0)};
            for(int k=1;k<int(v.size());k++){
                auto t=v[k];
                if(!request.count(t.i)){keep.push_back(t);continue;}
                int stride=setting("QUANT",4);
                int stages=max(1,int(ceil((request[t.i]-.02)/(step*stride))))*stride;
                groups[stages].push_back(t);
            }
            if(groups.empty())continue;
            for(auto &[n,g]:groups){
                Pt p=tr.median(g);
                keep.push_back(chain(g,n,p,true));
            }
            d.nets[j].pins=move(keep);
        }
        d.link();
        cerr<<"Delayed clocks "<<request.size()<<" cells "<<d.logic.size()-before<<" using "<<slow->name<<endl;
    }
    Term target(Endpoint e){
        Term t{e.i,e.pin};
        return d.port(t).clk?Term{-1,-1}:t;
    }
    // Pick shared min-delay insertion sites on short paths. Count each
    // endpoint pin only once, even when both transitions are short.
    // Re-run timing before handling any uncovered sinks individually.
    bool cover(double limit,double reserve){
        using Pin=pair<int,int>;
        struct Option { Pin site; int amount,depth; };
        struct Path { Pin end; int need; vector<Option> options; };
        vector<Path> paths;
        set<Pin> seen;
        map<Pin,vector<int>> incident;
        double margin=setting("COMMON_RESERVE",.075);
        int fan=setting("SHARE_NET",6);
        for(auto e:sta.shorts){
            double targetHold=limit;
            if(setting("END_GUARDS",0)){
                if(e.slack>=max({limit,setting("CROSS_HOLD",0.),setting("CAPTURE_HOLD",0.)}))break;
                targetHold=d.cells[e.i].m->block?setting("CAPTURE_HOLD",limit):setting("CROSS_HOLD",limit);
                if(e.slack>=targetHold)continue;
            }else if(e.slack>=limit)break;
            if(d.cells[e.i].io)continue;
            Term t=target(e);Pin end={t.i,t.p};
            if(t.i<0||!seen.insert(end).second)continue;
            int x=e.j*2+e.p;
            Path path{end,0,{}};
            double bound=targetHold;
            for(int depth=0;depth<48&&x>=0;depth++){
                auto out=d.nets[x/2].pins.front();auto &c=d.cells[out.i];
                if(c.m->seq&&out.i==e.i)bound=setting("SELF",.111);
                double slack=sta.pinSlack[t.i][t.p]-reserve-margin;
                if(slack>step*1.65)
                    path.options.push_back({{t.i,t.p},int(slack/(step*1.65)),depth});
                // The negative site ID denotes a whole fanout tree.
                // Require enough slack on every branch, including those
                // that did not initiate a hold request.
                auto &net=d.nets[x/2];
                if(fan>=2&&int(net.pins.size())>fan&&!net.clk&&
                   (c.io||(c.m->ports.size()==2&&!c.m->seq))){
                    double spare=sta.t[x/2].slack-reserve-margin-.08;
                    if(spare>step*1.65)
                        path.options.push_back({{-1,x/2},int(spare/(step*1.65)),depth});
                }
                if(c.io||c.m->seq||net.clk)break;
                x=sta.t[x/2].early[x%2].prev;
                if(x<0)break;
                auto it=find(c.nets.begin(),c.nets.end(),x/2);
                if(it==c.nets.end())break;
                t={out.i,int(it-c.nets.begin())};
            }
            if(bound<=e.slack||path.options.empty())continue;
            path.need=ceil((bound-e.slack)/step);
            for(auto &opt:path.options)incident[opt.site].push_back(paths.size());
            paths.push_back(move(path));
        }
        // Prefer large savings with few intervening gates. Suppress
        // serial pads on already covered paths until the next STA update.
        vector<tuple<double,Pin,int>> priority;
        int minimum=setting("COMMON_FO",3);
        for(auto &[key,list]:incident){
            bool group=key.first<0;
            if(int(list.size())<(group?fan:minimum))continue;
            int depth=0,amount=INT_MAX;
            for(int i:list){
                auto &p=paths[i];amount=min(amount,p.need);
                for(auto &opt:p.options)if(opt.site==key){
                    depth+=opt.depth;amount=min(amount,opt.amount);break;
                }
            }
            double score=(list.size()-1)*amount/(1.+.15*depth/list.size());
            priority.emplace_back(group?-.7*score:-score,key,amount);
        }
        sort(priority.begin(),priority.end());
        vector<bool> hit(paths.size());
        int sites=0,covered=0,count=0;
        for(auto &[score,pin,n]:priority){
            auto &list=incident[pin];
            if(any_of(list.begin(),list.end(),[&](int i){return hit[i];}))continue;
            for(int i:list)hit[i]=true;
            if(pin.first>=0){
                Term t{pin.first,pin.second};
                insert(t,n,d.pos(t));count+=n;
            }else{
                int j=pin.second;
                auto &v=d.nets[j].pins;
                auto src=v.front();
                vector<Term> loads(v.begin()+1,v.end());
                double cap=sta.t[j].cap;
                int drive=cap>115?8:cap>54?4:cap>25?2:1;
                Pt p=d.core.clip(d.pos(src));
                auto t=tr.buffer(loads,drive,p);
                if(n>1)t=chain({t},n-1,p,false);
                d.nets[j].pins={src,t};count+=n;
            }
            sites++;covered+=list.size();
        }
        if(!sites)return false;
        tr.rename();d.link();
        cerr<<"Shared delay "<<count<<" pads at "<<sites<<" sites covering "<<covered<<" pins"<<endl;
        return true;
    }
    int leaf(int i){
        auto &c=d.cells[i];
        for(int p=0;p<int(c.nets.size());p++)if(c.m->ports[p].clk&&!c.m->ports[p].out)
            return c.nets[p];
        return -1;
    }
    // Only charge non-common clock wires. A local gate on one arm
    // of a RAM read can leave the capturing registers very sensitive
    // to the distribution of RC on that arm.
    double gatedRead(int a,int b,double bound,double limit){
        auto path=[&](int j){
            vector<int> v;
            for(int s=2*j;s>=0&&d.nets[s/2].clk&&v.size()<80;s=sta.t[s/2].late[s%2].prev)
                v.push_back(s/2);
            return v;
        };
        auto x=path(a),y=path(b);
        while(!x.empty()&&!y.empty()&&x.back()==y.back()){
            x.pop_back();y.pop_back();
        }
        double uncertainty=0;
        bool gated=false;
        for(auto v:{&x,&y})for(int j:*v){
            auto &c=d.cells[d.nets[j].pins.front().i];
            if(!c.io&&c.m->seq)gated=true;
            uncertainty+=sta.t[j].wire;
        }
        return gated?min(limit,bound+1.15*uncertainty):bound;
    }
    // A short data path can lie on a long fanout tree. Recheck these
    // endpoints after detailed placement. Add one delay at a free site
    // near the sink only when the two clocks split above the leaf parent.
    void remote(Legal &l,double floor,double span){
        if(!slow)return;
        sta.analyze(-1);
        TimingGuard guard;
        guard.record(sta,.16,.14,.003,.002);
        double memory=setting("RAM_HOLD",0.);
        int start=d.cells.size(),first=d.nets.size(),serial=tr.next;
        vector<tuple<int,int,Term>> undo;
        set<pair<int,int>> seen;
        for(auto e:sta.shorts){
            if(e.slack>=max(floor,memory))break;
            auto &n=d.nets[e.j];
            auto &time=sta.t[e.j];
            if(n.clk||time.slack<.2||d.cells[e.i].io)continue;
            Term t=target(e);
            int src=n.pins[0].i;
            if(d.cells[e.i].m->block){
                // The delay of a long RAM control tree can be greatly
                // overestimated by lumped loading. Pad the repeater input
                // once for the entire tree when the logic is shallow.
                if(time.len<600||e.slack>=min(memory,.12+.00020*time.len))continue;
                auto &c=d.cells[src];
                if(c.io||c.m->seq||c.m->ports.size()!=2||c.m->func!=c.m->ports[0].name)continue;
                int x=2*e.j+e.p;
                for(int k=0;k<3&&x>=0;k++){
                    auto &cell=d.cells[d.nets[x/2].pins.front().i];
                    if(cell.io||cell.m->seq)break;
                    x=sta.t[x/2].early[x%2].prev;
                }
                if(x<0)continue;
                auto &launch=d.cells[d.nets[x/2].pins.front().i];
                if(launch.io||!launch.m->seq||launch.m->block)continue;
                t={src,0};
                if(c.nets[0]<0||d.nets[c.nets[0]].clk||sta.pinSlack[src][0]<.22)continue;
            }else{
                if(e.slack>=floor||time.len<span)continue;
                auto reg=[&](int i){
                    auto &c=d.cells[i];
                    return !c.io&&c.m->seq&&!c.m->block;
                };
                if(src==e.i||!reg(src)||!reg(e.i))continue;
                int a=leaf(src),b=leaf(e.i);
                if(a<0||b<0||a==b)continue;
                int pa=sta.t[a].late[0].prev,pb=sta.t[b].late[0].prev;
                if(pa>=0&&pb>=0&&pa/2==pb/2)continue;
            }
            if(t.i<0||!seen.emplace(t.i,t.p).second)continue;
            Pt r=d.pos(t);
            int i=d.cells.size();
            auto [x,y]=l.vacancy(i,slow,r,6.);
            if(x<0)continue;
            int net=d.cells[t.i].nets[t.p];
            auto &pins=d.nets[net].pins;
            for(int k=1;k<int(pins.size());k++)if(pins[k].i==t.i&&pins[k].p==t.p){
                undo.emplace_back(net,k,t);
                insert(t,1,r);
                l.assign(i,x,y,0);
                break;
            }
        }
        if(undo.empty())return;
        d.link();
        sta.analyze(-1);
        if(!guard.accepts(sta)){
            for(int i=start;i<int(d.cells.size());i++)fill_n(&l.occ[l.y[i]][l.x[i]],l.w[i],-1);
            for(auto [j,k,t]:undo)d.nets[j].pins[k]=t;
            d.cells.resize(start);d.nets.resize(first);
            d.logic.resize(d.logic.size()-undo.size());
            tr.next=serial;
            d.link();
        }
        cerr<<"Remote hold pads "<<d.cells.size()-start<<"/"<<undo.size()<<endl;
        d.report("refined");
    }
    // Trace back from a hold endpoint until a branch with sufficient
    // setup headroom is available. Never pad through a sequential boundary.
    void repair(int passes){
        sta.globalTree=setting("GLOBAL_TREE",0);
        double stress=setting("SKEW_GUARD",0.);
        sta.earlyRC=setting("EARLY_RC",0);
        double limit=setting("PADHOLD",.154),reserve=setting("RESERVE",.065);
        int before=d.logic.size();
        for(int pass=0;pass<setting("COMMON_ROUNDS",2);pass++){
            sta.analyze(-1);
            if(!cover(limit,reserve))break;
        }
        // Wire RC errors on a common clock path cancel. Add separate
        // guards when the two clock pins are on different subtrees.
        const double cross=setting("CROSS_HOLD",0);
        const double inlet=setting("INLET_HOLD",0);
        const double mem=setting("CAPTURE_HOLD",0);
        const double adjacent=setting("SIBLING_HOLD",0);
        const double read=setting("GATED_READ",0);
        // Lumped load overestimates minimum delay when a direct
        // register path can see only a short branch of a long tree.
        // Budget extra uncertainty when the clocks diverge as well.
        const double lengthMargin=setting("WIRE_HOLD",0.);
        const double maxExtra=lengthMargin>0?.05:0.;
        // The first sweep stretches propagated skew. Recheck at the
        // unperturbed clock arrivals before ending the repair.
        sta.holdScale=stress;
        for(int pass=0;pass<passes;pass++){
            if(pass>=passes-5)sta.holdScale=0;
            sta.analyze(0);
            map<pair<int,int>,int> add;
            for(auto e:sta.shorts){
                double skewed=setting("LATE_HOLD",.185);
                if(e.slack>=max({limit,skewed,cross+maxExtra,adjacent,mem,inlet,read,setting("DIRECT_HOLD",limit)}))break;
                if(d.cells[e.i].io)continue;
                int x=2*e.j+e.p;
                bool loop=false,primary=false;
                while(x>=0){
                    auto driver=d.nets[x/2].pins.front().i;
                    if(d.cells[driver].io){primary=true;x=-1;break;}
                    if(d.cells[driver].m->seq){loop=driver==e.i;break;}
                    x=sta.t[x/2].early[x%2].prev;
                }
                double bound=loop?setting("SELF",.111):limit;
                if(!loop&&x==2*e.j+e.p&&d.cells[d.nets[e.j].pins[0].i].m->seq)
                    bound=max(bound,setting("DIRECT_HOLD",limit));
                if(!loop&&cross>0&&x>=0){
                    int a=leaf(d.nets[x/2].pins.front().i),b=leaf(e.i);
                    if(a>=0&&b>=0&&a!=b){
                        int pa=sta.t[a].late[0].prev,pb=sta.t[b].late[0].prev;
                        bool siblings=pa>=0&&pb>=0&&pa/2==pb/2;
                        double extra=0.;
                        if(!siblings&&lengthMargin>0&&x==2*e.j+e.p)
                            extra=clamp(lengthMargin*(sta.t[e.j].len-225.),0.,maxExtra);
                        bound=max(bound,siblings?adjacent:cross+extra);
                        if(read>bound&&d.cells[d.nets[x/2].pins.front().i].m->block)
                            bound=max(bound,gatedRead(a,b,bound,read));
                    }
                }
                if(!loop){
                    auto &c=d.cells[e.i];
                    for(int k=0;k<int(c.nets.size());k++)if(c.nets[k]>=0&&c.m->ports[k].clk&&
                        sta.t[c.nets[k]].late[0].a>setting("LATE_CLOCK",.25))bound=max(bound,skewed);
                }
                if(d.cells[e.i].m->block)bound=max(bound,mem);
                if(primary)bound=max(bound,inlet);
                if(e.slack>=bound)continue;
                double need=bound-e.slack;
                Term t=target(e),best{-1,-1};int s=2*e.j+e.p;
                double avail=0;
                for(int k=0;s>=0&&t.i>=0&&k<80;k++){
                    double budget=sta.pinSlack[t.i][t.p]-reserve;
                    if(budget>avail){best=t;avail=budget;}
                    if(avail>=need*1.22)break;
                    auto out=d.nets[s/2].pins[0];auto &c=d.cells[out.i];
                    if(c.io||c.m->seq)break;
                    int prev=sta.t[s/2].early[s%2].prev;
                    if(prev<0)break;
                    int a=find(c.nets.begin(),c.nets.end(),prev/2)-c.nets.begin();
                    if(a>=int(c.nets.size()))break;
                    s=prev;t={out.i,a};
                }
                if(avail<step*1.15)continue;
                int amount=min(int(avail/step/1.15),int(ceil(need/step)));
                auto &pad=add[{best.i,best.p}];pad=max(pad,amount);
            }
            if(add.empty()){
                if(!sta.holdScale)break;
                sta.holdScale=0;continue;
            }
            int n=0;
            for(auto [key,x]:add){
                Term t{key.first,key.second};n+=x;
                insert(t,x,d.pos(t));
            }
            cerr<<"Min delay pass "<<pass<<" pads "<<n<<" on "<<add.size()<<" pins"<<endl;
            d.link();
        }
        sta.earlyRC=0;sta.holdScale=0;sta.globalTree=0;
        cerr<<"Total min delay "<<d.logic.size()-before<<" area "<<d.area()<<endl;
    }
};
