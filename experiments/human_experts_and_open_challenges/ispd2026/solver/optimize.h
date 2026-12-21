#pragma once
#include "power.h"
#include "legal.h"
#include "transitions.h"

// Reverse timing sensitivities. Split adjoints between nearly tied paths
// using a thermal window, and include the effect of transition on delay.
struct Gradient{
    RF arrival={0,0},slew={0,0},load={0,0};
};
vector<Gradient> grad,smoothed;
float temperature;
inline float likelihood(float excess){
    if(excess>temperature*12)return 0;
    return expf(-max(0.f,excess)/temperature);
}
void seedGradient(int p){
    auto &st=sta[p];auto &g=grad[p];g={};
    float slack=st.slack();
    if(slack>10*temperature)return;
    float cost=1/(1+expf(slack/(temperature*1.5f)));
    float w0=likelihood(st.req[0]-st.at[0]-slack);
    float w1=likelihood(st.req[1]-st.at[1]-slack);
    if(w0+w1<=0)return;
    for(int r=0;r<2;r++){
        g.arrival[r]=cost*(r?w1:w0)/(w0+w1);
        if(!gate(p).io){
            const auto &q=port(p);
            float slew=st.slew[r];
            if(!q.constraints.empty()&&q.constraints[r].n)
                g.slew[r]=clamp((q.check(r,slew+1)-q.check(r,slew)),0.f,.65f)*g.arrival[r];
        }
    }
}
void backpropCell(int i){
    auto &g=inst[i];auto &m=g.cell();
    if(!m.seq&&g.out()<g.end())for(int p=g.base;p<g.out();p++)grad[p]={};
    for(int p=g.out();p<g.end();p++){
        auto &z=grad[p];z={};
        int j=pin[p].net;
        if(j<0||net[j].unsafe||net[j].clock)continue;
        for(int s:net[j].sinks)if(source[s]==p)for(int r=0;r<2;r++){
            z.arrival[r]+=grad[s].arrival[r];
            z.slew[r]+=grad[s].slew[r];
        }
        if(z.arrival[0]+z.arrival[1]+z.slew[0]+z.slew[1]<1e-7)continue;
        auto c=rc[j].c;
        auto &q=port(p);
        for(int r=0;r<2;r++){
            struct Choice{int p,h;const Arc *a;float w,ws,s,d,tr;};
            Choice arcs[48];
            int n=0;float norm=0,snorm=0;
            for(auto &a:q.arcs){
                int lo=m.seq?0:a.sense==0?0:r^(a.sense<0),hi=m.seq?0:a.sense==0?1:lo;
                for(int h=lo;h<=hi;h++){
                    int u=g.base+a.input;
                    auto &in=sta[u];
                    float s=m.seq?0:min(1600.f,in.slew[h]);
                    auto [d,tr]=a.lookup(r,s,c[r]);
                    float w=m.seq?1:likelihood(sta[p].at[r]-in.at[h]-d);
                    float ws=likelihood(sta[p].slew[r]-tr);
                    if(w+ws<1e-8f)continue;
                    if(n==48)fail("Too many arcs");
                    arcs[n++]={u,h,&a,w,ws,s,d,tr};
                    norm+=w;snorm+=ws;
                }
            }
            for(int k=0;k<n;k++){
                auto [u,h,a,w,ws,s,d,tr]=arcs[k];
                float da=w*z.arrival[r]/max(1e-8f,norm);
                float ds=ws*z.slew[r]/max(1e-8f,snorm);
                auto &dt=a->delay[r],&st=a->slew[r];
                float dcd=(dt.get(s,c[r]+.05f)-d)*20;
                float dcs=(st.get(s,c[r]+.05f)-tr)*20;
                z.load[r]+=da*max(0.f,dcd)+ds*max(0.f,dcs);
                if(!m.seq){
                    grad[u].arrival[h]+=da;
                    float dsd=dt.get(s+1,c[r])-d;
                    float dss=st.get(s+1,c[r])-tr;
                    grad[u].slew[h]+=da*clamp(dsd,0.f,.7f)+ds*clamp(dss,0.f,.7f);
                }
            }
        }
    }
}
void computeGradient(float temp,float mix){
    temperature=temp;
    #pragma omp parallel
    {
        #pragma omp for schedule(static)
        for(int k=0;k<int(endpoints.size());k++)seedGradient(endpoints[k]);
        for(int n=int(levels.size())-1;n>=0;n--){
            auto &l=levels[n];
            #pragma omp for schedule(dynamic,128)
            for(int k=0;k<int(l.size());k++)backpropCell(l[k]);
        }
        #pragma omp for schedule(static)
        for(int p=0;p<int(grad.size());p++){
            auto &a=grad[p],&b=smoothed[p];
            for(int r=0;r<2;r++){
                b.arrival[r]+=mix*(a.arrival[r]-b.arrival[r]);
                b.slew[r]+=mix*(a.slew[r]-b.slew[r]);
                b.load[r]+=mix*(a.load[r]-b.load[r]);
            }
        }
    }
}

