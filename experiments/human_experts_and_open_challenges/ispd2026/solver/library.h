#pragma once
#include "core.h"

void readLef(const string& path){
    string data=readAll(path);
    Words lines{data};
    Master* m=nullptr;
    Port p; Box bbox;
    while(lines.s.size()){
        Words l{lines.take('\n')};SV cmd=l.next();
        if(cmd=="MACRO"){
            string name(l.next());
            if(!trim(l.s).empty())continue;
            mid[name]=lib.size();
            lib.emplace_back();m=&lib.back();
            m->name=name;
            m->vt=name.ends_with("_R")?0:name.ends_with("_L")?1:2;
            m->seq=name.starts_with("DFF")||name.starts_with("SDF")||name.starts_with("DHL")||name.starts_with("DLL");
            m->buf=name.starts_with("BUF");
            m->inv=name.starts_with("INV");
            m->tie=name.starts_with("TIE");
        }else if(m){
            if(cmd=="SIZE"){m->w=lround(dbu*l.f());l.next();m->h=lround(dbu*l.f());}
            if(cmd=="CLASS"&&l.next()=="BLOCK")m->seq=m->macro=true;
            if(cmd=="PIN"){p=Port{string(l.next())}; bbox={};}
            if(cmd=="DIRECTION")p.out=l.next()=="OUTPUT";
            if(cmd=="RECT"&&p.name.size()){
                bbox.add({l.f(),l.f()});bbox.add({l.f(),l.f()});
            }
            if(cmd=="END"){
                auto tag=l.next();
                if(tag==m->name){
                    sort(m->ports.begin(),m->ports.end(),[](auto &a,auto &b){return tie(a.out,a.name)<tie(b.out,b.name);});
                    for(auto &q:m->ports)m->ni+=!q.out;
                    m=nullptr;
                }else if(!tag.empty()&&tag==p.name){
                    if(tag!="VDD"&&tag!="VSS"){
                        p.offset=bbox.center();
                        p.clk=tag=="CLK"||tag=="clk";
                        m->ports.push_back(p);
                    }
                    p={};
                }
            }
        }
    }
}

