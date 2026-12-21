#pragma once
#include "buffer.h"

struct Timing {
    RF at={-INF,-INF},slew={0,0},req={INF,INF};
    float slack()const{return min(req[0]-at[0],req[1]-at[1]);}
};
struct Parasitic {
    RF c={0,0};
    float length=0,wireCap=0,slow=0;
};
vector<Timing> sta;
vector<Parasitic> rc;
vector<float> wireDelay;
vector<vector<int>> levels;
vector<int> topo,endpoints,source;
float wireFactor=1.08f;
bool refineSlew=false;
// When wire delay is small compared with the driving transition,
// slew growth is attenuated. For a wire-dominated transition the
// 10%-90% interval approaches twice the Elmore time constant.
inline float wireSlew(float delay){
    if(!refineSlew)return .9f*delay;
    return delay*(.9f+(2.1f-.9f)*clamp((delay-18.f)/28.f,0.f,1.f));
}

struct Summary {
    double tns=0,area=0,leak=0,cap=0,wire=0;
    float wns=0;
    int violated=0,capVio=0,slewVio=0,worstPin=-1;
};

void prepareTiming(){
    sta.assign(pin.size(),Timing{});
    wireDelay.assign(pin.size(),0);
    rc.assign(net.size(),Parasitic{});
    source.assign(pin.size(),-1);
    levels.clear();topo.clear();endpoints.clear();
    vector<int> fanin(inst.size(),0);
    for(auto &n:net)if(n.drv>=0&&!n.unsafe&&!n.clock){
        for(int p:n.sinks){
            int i=owner(p);
            source[p]=n.drv;
            if(!inst[i].cell().seq)fanin[i]++;
        }
    }
    int total=0;
    for(int i=0;i<int(inst.size());i++){
        auto &g=inst[i];auto &m=g.cell();
        if(!m.np())continue;
        if(g.io){
            if(io(i).outputTimed)endpoints.push_back(g.base);
        }else if(m.seq){
            for(int p=g.base;p<g.out();p++){
                auto &q=port(p);
                if(!q.clk)endpoints.push_back(p);
            }
        }
        total++;
        if(!fanin[i])topo.push_back(i);
    }
    size_t start=0;
    int cut=0;
    while(start<size_t(total)){
        // A cyclic combinational component can prevent downstream gates
        // from entering the normal level order. Cut back edges only in
        // the timing graph. Net capacitance and connectivity stay intact.
        if(start==topo.size()){
            vector<unsigned char> color(inst.size(),0);
            struct Frame {int i,p;};
            vector<Frame> stack;
            for(int root=0;root<int(inst.size());root++)if(fanin[root]&&!color[root]){
                stack.push_back({root,inst[root].base});color[root]=1;
                while(!stack.empty()){
                    auto &[i,p]=stack.back();
                    if(p>=inst[i].out()){
                        color[i]=2;stack.pop_back();continue;
                    }
                    int s=p++,d=source[s];if(d<0)continue;
                    int j=owner(d);if(!fanin[j])continue;
                    if(!color[j]){
                        color[j]=1;stack.push_back({j,inst[j].base});
                    }else if(color[j]==1){
                        source[s]=-1;cut++;
                        if(!--fanin[i])topo.push_back(i);
                    }
                }
            }
            if(start==topo.size())fail("Could not levelize residual graph");
        }
        size_t end=topo.size();
        levels.emplace_back(topo.begin()+start,topo.begin()+end);
        while(start<end){
            auto &g=inst[topo[start++]];
            for(int p=g.out();p<g.end();p++){
                int j=pin[p].net;if(j<0)continue;
                for(int s:net[j].sinks)if(source[s]==p&&!gate(s).cell().seq&&!--fanin[owner(s)])topo.push_back(owner(s));
            }
        }
    }
    clockBudgets(topo,endpoints,source);
    logmsg("STA levels ",levels.size(),", endpoints ",endpoints.size(),", timing loop cuts ",cut);
}