float leakageWeight,dynWeight,delayScale,energyScale;
vector<vector<int>> candidates;
vector<float> cellPower;

void updateCellPower(){
    cellPower.resize(lib.size());
    for(int k=0;k<int(lib.size());k++){
        auto &m=lib[k];
        if(m.group<0)continue;
        float eff=m.sumCap+.12f*m.w/sx;
        cellPower[k]=m.leak*leakageWeight+eff*dynWeight;
    }
}

// Ramp up the detailed search as residual TNS grows. The fraction
// is relative to the robust estimate for the unbuffered circuit.
float timingPressure(){
    double gap=0;
    for(int p:endpoints)gap+=max(0.f,-sta[p].slack());
    return clamp(float(gap/(delayScale*.045)-1),0.f,1.f);
}
// When many paths are still failing, an accumulation of small speed
// improvements can be very expensive. Bound the energy spent per ps
// by using the current estimate of switched charge. Apply a smaller
// adjustment to leakage since the Vt choice does not change placement.
void balancePower(float pressure){
    if(pressure==0)return;
    double charge=4.08*reportPower(false);
    // Compensate for damping in the blended activity and cell costs.
    // Bound the correction when the estimated switching demand is low.
    float factor=clamp(float(1.25f*energyScale/max(1.,charge*dynWeight)),1.f,2.5f);
    factor=1.f+pressure*(factor-1.f);
    logmsg("Energy correction ",factor);
    dynWeight*=factor;
    leakageWeight*=sqrtf(factor);
    updateCellPower();
}
void initCost(Summary base){
    double macroLeak=0;
    for(auto &g:inst)if(g.cell().macro)macroLeak+=g.cell().leak*1.e-9;
    float t=clamp(-base.tns*1000.,10.*endpoints.size(),3000.*endpoints.size());
    // Use a robust scale when a small set of grossly overloaded
    // endpoints dominates the unbuffered delay estimate.
    double bounded=0;
    for(int p:endpoints)bounded+=clamp(-sta[p].slack(),0.f,1.8f*period);
    float reliance=clamp(1.f-1.5f*base.violated/max(1.f,float(endpoints.size())),0.f,1.f);
    float correction=clamp(float(bounded/max(1.,-base.tns*1.e3)),.3f,1.f);
    t*=1-reliance*(1-correction);
    delayScale=max(1.f,t);
    // The unbuffered delay scale is least reliable when a few gross
    // violations skew the sum. In that regime err on the side of
    // timing for Vt swaps, which do not change the cell footprint.
    float robust=clamp(1.f-1.45f*reliance*(1-correction),.62f,1.f);
    energyScale=.50f*t*robust;
    leakageWeight=energyScale/max(1.e5,(base.leak+macroLeak)*1.e9);
    dynWeight=.29f*t/max(1.,base.cap+2.*firstIO);
    candidates.assign(groups.size(),{});
    for(int k=0;k<int(lib.size());k++){
        auto &m=lib[k];
        if(m.group>=0&&!m.name.starts_with("CK")&&!m.name.starts_with("HB"))
            candidates[m.group].push_back(k);
    }
    updateCellPower();
    logmsg("Weights dyn ",dynWeight,", leak ",leakageWeight*1000," ps/nW");
}

