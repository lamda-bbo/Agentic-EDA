#pragma once
#include "core.h"

string defData;
SV headDef,bodyDef,tailDef;
unordered_map<SV,int> idByName;
void readDef(const string& path){
    defData=readAll(path);
    SV s=defData;
    while(s.find(prefix)!=SV::npos)prefix+="_";
    size_t cs=s.find("\nCOMPONENTS ")+1,ce=s.find("END COMPONENTS",cs);
    size_t ns=s.find("\nNETS ",ce)+1,ne=s.find("END NETS",ns);
    if(!cs||!ns||ce==SV::npos||ne==SV::npos)fail("DEF structure");
    headDef=s.substr(0,cs);bodyDef=s.substr(ce,ns-ce);tailDef=s.substr(ne);
    Words lines{headDef};
    while(lines.s.size()){
        Words row{lines.take('\n')};if(row.next()!="ROW")continue;
        row.next();row.next();
        int x=row.n(),y=row.n();bool fs=row.next()=="FS";row.next();int count=row.n();row.through("STEP");sx=row.n();
        rows.push_back({x,y,count,fs});
    }
    if(rows.empty())fail("No rows");
    Words c{s.substr(cs,ce-cs)};
    c.next();int ni=c.n();c.next();
    inst.reserve(ni*1.45+5000);pin.reserve(ni*5+5000);orig.reserve(ni+5000);
    idByName.reserve(ni*1.4);
    unordered_map<SV,int> lut;
    for(int m=0;m<int(lib.size());m++)lut[lib[m].name]=m;
    for(int i=0;i<ni;i++){
        SV rec=trim(c.take(';'));
        Words l{rec};l.next();SV name=l.next(),master=l.next();
        auto f=lut.find(master);
        if(f==lut.end())fail("Unknown master "+string(master));
        int m=f->second;
        bool fixed=lib[m].group<0||lib[m].macro;
        SV field;
        while(l.s.size()){
            field=l.next();
            if(field=="PLACED"||field=="FIXED"||field=="COVER")break;
        }
        fixed|=field!="PLACED";
        l.next();int x=l.n(),y=l.n();l.next();int flip=orient(l.next());
        int id=addInst(m,x,y,flip,fixed);
        idByName.emplace(name,id);
        orig.push_back({name,rec,m,x,y});
    }
    firstIO=inst.size();
    Words pins{bodyDef};
    pins.through("PINS");int np=pins.n();pins.next();
    for(int j=0;j<np;j++){
        Words l{pins.take(';')};
        l.next();SV name=l.next();l.through("DIRECTION");
        auto dir=l.next();if(dir=="INOUT")continue;
        int m=dir=="INPUT"?piMaster:poMaster;
        while(l.s.size()){
            SV k=l.next();if(k=="FIXED"||k=="PLACED")break;
        }
        l.next();int x=l.n(),y=l.n();
        int id=addInst(m,x,y,0,true,true);
        orig.push_back({name,{},m,x,y});ioData.emplace_back();ioByName[name]=id;
    }
    nOrig=inst.size();
    if(pins.through("BLOCKAGES").size()){
        int n=pins.n();pins.next();
        for(int i=0;i<n;i++){
            Words l{pins.take(';')};l.next();
            if(l.next()!="PLACEMENT")continue;
            bool soft=false;
            while(l.s.size()){
                SV a=l.next();if(a=="SOFT")soft=true;
                if(a=="RECT"){
                    l.next();int x=l.n(),y=l.n();l.next();l.next();int u=l.n(),v=l.n();
                    blocks.push_back({x,y,u,v,soft});
                }
            }
        }
    }
    Words nets{s.substr(ns,ne-ns)};
    nets.next();nOrigNet=nets.n();nets.next();
    net.reserve(nOrigNet*1.4+10000);net.resize(nOrigNet);
    netName.resize(nOrigNet);netRecord.resize(nOrigNet);
    for(int j=0;j<nOrigNet;j++)netRecord[j]=trim(nets.take(';'));
    int bad=0,unconnected=0,high=0;
    #pragma omp parallel for schedule(dynamic,512) reduction(+:bad,unconnected) reduction(max:high)
    for(int j=0;j<nOrigNet;j++){
        Words l{netRecord[j]};l.next();netName[j]=l.next();
        Net &n=net[j];n.root=j;
        while(l.next()=="("){
            SV ins=l.next(),tag=l.next();l.next();
            int p;
            if(ins=="PIN"){
                auto f=as_const(ioByName).find(tag);
                if(f==ioByName.end()){n.unsafe=true;continue;}
                p=inst[f->second].base;
            }else{
                auto f=as_const(idByName).find(ins);
                if(f==idByName.end())fail("Unknown instance "+string(ins));
                auto &g=inst[f->second];int a=g.cell().index(tag);
                if(a<0)fail("Unknown pin "+string(tag)+" on "+g.cell().name);
                p=g.base+a;
            }
            pin[p].net=j;
            if(port(p).out){
                if(n.drv>=0)n.unsafe=true;
                n.drv=p;
            }else n.sinks.push_back(p);
        }
        if(n.drv<0){unconnected++;n.unsafe=true;}
        bad+=n.unsafe;
        high=max(high,int(n.sinks.size()));
    }
    oldNet.reserve(pin.size());for(auto &p:pin)oldNet.push_back(p.net);
    logmsg("Read ",ni," components, ",nOrig-firstIO," IOs, ",net.size()," nets, max fanout ",high,", excluded ",bad," undriven ",unconnected);
}