void netRC(int j){
    auto &n=net[j];if(n.drv<0||n.clock||n.sinks.empty())return;
    Point src=loc(n.drv);
    auto &r=rc[j];
    r.length=wireFactor*estLength(src,n.sinks);
    // Include short access segments at the terminals. On longer trunks the
    // upper routing layers have slightly smaller R and C.
    r.wireCap=r.length*wireC+.062f*n.sinks.size();
    r.c={r.wireCap,r.wireCap};
    for(int p:n.sinks){
        auto c=port(p).cap;
        if(gate(p).io)c.fill(io(owner(p)).load);
        r.c[0]+=c[0];r.c[1]+=c[1];
    }
    float tot=meanrf(r.c);r.slow=0;
    float maxDist=0;
    for(int p:n.sinks)maxDist=max(maxDist,src.dist(loc(p))*wireFactor);
    float branch=clamp(maxDist/max(r.length,.001f),.05f,1.f);
    for(int p:n.sinks){
        float len=src.dist(loc(p))*wireFactor;
        float downstream=cap(p)+.5f*len*wireC;
        float shared=max(0.f,tot-cap(p)-len*wireC);
        wireDelay[p]=wireR*len*(.74f+.26f/(1.f+.025f*len))*(downstream+shared*branch*.34f);
        r.slow=max(r.slow,wireSlew(wireDelay[p]));
    }
}
void parasitics(){
    #pragma omp parallel for schedule(dynamic,512)
    for(int j=0;j<int(net.size());j++)netRC(j);
}
inline RF loadRF(int p){
    int j=pin[p].net;return j<0?RF{0,0}:rc[j].c;
}
inline Timing inputTiming(int p){
    int d=source[p];
    Timing t;
    if(d<0)return t;
    auto &a=sta[d];float w=wireDelay[p];
    for(int r=0;r<2;r++){
        t.at[r]=a.at[r]+w;
        t.slew[r]=a.slew[r]+wireSlew(w);
    }
    return t;
}
inline Timing outputTiming(int i,const Master& m,int k,RF c,const Timing *inputs){
    auto &g=inst[i];
    Timing result;
    if(g.io){
        auto &a=io(i);
        if(!a.clock&&a.inputTimed)result.at.fill(a.arrival);
        result.slew.fill(a.tran);
        if(a.driver>=0){
            RF delay{};
            for(auto &arc:lib[a.driver].ports.back().arcs)for(int r=0;r<2;r++){
                delay[r]=max(delay[r],arc.delay[r].get(0,c[r])-arc.delay[r].get(0,0));
                result.slew[r]=max(result.slew[r],arc.slew[r].get(0,c[r]));
            }
            for(int r=0;r<2;r++)result.at[r]+=delay[r];
        }
        return result;
    }
    auto &q=m.ports[k];
    for(auto &a:q.arcs){
        if(m.seq){
            for(int r=0;r<2;r++){
                auto [d,t]=a.lookup(r,0,c[r]);
                result.at[r]=max(result.at[r],d);
                result.slew[r]=max(result.slew[r],t);
            }
        }else{
            auto &in=inputs[a.input];
            for(int r=0;r<2;r++){
                int lo=a.sense==0?0:r^(a.sense<0),hi=a.sense==0?1:lo;
                for(int h=lo;h<=hi;h++){
                    float s=min(1600.f,in.slew[h]);
                    auto [d,t]=a.lookup(r,s,c[r]);
                    result.at[r]=max(result.at[r],in.at[h]+d);
                    result.slew[r]=max(result.slew[r],t);
                }
            }
        }
    }
    return result;
}
void forwardCell(int i){
    auto &g=inst[i];auto &m=g.cell();
    if(!m.seq)for(int p=g.base;p<g.out();p++)sta[p]=inputTiming(p);
    for(int p=g.out();p<g.end();p++)
        sta[p]=outputTiming(i,m,p-g.base,loadRF(p),sta.data()+g.base);
}
void reverseCell(int i){
    auto &g=inst[i];auto &m=g.cell();
    for(int p=g.out();p<g.end();p++){
        auto &out=sta[p];int j=pin[p].net;
        if(j<0||net[j].clock||net[j].unsafe)continue;
        for(int s:net[j].sinks)if(source[s]==p)for(int r=0;r<2;r++)
            out.req[r]=min(out.req[r],sta[s].req[r]-wireDelay[s]);
        if(m.seq)continue;
        auto c=rc[j].c;
        for(auto &a:port(p).arcs){
            auto &in=sta[g.base+a.input];
            for(int r=0;r<2;r++){
                int lo=a.sense==0?0:r^(a.sense<0),hi=a.sense==0?1:lo;
                for(int h=lo;h<=hi;h++){
                    float d=a.delay[r].get(min(1600.f,in.slew[h]),c[r]);
                    in.req[h]=min(in.req[h],out.req[r]-d);
                }
            }
        }
    }
}
void endpoint(int p){
    auto &g=gate(p);
    auto &t=sta[p];t=inputTiming(p);
    float req=required[p];
    if(g.io){
        auto &a=io(owner(p));
        t.req.fill(req-a.delay);
    }else{
        auto &q=port(p);
        for(int r=0;r<2;r++)t.req[r]=req-q.check(r,t.slew[r]);
    }
}
void propagate(){
    #pragma omp parallel
    {
        for(auto &l:levels){
            #pragma omp for schedule(dynamic,128)
            for(int k=0;k<int(l.size());k++)forwardCell(l[k]);
        }
        #pragma omp for schedule(static)
        for(int k=0;k<int(endpoints.size());k++)endpoint(endpoints[k]);
        for(int n=int(levels.size())-1;n>=0;n--){
            auto &l=levels[n];
            #pragma omp for schedule(dynamic,128)
            for(int k=0;k<int(l.size());k++)reverseCell(l[k]);
        }
    }
}
Summary reportSTA(string stage){
    Summary s;
    for(int p:endpoints){
        float slack=sta[p].slack();
        if(slack<0){
            s.violated++;
            s.tns+=slack*.001;
            if(slack<s.wns){s.wns=slack;s.worstPin=p;}
        }
    }
    for(auto &g:inst)if(!g.fixed){
        s.leak+=g.cell().leak*1e-9;s.area+=g.cell().w*sy*1e-6;
    }
    for(int j=0;j<int(net.size());j++){
        int p=net[j].drv;
        if(p<0||net[j].clock)continue;
        s.cap+=meanrf(rc[j].c);s.wire+=rc[j].length;
        s.capVio+=worst(rc[j].c)>port(p).limit;
        s.slewVio+=worst(sta[p].slew)>maxTransition;
    }
    if(stage=="metrics"){
        int count=0;
        double sum=0;
        for(int p=0;p<int(pin.size());p++)if(!port(p).out){
            float excess=worst(sta[p].slew)-maxTransition;
            if(excess>0){sum+=excess;count++;}
        }
        logmsg("Receiver violations ",count," excess ",sum*.001," ns");
    }
    logmsg(stage,": TNS ",s.tns," WNS ",s.wns," endpoints ",s.violated," leak ",s.leak," cap ",s.cap*.001," wire ",s.wire*.001," driver violations ",s.capVio,"/",s.slewVio);
    return s;
}