// Lightweight nested Liberty group reader. Fields point into the file buffer.
struct LGroup {
    SV key,arg;
    vector<LGroup> fields;
    const LGroup* find(SV k)const{for(auto& f:fields)if(f.key==k)return &f;return nullptr;}
    SV get(SV k)const{
        auto p=find(k);if(!p)return {};
        SV s=p->arg;
        if(s.size()>1&&s.front()=='"'&&s.back()=='"')return s.substr(1,s.size()-2);
        return s;
    }
    float value(SV k,float d=0)const{auto a=get(k);return a.empty()?d:realnum(a);}
    static void skip(SV &s){
        while(s.size()){
            if(s.front()<=' '||s.front()==';'||s.front()=='\\'){s.remove_prefix(1);continue;}
            if(s.starts_with("/*")){s.remove_prefix(s.find("*/")+2);continue;}
            if(s.starts_with("//")){s.remove_prefix(s.find('\n'));continue;}
            break;
        }
    }
    void parse(SV& s){
        while(true){
            skip(s); if(s.empty())return;
            if(s.front()=='}'){s.remove_prefix(1);return;}
            size_t k=s.find_first_of(" \t\r\n:({}");
            if(!k||k==SV::npos)fail("Liberty field "+string(s.substr(0,60)));
            LGroup& f=fields.emplace_back();
            f.key=s.substr(0,k);s.remove_prefix(k);skip(s);
            if(s.front()==':'){
                s.remove_prefix(1);skip(s);
                size_t end=s.front()=='"'?s.find('"',1)+1:s.find_first_of(";\n}");
                f.arg=trim(s.substr(0,end));s.remove_prefix(end);
            }else{
                if(s.front()=='('){
                    size_t j=1; bool quote=false;
                    for(;j<s.size();j++){
                        if(s[j]=='"')quote=!quote;
                        if(!quote&&s[j]==')')break;
                    }
                    f.arg=trim(s.substr(1,j-1));s.remove_prefix(j+1);skip(s);
                }
                if(s.size()&&s.front()=='{'){s.remove_prefix(1);f.parse(s);}
            }
        }
    }
    static int floats(SV s,float* a,int lim,float mul){
        int n=0;
        while(!s.empty()&&n<lim){
            size_t i=s.find_first_of("-0123456789.");
            if(i==SV::npos)break;
            s.remove_prefix(i);
            float f=0;
            auto r=from_chars(s.data(),s.data()+s.size(),f);
            if(r.ptr==s.data()){s.remove_prefix(1);continue;}
            a[n++]=f*mul;s.remove_prefix(r.ptr-s.data());
        }
        return n;
    }
    Table table(SV k,float fx,float fy,float fz)const{
        Table a;
        auto g=find(k); if(!g)return a;
        a.n=floats(g->get("index_1"),a.x,8,fx);
        a.m=floats(g->get("index_2"),a.y,8,fy);
        float data[64]={};
        floats(g->get("values"),data,64,fz);
        if(a.n==0)a.n=1;
        if(a.m==0)a.m=1;
        for(int i=0;i<a.n;i++)for(int j=0;j<a.m;j++)a.z[i][j]=data[i*a.m+j];
        return a;
    }
};
// The ASAP7 library gives output functions as sums of products. Store
// function values and Boolean differences for vectorless activity analysis.
void buildTruth(const Master &m,Port &p,SV func){
    if(func.empty()||m.ni>9)return;
    vector<pair<int,int>> terms;
    Words w{func};
    while(w.s.size()){
        SV t=w.take('+');
        int mask=0,bits=0;
        bool inv=false;
        while(t.size()){
            if(t.front()=='!'){inv=true;t.remove_prefix(1);}
            else if(isalnum(t.front())){
                size_t k=1;while(k<t.size()&&isalnum(t[k]))k++;
                SV name=t.substr(0,k);t.remove_prefix(k);
                if(name=="0"){mask=bits=1<<m.ni;break;}
                if(name=="1")break;
                int i=m.index(name);if(i<0||i>=m.ni)return;
                mask|=1<<i;
                if(!inv)bits|=1<<i;
                inv=false;
            }else t.remove_prefix(1);
        }
        terms.emplace_back(mask,bits);
    }
    int n=1<<m.ni;
    p.truth.resize(n*(m.ni+1));
    for(int k=0;k<n;k++)for(auto [mask,bits]:terms)if((k&mask)==bits){p.truth[k]=1;break;}
    for(int j=1;j<=m.ni;j++)for(int k=0;k<n;k++)
        p.truth[j*n+k]=p.truth[k]^p.truth[k^(1<<(j-1))];
}
void readLiberty(const string& path){
    string data=readAll(path);
    SV s=data;
    LGroup top; top.parse(s);
    auto *L=top.find("library"); if(!L)return;
    float timeUnit=L->get("time_unit")=="1ns"?1000:1;
    float capUnit=L->get("capacitive_load_unit").find("pf")!=SV::npos?1000:1;
    for(auto &cell:L->fields)if(cell.key=="cell"){
        auto it=as_const(mid).find(string(cell.arg));if(it==mid.end())continue;
        Master& m=lib[it->second];
        if(m.macro)m.leak=cell.value("cell_leakage_power")*1e6;
        for(auto &f:cell.fields){
            if(f.key=="leakage_power"&&!f.get("when").empty()&&f.get("related_pg_pin")=="VDD"){
                int mask=0,bits=0;SV t=f.get("when");bool inv=false;
                while(t.size()){
                    if(t.front()=='!'){inv=true;t.remove_prefix(1);}
                    else if(isalnum(t.front())){
                        size_t k=1;while(k<t.size()&&isalnum(t[k]))k++;
                        SV name=t.substr(0,k);t.remove_prefix(k);
                        int i=m.index(name);if(i<0)continue;
                        mask|=1<<i;
                        if(!inv)bits|=1<<i;
                        inv=false;
                    }else t.remove_prefix(1);
                }
                m.states.push_back({mask,bits,f.value("value")});
            }
            if(f.key=="leakage_power"&&f.get("when").empty())m.leak+=f.value("value");
            if(f.key!="pin"&&f.key!="bus")continue;
            for(auto &p:m.ports){
                if(p.name!=f.arg&&!(f.key=="bus"&&SV(p.name).substr(0,p.name.find('['))==f.arg))continue;
                if(!p.out){
                    float c=f.value("capacitance");
                    p.cap={f.value("rise_capacitance",c)*capUnit,f.value("fall_capacitance",c)*capUnit};
                    m.sumCap+=p.avgCap();
                }
                if(!m.macro){
                    if(p.out&&!m.seq)buildTruth(m,p,f.get("function"));
                    float norm=0,e1=0,e2=0;
                    for(auto &power:f.fields)if(power.key=="internal_power"){
                        SV when=power.get("when");
                        float w=1;
                        if(!when.empty()){
                            int n=count(when.begin(),when.end(),'*')+1;
                            w=ldexpf(1.f,-n);
                        }
                        norm+=w*.5f;
                        for(int r=0;r<2;r++){
                            Table t=power.table(r?"fall_power":"rise_power",timeUnit,capUnit,1);
                            e1+=.5f*w*t.get(p.clk?0.f:15.f,2.f);
                            e2+=.5f*w*t.get(p.clk?0.f:90.f,2.f);
                        }
                    }
                    if(p.out&&norm>0){e1/=norm;e2/=norm;}
                    p.energy=max(0.f,e1);p.slope=max(0.f,(e2-e1)/75.f);
                }
                p.limit=f.value("max_capacitance",1e7)*capUnit;
                for(auto &t:f.fields)if(t.key=="timing"){
                    SV typ=t.get("timing_type"),sense=t.get("timing_sense");
                    int input=m.index(t.get("related_pin"));
                    if(input<0)continue;
                    if(!p.out&&(typ.starts_with("setup")||typ.starts_with("recovery"))){
                        p.async=typ.starts_with("recovery");
                        p.constraints.resize(2);
                        for(int r=0;r<2;r++){
                            Table a=t.table(r?"fall_constraint":"rise_constraint",timeUnit,timeUnit,timeUnit);
                            if(a.n){
                                p.constraints[r].merge(a);
                                p.setup[r]=max(p.setup[r],a.get(18,0));
                            }
                        }
                    }
                    if(!p.out||!t.find("cell_rise")||!t.find("cell_fall"))continue;
                    if(m.seq&&!m.ports[input].clk)continue;
                    int sg=sense=="negative_unate"?-1:sense=="positive_unate"?1:0;
                    Arc *arc=nullptr;
                    for(auto &a:p.arcs)if(a.input==input&&a.sense==sg){arc=&a;break;}
                    if(!arc){arc=&p.arcs.emplace_back();arc->input=input;arc->sense=sg;}
                    for(int r=0;r<2;r++){
                        Table d=t.table(r?"cell_fall":"cell_rise",timeUnit,capUnit,timeUnit);
                        Table a=t.table(r?"fall_transition":"rise_transition",timeUnit,capUnit,timeUnit);
                        if(m.macro&&a.m==1&&a.n>1){
                            Table b;b.n=1;b.m=a.n;
                            for(int u=0;u<a.n;u++){b.y[u]=a.x[u];b.z[0][u]=a.z[u][0];}
                            a=b;
                        }
                        arc->delay[r].merge(d);
                        arc->slew[r].merge(a);
                        arc->shared[r]=arc->delay[r].sameGrid(arc->slew[r]);
                    }
                }
            }
        }
    }
}