float dynamicScale=1;
void activityCost(){
    double sum=0;int count=0;
    for(int i:topo){
        auto &g=inst[i];
        if(g.fixed||g.cell().tie)continue;
        for(int p=g.out();p<g.end();p++){sum+=activity[p].density;count++;}
    }
    dynamicScale=1/(.42f+.58f*clamp(float(sum/max(1,count)),.25f,4.f));
}
inline float activeScale(int p){
    return .21f+.79f*min(6.f,activity[p].density)*dynamicScale;
}
float energyCost(int i,int k){
    auto &m=lib[k];auto &g=inst[i];
    float p=0;
    for(int j=0;j<m.np();j++){
        auto &q=m.ports[j];
        float act=activeScale(g.base+j);
        p+=act*(q.avgCap()+q.energy*4.08f);
    }
    return .18f*cellPower[k]+.82f*(leakage(i,m)*leakageWeight+p*dynWeight);
}
// Prices are invariant during a batch of timing iterations.
vector<int> offset;
vector<float> priceTable;
void priceCandidates(){
    int n=0;
    offset.resize(inst.size());
    for(int i=0;i<int(inst.size());i++){
        offset[i]=n;
        if(!inst[i].fixed)n+=candidates[inst[i].cell().group].size();
    }
    priceTable.resize(n);
    #pragma omp parallel for schedule(dynamic,256)
    for(int i=0;i<int(inst.size());i++)if(!inst[i].fixed){
        int t=offset[i];
        for(int k:candidates[inst[i].cell().group])priceTable[t++]=energyCost(i,k);
    }
}
float violationCost(const Port& q,RF c,RF slew){
    float ov=max(0.f,worst(c)-.85f*q.limit);
    float sl=max(0.f,worst(slew)-.70f*maxTransition);
    return (ov*ov*6+.0025f*sl*sl)*(1+dynWeight);
}
// Estimate the slowest transition at the leaves of a net. Penalize
// excessive receiver slew gently while generating tree and size proposals.
float distalPenalty(float slew){
    if(!refineSlew)return 0;
    float d=max(0.f,slew-.98f*maxTransition);
    return .000055f*dynWeight*d*d;
}
float distalPenalty(int p,RF slew){
    int j=pin[p].net;
    return j<0?0:distalPenalty(rc[j].slow+worst(slew));
}
int pickSize(int i,float damping){
    auto &g=inst[i];auto &m=g.cell();
    if(g.fixed||m.tie)return g.m;
    float best=0;
    float base=0;
    int start=offset[i];
    auto &options=candidates[m.group];
    auto it=find(options.begin(),options.end(),g.m);
    if(it!=options.end())base=priceTable[start+(it-options.begin())];
    else base=energyCost(i,g.m);
    int opt=g.m;
    for(int k:options){
        float price=priceTable[start++]-base;
        if(k==g.m)continue;
        auto &a=lib[k];

        float change=abs(price);
        for(int t=0;t<m.ni;t++){
            int p=g.base+t,d=source[p];
            if(d>=0){
                float delta=0;
                for(int r=0;r<2;r++)delta+=(a.ports[t].cap[r]-m.ports[t].cap[r])*smoothed[d].load[r];
                price+=delta;change+=abs(delta);
            }
            if(m.seq){
                float delta=0;
                for(int r=0;r<2;r++)delta+=(a.ports[t].check(r,sta[p].slew[r])-m.ports[t].check(r,sta[p].slew[r]))*smoothed[p].arrival[r];
                price+=delta;change+=abs(delta);
            }
        }
        for(int t=m.ni;t<m.np();t++){
            int p=g.base+t;auto &st=sta[p];auto &z=smoothed[p];
            RF c=loadRF(p);
            Timing b=outputTiming(i,a,t,c,sta.data()+g.base);
            float delta=0;
            for(int r=0;r<2;r++){
                delta+=z.arrival[r]*(b.at[r]-st.at[r])+z.slew[r]*(b.slew[r]-st.slew[r]);
            }
            change+=abs(delta);price+=delta;
            float sw=transitionDelta(p,b.slew)*(.5f*dynWeight*dynamicScale);
            price+=sw;change+=abs(sw);
            price+=distalPenalty(p,b.slew)-distalPenalty(p,st.slew);
            price+=violationCost(a.ports[t],c,b.slew)-violationCost(m.ports[t],c,st.slew);
        }
        price+=damping*change;
        if(price<best-1.e-5f){opt=k;best=price;}
    }
    return opt;
}
void centerSwap(int i,int k){
    auto &g=inst[i];
    g.x+=(g.cell().w-lib[k].w)/2;
    g.m=k;
}
void optimize(int iters,void (*refine)()=nullptr){
    switchingRates();priceCandidates();
    grad.assign(pin.size(),Gradient{});smoothed=grad;
    vector<int> next(inst.size());
    for(int it=0;it<iters;it++){
        float progress=float(it)/max(1,iters-1);
        computeGradient((.029f-.017f*progress)*max(period,405.f),it?(.41f-.18f*progress):1.f);
        int changed=0;
        #pragma omp parallel for schedule(dynamic,256) reduction(+:changed)
        for(int i=0;i<int(inst.size());i++){
            next[i]=pickSize(i,.115f+.135f*progress);
            changed+=next[i]!=inst[i].m;
        }
        for(int i=0;i<int(inst.size());i++)if(next[i]!=inst[i].m)centerSwap(i,next[i]);
        if(it==iters/2||it==iters-1)legalize();
        parasitics();propagate();
        reportSTA("Size "+to_string(it)+" ("+to_string(changed)+")");
        if(refine&&it==iters/2){
            refine();
            computeActivity(16);activityCost();
            switchingRates();priceCandidates();
        }
    }
}
