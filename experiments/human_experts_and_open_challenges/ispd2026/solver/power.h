#pragma once
#include "sta.h"

struct Activity {
    float duty=.5f,density=.1f;
};
vector<Activity> activity;

Activity inputActivity(int p){
    if(port(p).clk)return {.5f,2};
    int d=source[p];if(d<0)return {};
    return activity[d];
}
Activity gateActivity(int p){
    auto &g=gate(p);auto &m=g.cell();
    auto &q=port(p);
    if(m.macro)return {};
    if(m.seq){
        int d=m.index("D");
        if(d<0)return {};
        auto a=inputActivity(g.base+d);
        int scan=m.index("SE"),s=m.index("SI");
        if(scan>=0&&s>=0){
            auto control=inputActivity(g.base+scan),v=inputActivity(g.base+s);
            a.density=(1-control.duty)*a.density+control.duty*v.density+control.density*(a.duty+v.duty-2*a.duty*v.duty);
            a.duty=(1-control.duty)*a.duty+control.duty*v.duty;
        }
        if(q.name=="QN")a.duty=1-a.duty;
        a.density=min(a.density,1.f);
        return a;
    }
    if(q.truth.empty())return {};
    if(!m.ni)return {float(q.truth[0]),0};
    if(m.ni==1){
        Activity a=inputActivity(g.base);
        if(q.truth[0])a.duty=1-a.duty;
        return a;
    }
    if(m.ni<0||m.ni>9)fail("Unsupported activity-model input count");
    float wt[512];Activity in[9];
    wt[0]=1;
    for(int j=0;j<m.ni;j++){
        in[j]=inputActivity(g.base+j);
        for(int k=0;k<(1<<j);k++){
            wt[k+(1<<j)]=wt[k]*in[j].duty;
            wt[k]-=wt[k+(1<<j)];
        }
    }
    int n=1<<m.ni;
    float duty=0,density=0;
    for(int j=0;j<=m.ni;j++){
        float prob=0;auto t=q.truth.data()+n*j;
        for(int k=0;k<n;k++)prob+=wt[k]*t[k];
        if(j) density+=prob*in[j-1].density;
        else duty=prob;
    }
    return {clamp(duty,0.f,1.f),max(0.f,density)};
}

void computeActivity(int passes){
    activity.assign(pin.size(),Activity{});
    vector<int> seq;
    for(int i:topo)if(inst[i].cell().seq)seq.push_back(i);
    vector<Activity> next(seq.size());
    #pragma omp parallel
    {
        for(int it=0;it<passes;it++){
            // Clocked outputs sample all data inputs before starting the
            // next combinational evaluation.
            #pragma omp for schedule(static)
            for(int k=0;k<int(seq.size());k++){
                auto &g=inst[seq[k]];
                if(!g.cell().macro&&g.out()<g.end())next[k]=gateActivity(g.out());
            }
            #pragma omp for schedule(static)
            for(int k=0;k<int(seq.size());k++){
                auto &g=inst[seq[k]];
                if(g.cell().macro||g.out()>=g.end())continue;
                auto &a=activity[g.out()];
                a.duty=.35f*a.duty+.65f*next[k].duty;
                a.density=.35f*a.density+.65f*next[k].density;
            }
            for(auto &lv:levels){
                #pragma omp for schedule(dynamic,256)
                for(int k=0;k<int(lv.size());k++){
                    auto &g=inst[lv[k]];
                    if(!g.cell().seq)for(int p=g.out();p<g.end();p++){
                        auto a=gateActivity(p);
                        a.density=min(a.density,period/max(1.f,meanrf(sta[p].slew)));
                        activity[p]=a;
                    }
                }
            }
        }
        #pragma omp for schedule(static)
        for(int p=0;p<int(pin.size());p++)if(!port(p).out)activity[p]=inputActivity(p);
    }
}
double reportPower(bool print=true){
    double comb=0,seq=0,clk=0,buf=0,sw=0,wire=0,sum=0,maxDensity=0;
    for(int i:topo){
        auto &g=inst[i];auto &m=g.cell();
        if(m.macro||g.io)continue;
        float avg=0;
        for(int p=g.base;p<g.out();p++){
            auto &q=port(p);
            float a=activity[p].density;
            float t=meanrf(sta[p].slew);
            avg+=t;
            double e=(q.energy+q.slope*max(0.f,t-15))*a;
            if(q.clk)clk+=e;
            else if(m.seq)seq+=e;
            else comb+=e;
        }
        if(m.ni)avg/=m.ni;
        if(m.seq)avg=0;
        for(int p=g.out();p<g.end();p++){
            auto &q=port(p);float a=activity[p].density;
            maxDensity=max(maxDensity,double(a));sum+=a;
            double e=a*(q.energy+q.slope*max(0.f,avg-15));
            (m.seq?seq:comb)+=e;
            double se=a*meanrf(loadRF(p))*.245;
            sw+=se;
            if(pin[p].net>=0)wire+=rc[pin[p].net].wireCap*a*.245;
            if(i>=nOrig)buf+=se+e;
        }
    }
    if(print)logmsg("Power ",(comb+seq+clk+sw)/period," mW: comb ",comb/period," seq ",seq/period," clk ",clk/period," switching ",sw/period," wire ",wire/period," inserted ",buf/period," act ",sum/firstIO," peak ",maxDensity);
    return comb+seq+clk+sw;
}

// Conditional leakage is a function of the local steady-state pin duties.
// The mask also includes outputs when they appear in a Liberty condition.
float leakage(int i,const Master &m){
    if(m.states.empty())return m.leak;
    float sum=0;
    int base=inst[i].base;
    for(auto &term:m.states){
        float value=term.value;
        for(int mask=term.mask;mask;mask&=mask-1){
            int j=countr_zero(unsigned(mask));
            float f=activity[base+j].duty;
            value*=term.bits>>j&1?f:1.f-f;
        }
        sum+=value;
    }
    return sum;
}
void reportLeakage(){
    double leak=0;
    #pragma omp parallel for reduction(+:leak)
    for(int i=0;i<int(inst.size());i++)if(!inst[i].fixed)leak+=leakage(i,inst[i].cell())*1.e-9;
    logmsg("Conditional leakage ",leak," mW");
}