void readPlatform(string dir,string csv){
    for(auto &file:files(dir+"/lef",".lef"))readLef(file);
    string rc=readAll(dir+"/util/setRC.tcl");
    Words words{rc};
    if(!words.through("-signal").empty()){
        words.through("-resistance");wireR=words.f();
        words.through("-capacitance");wireC=words.f();
    }
    auto paths=files(dir+"/lib",".lib");
    #pragma omp parallel for schedule(dynamic,1)
    for(int i=0;i<int(paths.size());i++)readLiberty(paths[i]);
    string data=readAll(csv);
    Words lines{data};
    while(lines.s.size()){
        Words l{trim(lines.take('\n'))};if(l.s.empty())continue;
        int group=groups.size();auto &ids=groups.emplace_back();
        while(l.s.size()){
            string name(trim(l.take(',')));
            if(!mid.count(name))continue;
            int id=mid[name];
            auto& m=lib[id];
            if(!ids.empty()){
                auto& a=lib[ids[0]];
                if(a.np()!=m.np()||a.ni!=m.ni)fail("pin count "+name);
                for(int j=0;j<m.np();j++)if(a.ports[j].name!=m.ports[j].name)fail("pin order "+name);
            }
            ids.push_back(id);m.group=group;
        }
    }
    bufferGroup=lib[mid.at("BUFx2_ASAP7_75t_L")].group;
    if(bufferGroup<0)fail("Buffer equivalence class missing");
    int missing=0;
    for(auto &m:lib){
        if(m.group<0||m.tie)continue;
        if(m.sumCap==0||m.np()==m.ni||m.ports.back().arcs.empty()){
            if(missing++<10)logmsg("Missing timing: ",m.name," ",m.ni," ",m.np()," C=",m.sumCap);
        }
    }
    piMaster=lib.size();lib.emplace_back().ports.push_back(Port{"",true});
    poMaster=lib.size();lib.emplace_back().ports.push_back(Port{"",false});lib.back().ni=1;
    logmsg("Platform: ",lib.size()-2," masters, ",groups.size()," groups, missing timing ",missing," wire C ",wireC);
}
