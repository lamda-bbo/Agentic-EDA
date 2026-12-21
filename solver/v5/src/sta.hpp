#pragma once
#include "circuit.hpp"
// NLDM screening timer. Delays in ns, C in fF, R in kOhm.
// Uses separate transitions for min/max, with a lumped wire model before routing.
struct Table {
    vector<float>a,b,t;
    void read(istream &is){
        int n,m;is>>n>>m;
        a.resize(n);b.resize(m);t.resize(n*m);
        for(auto *v:{&a,&b,&t})for(auto &q:*v)is>>q;
    }
    static int index(const vector<float>&a,double &x){
        if(a.size()<=1){x=0;return 0;}
        int i=a.size()-2;
        while(i&&a[i]>x)i--;
        x=(x-a[i])/(a[i+1]-a[i]);return i;
    }
    double operator()(double x,double y)const{
        if(t.empty())return 0;
        int i=index(a,x),j=index(b,y);
        int k=i*b.size()+j,l=k+(a.size()>1?b.size():0),h=b.size()>1;
        return (1-x)*((1-y)*t[k]+y*t[k+h])+x*((1-y)*t[l]+y*t[l+h]);
    }
};
struct Arc {
    int input,sense;
    bool edge,control=false;
    Table delay[2],slew[2];
};
struct Library {
    map<Master*,vector<vector<Arc>>> arcs,setup,hold;
    bool readControls(Circuit &d){
        ifstream is("controls");
        if(!is||is.peek()==EOF)return false;
        read(d,is);
        return true;
    }
    void read(Circuit&d,istream &is){
        for(auto &[name,m]:d.lib)for(auto ptr:{&arcs,&setup,&hold})(*ptr)[&m].resize(m.ports.size());
        string m,to,from,type,sense;
        while(is>>m>>to>>from>>type>>sense){
            Master *c=&d.lib.at(m);
            Arc arc;
            arc.input=c->find(from);
            arc.sense=sense=="positive_unate"?1:sense=="negative_unate"?-1:0;
            arc.control=type=="setup_recovery"||type=="hold_removal";
            arc.edge=type=="rising_edge"||type=="falling_edge";
            auto target=type.find("setup")==0?&setup:type.find("hold")==0?&hold:&arcs;
            for(auto &t:arc.delay)t.read(is);
            if(target==&arcs)for(auto &t:arc.slew)t.read(is);
            for(int p=0;p<(int)c->ports.size();p++){
                auto &n=c->ports[p].name;
                if(n==to||n.substr(0,n.find('['))==to)(*target)[c][p].push_back(arc);
            }
        }
    }
};
struct Time {
    double a=-1e6,s=.01;
    int prev=-1;
};
struct TimingNet {
    double cap=0,len=0,wire=0,slack=1e6,hslack=1e6;
    Time late[2],early[2];
    double setup[2]={1e6,1e6},hold[2]={1e6,1e6};
    bool known=false;
    TimingNet(){early[0].a=early[1].a=1e6;}
};
struct Endpoint {
    double slack;
    int j,p,i,pin;
    bool operator<(const Endpoint&b)const{return slack<b.slack;}
};
struct STA {
    Circuit &d;
    Library &models;
    vector<TimingNet> t;
    vector<int> order;
    vector<Endpoint> ends,shorts;
    double earlyRC=0,logicFO=0;
    double wirecap=setting("CAP",.172),wireR=setting("R",.0025);
    double globalTree=0,localTree=0;
    double launch=0,ioFraction=setting("IO_LATENCY",0.);
    bool ideal=false;
    vector<double> skew;
    // Stress only the hold check on unusually early and late branches.
    // On a feedback path equal launch and capture offsets cancel.
    double holdScale=0,clockCenter=0;
    double guardClock(double a)const{
        return clamp(holdScale*(a-clockCenter),-.09,.09);
    }
    vector<vector<double>> pinSlack;
    // Optional post-route data. Keep driver arrivals separate from sink
    // interconnect delays when actual branch geometry is available.
    struct Parasitic {double length=0,cap=-1;};
    vector<Parasitic> parasitic;
    vector<vector<double>> elmore;
    Time atPin(int i,int k,int p,bool early=false)const{
        auto &net=t[d.cells[i].nets[k]];
        Time v=early?net.early[p]:net.late[p];
        if(!elmore.empty()){
            double delay=elmore[i][k];
            v.a+=early?.72*delay:delay;
            v.s=hypot(v.s,(early?.75:1.12)*delay);
        }
        return v;
    }
    STA(Circuit &d,Library &models):d(d),models(models){}
    void visit(int j){
        if(j<0||t[j].known||d.nets[j].pins.empty())return;
        t[j].known=true;
        auto source=d.nets[j].pins.front();
        auto &c=d.cells[source.i];
        if(!c.io)for(auto &a:models.arcs[c.m][source.p])visit(c.nets[a.input]);
        order.push_back(j);
    }
    void load(int j){
        auto &n=d.nets[j];
        auto &m=t[j];
        if(!parasitic.empty()&&parasitic[j].cap>=0){
            m.cap=parasitic[j].cap;m.len=parasitic[j].length;
            return;
        }
        for(int k=1;k<(int)n.pins.size();k++)m.cap+=d.port(n.pins[k]).cap;
        if(ideal&&n.clk){m.cap=0;return;}
        if(!wirecap&&!wireR){
            m.cap=min(setting("IDEAL_CAP",10.),m.cap+.17*n.pins.size());
            if(logicFO>0&&!n.clk)m.wire=logicFO*log2(max(1.,(n.pins.size()-1)/5.));
            return;
        }
        double w=0;
        for(auto [a,b]:d.mst(n.pins))w+=(d.pos(n.pins[a])-d.pos(n.pins[b])).len();
        m.len=w*.89+.14*d.bounds(j).hp();
        double c=m.len*wirecap+.17*n.pins.size();
        m.wire=(m.cap+.5*c)*min(d.bounds(j).hp(),m.len)*wireR*.001*.68;
        if(n.clk){m.wire*=setting("CLOCKR",.6);c*=setting("CLOCKC",.84);}
        else if(n.pins.size()>2){
            // Long trees route on upper metals and only the common
            // trunk sees the full load. On compact, heavily loaded
            // trees a far receiver may see substantially more delay.
            if(globalTree>0){
                double f=globalTree*clamp((m.len-700.)/650.,0.,1.);
                m.wire*=1-.91*f;
                c*=1-.27*f;
            }
            if(localTree>0){
                double f=localTree*clamp((m.cap+c-92)/135.,0.,1.)*clamp((700.-m.len)/235.,0.,1.);
                m.wire*=1+f;
            }
        }
        m.cap+=c;if(!wirecap)m.cap=min(10.,m.cap);
    }
    void forward(int j){
        auto &n=d.nets[j];
        auto &m=t[j];auto out=n.pins[0];
        auto &c=d.cells[out.i];
        if(c.io||(ideal&&n.clk)){
            for(int p:{0,1}){
                double when=n.clk?0:launch+c.delay;
                m.late[p].a=when+m.wire;m.early[p].a=(n.clk?0:launch+c.minDelay)+m.wire*.65;
                m.early[p].s=m.late[p].s=.002+m.wire*.62;
            }
            return;
        }
        // During early-path repair, allow a nearby receiver to see less
        // wire capacitance than the lumped estimate on long data trees.
        double earlyCap=m.cap*.88,earlyWire=m.wire;
        if(earlyRC>0&&!n.clk){
            double drop=earlyRC*clamp((m.len-12.)/100.,0.,1.);
            earlyCap-=min(.45*m.cap,drop*wirecap*m.len);
            earlyWire*=1-drop;
        }
        for(auto &a:models.arcs[c.m][out.p]){
            int x=c.nets[a.input];if(x<0)continue;
            for(int p:{0,1})for(int q:{0,1}){
                if(a.edge?q!=0:a.sense&&(q==p)!=(a.sense>0))continue;
                auto src=atPin(out.i,a.input,q),es=atPin(out.i,a.input,q,true);
                double offset=skew.empty()||!a.edge?0:skew[out.i];
                double arrival=src.a+offset+a.delay[p](src.s,m.cap)+m.wire;
                if(arrival>m.late[p].a&&src.a>-1e4){
                    m.late[p]={arrival,max(.001,a.slew[p](src.s,m.cap))+m.wire*.45,2*x+q};
                }
                double early=es.a+offset+a.delay[p](es.s,earlyCap)+earlyWire*.65;
                if(holdScale&&a.edge&&!n.clk)early+=guardClock(src.a);
                if(early<m.early[p].a&&es.a<1e4){
                    m.early[p]={early,max(.001,a.slew[p](es.s,earlyCap))+earlyWire*.3,2*x+q};
                }
            }
        }
    }
    void check(int i){
        Cell &c=d.cells[i];
        for(int k=0;k<(int)c.nets.size();k++){
            int j=c.nets[k];if(j<0||c.m->ports[k].out)continue;
            for(int p:{0,1}){
                auto &m=t[j];auto s=atPin(i,k,p),e=atPin(i,k,p,true);
                double slack=1e6,hslack=1e6;
                if(c.io){
                    slack=launch+d.period-c.delay-s.a;
                    hslack=e.a-launch+c.minDelay;
                }else{
                    for(auto &a:models.setup[c.m][k]){
                        if(a.control&&a.delay[p].t.empty())continue;
                        int q=c.nets[a.input];if(q<0||!d.nets[q].clk)continue;
                        auto ck=atPin(i,a.input,0);if(!skew.empty())ck.a+=skew[i];
                        slack=min(slack,ck.a+d.period-a.delay[p](s.s,ck.s)-s.a);
                    }
                    for(auto &a:models.hold[c.m][k]){
                        if(a.control&&a.delay[p].t.empty())continue;
                        int q=c.nets[a.input];if(q<0||!d.nets[q].clk)continue;
                        auto ck=atPin(i,a.input,0);if(!skew.empty())ck.a+=skew[i];
                        if(holdScale)ck.a+=guardClock(ck.a);
                        hslack=min(hslack,e.a-ck.a-a.delay[p](e.s,ck.s));
                    }
                }
                if(slack<1e4)ends.push_back({slack,j,p,i,k});
                if(hslack<1e4)shorts.push_back({hslack,j,p,i,k});
                m.setup[p]=min(m.setup[p],slack);m.hold[p]=min(m.hold[p],hslack);
                pinSlack[i][k]=min(pinSlack[i][k],slack);
                m.slack=min(m.slack,slack);m.hslack=min(m.hslack,hslack);
            }
        }
    }
    void propagate(int j){
        auto out=d.nets[j].pins[0];auto &c=d.cells[out.i];if(c.io)return;
        for(auto &a:models.arcs[c.m][out.p]){
            int x=c.nets[a.input];if(x<0||a.edge)continue;
            auto &u=t[x],&v=t[j];
            for(int p:{0,1})for(int q:{0,1}){
                if(a.sense&&(q==p)!=(a.sense>0))continue;
                auto src=atPin(out.i,a.input,q),es=atPin(out.i,a.input,q,true);
                double arrival=src.a+a.delay[p](src.s,v.cap)+v.wire;
                double early=es.a+a.delay[p](es.s,v.cap*.88)+v.wire*.65;
                double ss=v.setup[p]+max(0.,v.late[p].a-arrival);
                double hs=v.hold[p]+max(0.,early-v.early[p].a);
                pinSlack[out.i][a.input]=min(pinSlack[out.i][a.input],ss);
                u.setup[q]=min(u.setup[q],ss);u.hold[q]=min(u.hold[q],hs);
                u.slack=min(u.slack,ss);u.hslack=min(u.hslack,hs);
            }
        }
    }
    void path(Endpoint e,bool early){
        cerr<<"  "<<(early?"hold":"setup")<<" "<<e.slack<<" to "<<d.cells[e.i].name<<"\n";
        int s=e.j*2+e.p;
        for(int k=0;s>=0&&k<80;k++){
            int j=s/2;auto &m=t[j];auto &n=d.nets[j];auto &c=d.cells[n.pins.front().i];
            auto q=early?m.early[s%2]:m.late[s%2];
            cerr<<"   "<<q.a<<" "<<(s%2?'F':'R')<<" "<<q.s<<" "<<int(m.cap)<<"f "<<int(m.len)<<"u "<<n.pins.size()-1<<" "<<c.m->name<<" "<<c.name<<" "<<n.name<<"\n";
            s=q.prev;
        }
    }
    void analyze(int verbose=0){
        pinSlack.resize(d.cells.size());
        for(int i=0;i<int(d.cells.size());i++)pinSlack[i].assign(d.cells[i].nets.size(),1e6);
        order.clear();t.assign(d.nets.size(),TimingNet{});ends.clear();shorts.clear();
        for(int j=0;j<(int)t.size();j++)if(d.nets[j].clk)visit(j);
        double sum=0,mn=1e9,mx=-1e9;int cnt=0;
        int clockCount=order.size();
        for(int j:order){
            load(j);forward(j);
            for(int p:{0,1})t[j].early[p]=t[j].late[p];
            for(auto p:d.nets[j].pins)if(d.cells[p.i].m->seq&&!d.port(p).out){
                double l=atPin(p.i,p.p,0).a;sum+=l;cnt++;mn=min(mn,l);mx=max(mx,l);
            }
        }
        clockCenter=sum/max(cnt,1);
        launch=ioFraction*sum/max(cnt,1);
        for(int j=0;j<(int)t.size();j++)visit(j);
        for(int k=clockCount;k<(int)order.size();k++){int j=order[k];load(j);forward(j);}
        for(int i=0;i<(int)d.cells.size();i++)if(d.cells[i].m->seq||d.cells[i].io)check(i);
        for(auto it=order.rbegin();it!=order.rend();it++)propagate(*it);
        sort(ends.begin(),ends.end());sort(shorts.begin(),shorts.end());
        if(verbose>=0){
            int fail=0;double tns=0;
            for(auto e:ends)if(e.slack<0){tns+=e.slack;fail++;}
            cerr<<setprecision(3)<<"STA clock "<<mn<<"/"<<launch<<"/"<<mx<<" endpoints "<<ends.size()<<" setup "<<(ends.empty()?0:ends[0].slack)<<" tns "<<tns<<" failing "<<fail<<" hold "<<(shorts.empty()?0:shorts[0].slack)<<"\n";
            for(int i=0;i<min(verbose,(int)ends.size());i++)path(ends[i],false);
            if(verbose&&!shorts.empty())path(shorts[0],true);
        }
    }
};

// Guard setup and hold on the actual sink, not the name of its incoming
// net. The latter may be shared, resized, or removed by a timing edit.
// Only allow the specified regression on paths already below a target.
struct TimingGuard {
    vector<int> offset;
    vector<double> early,late;
    int key(const Endpoint &e)const{return offset[e.i]+2*e.pin+e.p;}
    void record(const STA &sta,double setup,double hold,double setupLoss,double holdLoss){
        offset.assign(1,0);
        for(auto &c:sta.d.cells)offset.push_back(offset.back()+2*c.nets.size());
        early.assign(offset.back(),hold);
        late.assign(offset.back(),setup);
        for(auto e:sta.shorts)early[key(e)]=min(early[key(e)],e.slack-holdLoss);
        for(auto e:sta.ends)late[key(e)]=min(late[key(e)],e.slack-setupLoss);
    }
    bool accepts(const STA &sta)const{
        for(auto e:sta.shorts)if(e.slack<early[key(e)])return false;
        for(auto e:sta.ends)if(e.slack<late[key(e)])return false;
        return true;
    }
};
