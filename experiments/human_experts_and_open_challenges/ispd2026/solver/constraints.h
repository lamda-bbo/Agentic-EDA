#pragma once
#include "design.h"
#include "scalar.h"

// Parse the declarative subset emitted by write_sdc. Keep brace-quoted
// names intact so bus brackets are not parsed as substitutions.
namespace Constraints {
vector<SV> words(SV line){
    vector<SV> result;
    int level=0,braces=0;bool quote=false;
    size_t from=0;
    for(size_t k=0;k<=line.size();k++){
        char c=k==line.size()?' ':line[k];
        if(c=='\\'&&k+1<line.size()){k++;continue;}
        if(c<=' '&&!quote&&!braces&&!level){
            if(k>from)result.push_back(line.substr(from,k-from));
            from=k+1;
        }else if(c=='{'&&!quote)braces++;
        else if(c=='}'&&braces)braces--;
        else if(!braces){
            if(c=='"')quote=!quote;
            if(c=='['&&!quote)level++;
            if(c==']'&&!quote&&level)level--;
        }
    }
    return result;
}
SV strip(SV s){
    s=trim(s);
    if(s.size()>=2&&((s.front()=='{'&&s.back()=='}')||(s.front()=='"'&&s.back()=='"')))return trim(s.substr(1,s.size()-2));
    return s;
}
void names(SV s,vector<string>& out){
    if(s.empty())return;
    if(s.front()=='['&&s.back()==']'){
        auto items=words(s.substr(1,s.size()-2));
        if(items.empty())return;
        if(items[0]=="all_inputs"||items[0]=="all_outputs"||items[0]=="all_clocks"){
            out.push_back(string(items[0]));return;
        }
        for(int k=1;k<int(items.size());k++)if(items[k]!="-"&&items[k]!="-quiet")names(items[k],out);
    }else{
        for(auto k:words(strip(s))){
            string n(strip(k));erase(n,'\\');out.push_back(move(n));
        }
    }
}
bool match(SV s,SV p){
    size_t i=0,j=0,a=SV::npos,b=0;
    while(i<s.size()){
        if(j<p.size()&&(s[i]==p[j]||p[j]=='?')){i++;j++;}
        else if(j<p.size()&&p[j]=='*'){a=j++;b=i;}
        else if(a!=SV::npos){i=++b;j=a+1;}
        else return false;
    }
    while(j<p.size()&&p[j]=='*')j++;
    return j==p.size();
}
struct Command{
    vector<SV> w;
    SV key()const{return w.empty()?SV{}:w[0];}
    bool has(SV s)const{return find(w.begin(),w.end(),s)!=w.end();}
    SV option(SV s)const{
        for(int j=1;j+1<int(w.size());j++)if(w[j]==s)return w[j+1];
        return {};
    }
    float value(float d=0)const{
        for(int j=1;j<int(w.size());j++){
            auto x=w[j];
            if(j>1&&(w[j-1]=="-clock"||w[j-1]=="-name"||w[j-1]=="-pin"))continue;
            float v=0;auto r=from_chars(x.data(),x.data()+x.size(),v);
            if(r.ec==errc()&&r.ptr==x.data()+x.size())return v;
        }
        return d;
    }
    vector<int> ports(SV s={})const{
        vector<string> pats;
        if(s.size())names(s,pats);
        else{
            for(auto a:w)if(a.find("get_ports")!=SV::npos||a.starts_with("[all_input")||a.starts_with("[all_output"))names(a,pats);
            if(pats.empty()&&w.size()>1)names(w.back(),pats);
        }
        vector<int> result;
        for(auto &p:pats){
            if(auto it=ioByName.find(p);it!=ioByName.end())result.push_back(it->second);
            else if(p=="all_inputs"||p=="all_outputs"||p.find_first_of("*?")!=string::npos){
                for(int i=firstIO;i<nOrig;i++)if((p=="all_inputs"&&inst[i].m==piMaster)||(p=="all_outputs"&&inst[i].m==poMaster)||match(orig[i].name,p))result.push_back(i);
            }
        }
        return result;
    }
    vector<int> clockList(SV s={})const{
        vector<string> pats;
        if(!s.empty())names(s,pats);
        vector<int> result;
        for(int k=0;k<int(clocks.size());k++){
            if(!pats.size())result.push_back(k);
            else for(auto &p:pats)if(p=="all_clocks"||match(clocks[k].name,p)){result.push_back(k);break;}
        }
        return result;
    }
};
void setClocks(const vector<Command>& commands){
    for(auto &c:commands)if(c.key()=="create_clock"){
        float p=realnum(c.option("-period"));if(p<=0)continue;
        auto arg=c.ports();
        string name(strip(c.option("-name")));
        if(name.empty()&&!arg.empty())name=string(orig[arg[0]].name);
        int id=clocks.size();clocks.push_back({name,p,0,0,p*.5f});
        auto wave=words(strip(c.option("-waveform")));
        if(wave.size()==2){clocks.back().rise=realnum(wave[0]);clocks.back().fall=realnum(wave[1]);}
        for(int i:arg){io(i).clock=true;io(i).domain=id;}
    }
    if(clocks.empty())clocks.push_back({"default",period,0,0,period/2});
    period=clocks[0].period;
    for(auto &c:clocks)period=min(period,c.period);
    clockCycles.assign(clocks.size(),vector<int>(clocks.size(),1));
    for(auto &c:commands){
        SV cmd=c.key();float value=c.value();
        if(cmd=="set_clock_uncertainty"){
            if(c.has("-hold")||c.w.empty())continue;
            SV names=c.w.back();
            for(auto s:c.w)if(s.find("get_clocks")!=SV::npos||s.starts_with("[all_clock"))names=s;
            if(auto t=c.option("-to");!t.empty())names=t;
            for(int k:c.clockList(names))clocks[k].unc=value;
        }
        if(cmd=="set_false_path"||cmd=="set_multicycle_path"){
            if(c.has("-hold"))continue;
            SV from=c.option("-from"),to=c.option("-to");
            int n=cmd=="set_false_path"?0:max(1,int(value));
            if(from.find("get_ports")!=SV::npos||from=="[all_inputs]"){
                for(int i:c.ports(from))if(!n)io(i).cut=true;
            }else if(to.find("get_ports")!=SV::npos||to=="[all_outputs]"){
                for(int i:c.ports(to)){io(i).cycles=n;if(!n)io(i).cut=true;}
            }else if((from.size()||to.size())&&!c.has("-through")){
                for(int u:c.clockList(from))for(int v:c.clockList(to))clockCycles[u][v]=n;
            }
        }
        if(cmd=="set_clock_groups"){
            vector<int> group(clocks.size(),-1);int nr=0;
            for(int k=1;k+1<int(c.w.size());k++)if(c.w[k]=="-group"){
                for(auto a:c.clockList(c.w[k+1]))group[a]=nr;
                ++nr;
            }
            for(int u=0;u<int(group.size());u++)for(int v=0;v<int(group.size());v++)
                if(group[u]!=group[v]&&(nr==1||min(group[u],group[v])>=0))clockCycles[u][v]=0;
        }
    }
    for(auto &c:clocks)if(c.period==period)uncertainty=max(uncertainty,c.unc);
}
void setIO(const Command& c){
    if(c.has("-min")&&!c.has("-max"))return;
    SV cmd=c.key();
    float val=c.value();
    if(cmd=="set_max_fanout"&&val>=2)maxFanout=int(val);
    if(cmd=="set_max_transition"&&val>0)maxTransition=min(maxTransition,val);
    if(cmd=="set_max_capacitance"&&val>0){
        for(auto &m:lib)for(auto &p:m.ports)if(p.out)p.limit=min(p.limit,val);
    }
    if(cmd!="set_input_delay"&&cmd!="set_output_delay"&&cmd!="set_load"&&cmd!="set_driving_cell"&&cmd!="set_input_transition")return;
    auto domains=c.clockList(c.option("-clock"));
    int domain=domains.empty()?0:domains[0];
    for(int i:c.ports()){
        auto &a=io(i);
        if(cmd=="set_input_delay"||cmd=="set_output_delay"){
            bool in=cmd=="set_input_delay";
            if((in?a.inputTimed:a.outputTimed)&&val<(in?a.arrival:a.delay))continue;
            a.domain=domain;a.fall=c.has("-clock_fall");
            if(in){a.arrival=val;a.inputTimed=true;}
            else {a.delay=val;a.outputTimed=true;}
        }
        if(cmd=="set_load")a.load=val;
        if(cmd=="set_input_transition")a.tran=val;
        if(cmd=="set_driving_cell"){
            auto f=mid.find(string(strip(c.option("-lib_cell"))));
            if(f!=mid.end())a.driver=f->second;
        }
    }
}
void clockTree(){
    clockTag.assign(firstIO,-1);
    vector<int> pending;vector<int> mark(net.size(),-1);
    for(int i=firstIO;i<nOrig;i++){
        auto &a=io(i);
        if(a.cut)a.inputTimed=a.outputTimed=false;
        if(!a.clock)continue;
        int j=pin[inst[i].base].net;
        if(j>=0){mark[j]=a.domain*2;pending.push_back(j);}
    }
    for(size_t h=0;h<pending.size();h++){
        int j=pending[h];
        net[j].clock=true;
        for(int s:net[j].sinks){
            int i=owner(s);
            if(i>=firstIO)continue;
            auto &g=inst[i];auto &m=g.cell();
            if(m.seq&&port(s).clk){
                bool neg=m.name.starts_with("DFFL")||m.name.starts_with("SDFL");
                clockTag[i]=mark[j]^neg;
            }else if(m.buf||m.inv||m.name.starts_with("ICG")){
                for(int p=g.out();p<g.end();p++){
                    int k=pin[p].net;if(k<0||mark[k]>=0)continue;
                    mark[k]=mark[j]^m.inv;pending.push_back(k);
                }
            }
        }
    }
    for(auto &n:net){
        int cp=0;for(int p:n.sinks)cp+=port(p).clk;
        if(cp&&cp*2>=int(n.sinks.size()))n.clock=true;
    }
    int nc=0,missing=0;
    for(int i=0;i<firstIO;i++)if(inst[i].cell().seq&&clockTag[i]<0)missing++;
    for(auto &n:net)nc+=n.clock;
    logmsg("SDC: period ",period,", uncertainty ",uncertainty,", clock nets ",nc,", unknown clocks ",missing,", max fanout ",maxFanout);
}
}
void readSDC(string path){
    using namespace Constraints;
    string file=readAll(path);
    for(size_t i=0;i+1<file.size();i++){
        if(file[i]=='\\'&&file[i+1]=='\n')file[i]=file[i+1]=' ';
        if(file[i]==';')file[i]='\n';
    }
    vector<Command> commands;
    Context context;
    Words lines{file};
    while(lines.s.size()){
        SV line=trim(lines.take('\n'));
        if(line.empty()||line.front()=='#')continue;
        Command cmd{words(context.expand(line))};
        if(cmd.key()=="set"&&cmd.w.size()==3)
            context.vars[string(cmd.w[1])]=string(strip(cmd.w[2]));
        else commands.push_back(move(cmd));
    }
    setClocks(commands);
    for(auto &c:commands)setIO(c);
    clockTree();
}

// Time to the next legal capture edge. For simple synchronous clocks the
// minimum edge spacing is their phase difference modulo the common tick.
float edgeBudget(int launch,int capture){
    const auto &a=clocks[launch/2],&b=clocks[capture/2];
    float tick=gcd(llround(1000*a.period),llround(1000*b.period))*.001f;
    float phase=((capture&1)?b.fall:b.rise)-((launch&1)?a.fall:a.rise);
    if(tick<.01f*min(a.period,b.period))tick=min(a.period,b.period);
    float dt=fmodf(phase,tick);
    if(dt<.0001f)dt+=tick;
    int cycles=clockCycles[launch/2][capture/2];
    if(!cycles)return INF;
    return dt+(cycles-1)*b.period-b.unc;
}
vector<float> required;
void clockBudgets(const vector<int>& topo,const vector<int>& endpoints,const vector<int>& source){
    required.assign(pin.size(),period-uncertainty);
    int n=2*min(32,int(clocks.size()));
    uint64_t primary=0;int root=0;
    for(int j=0;j<n;j+=2)if(clocks[j/2].period==period){root=j;primary=uint64_t(1)<<j;break;}
    vector<uint64_t> launch(inst.size());
    for(int i:topo){
        auto &g=inst[i];
        if(g.cell().seq||g.io){
            int tag=g.io?io(i).domain*2+io(i).fall:clockTag[i];
            launch[i]=tag<0||tag>=n?primary:uint64_t(1)<<tag;
        }else{
            uint64_t tags=0;
            for(int p=g.base;p<g.out();p++)if(source[p]>=0)tags|=launch[owner(source[p])];
            launch[i]=tags;
        }
    }
    array<array<float,64>,64> budget{};
    for(int i=0;i<n;i++)for(int j=0;j<n;j++)budget[i][j]=edgeBudget(i,j);
    for(int p:endpoints){
        if(source[p]<0)continue;
        int i=owner(p);
        int to=inst[i].io?io(i).domain*2+io(i).fall:clockTag[i];
        if(to<0||to>=n)to=root;
        uint64_t tags=launch[owner(source[p])];
        if(!tags)tags=primary;
        float req=INF;
        for(;tags;tags&=tags-1)req=min(req,budget[countr_zero(tags)][to]);
        if(inst[i].io)req+=(io(i).cycles-1)*clocks[to/2].period;
        required[p]=req;
    }
}
