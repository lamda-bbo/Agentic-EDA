#pragma once
#include "design.h"

// An output port retains its original net name after buffering.
// Map the freshly cut driver-side segment to an internal wire instead.
vector<int> wireId;
void labelNets(){
    wireId.resize(net.size());
    iota(wireId.begin(),wireId.end(),0);
    for(int i=firstIO;i<nOrig;i++){
        int p=inst[i].base,a=oldNet[p],b=pin[p].net;
        if(a==b)continue;
        if(a<0||b<nOrigNet||net[b].root!=a||wireId[a]!=a||port(p).out)
            fail("Inconsistent output connection");
        swap(wireId[a],wireId[b]);
    }
}
int wireAt(int p){
    int j=pin[p].net;
    return j<0?j:wireId[j];
}
void writeDef(string path){
    ofstream f(path);
    if(!f)fail("Cannot create DEF");
    f<<headDef<<"COMPONENTS "<<inst.size()-(nOrig-firstIO)<<" ;\n";
    for(int i=0;i<int(inst.size());i++){
        auto &g=inst[i];if(g.io)continue;
        if(g.fixed){f<<"    "<<orig[i].record<<" ;\n";continue;}
        f<<"    - "<<iname(i)<<" "<<g.cell().name<<" + PLACED ( "<<g.x<<" "<<g.y<<" ) "<<orientation(g.flip)<<" ;\n";
    }
    f<<bodyDef<<"NETS "<<net.size()<<" ;\n";
    auto put=[&](int p){
        int i=owner(p);
        if(inst[i].io)f<<" ( PIN "<<orig[i].name<<" )";
        else f<<" ( "<<iname(i)<<" "<<port(p).name<<" )";
    };
    for(int j=0;j<int(net.size());j++){
        auto &n=net[j];
        if(j<nOrigNet&&!n.edited){f<<"    "<<netRecord[j]<<" ;\n";continue;}
        f<<"    - "<<nname(wireId[j]);
        put(n.drv);
        int k=0;for(int p:n.sinks){if(++k%6==0)f<<"\n     ";put(p);}
        f<<" + USE SIGNAL ;\n";
    }
    f<<tailDef;
    f.close();if(!f)fail("DEF write failed");
}

int lookupInst(SV name){
    if(name.starts_with("\\"))name.remove_prefix(1);
    auto f=idByName.find(name);
    if(f!=idByName.end())return f->second;
    string esc;esc.reserve(name.size()+16);
    for(char c:name){
        if(c=='['||c==']')esc+='\\';
        esc+=c;
    }
    auto e=idByName.find(esc);
    return e==idByName.end()?-1:e->second;
}

// The input netlist may express a DEF net as an escaped identifier, a bit
// select, or a member of a concatenation. Keep the original expression for
// the root of each tree and edit only those named pin connections we split.
void writeVerilog(string input,string path){
    string data=readAll(input);
    ofstream f(path);if(!f)fail("Cannot create Verilog");
    SV file=data;
    size_t pos=file.find(';')+1;
    f<<file.substr(0,pos);
    for(int j=nOrigNet;j<int(net.size());j++)f<<"\n wire "<<nname(j)<<";";
    vector<SV> rootWire(nOrigNet);
    vector<bool> seen(firstIO,false);
    int expected=0;
    for(int p=0;p<int(oldNet.size());p++)if(wireAt(p)!=oldNet[p])expected++;
    int missing=0;
    while(true){
        size_t end=file.find(';',pos);if(end==SV::npos)break;
        SV rec=file.substr(pos,end+1-pos);pos=end+1;
        Words l{rec};
        auto master=l.next();
        if(master=="wire"||master=="assign"||master=="input"||master=="output"||master=="inout"||master=="supply0"||master=="supply1"){
            f<<rec;continue;
        }
        SV name=l.next();
        int i=lookupInst(name);
        if(i<0){
            if(missing++<5)logmsg("Unknown Verilog statement: ",rec.substr(0,150));
            f<<rec;continue;
        }
        seen[i]=true;
        auto &g=inst[i];
        // A fixed gate keeps its master and position. Its incoming
        // wires can still be downstream of a new repeater.
        if(g.fixed&&!g.cell().np()){f<<rec;continue;}
        f<<rec.substr(0,master.data()-rec.data())<<g.cell().name;
        SV part=rec.substr(master.data()+master.size()-rec.data());
        bool changed=false;
        for(int p=g.base;p<g.end();p++)if(wireAt(p)!=oldNet[p]){changed=true;break;}
        if(!changed){f<<part;continue;}
        auto edit=[&](int a,SV expr){
            if(a<0)return;
            int p=g.base+a,j=wireAt(p),old=oldNet[p];
            if(old==j)return;
            if(old<0||j<nOrigNet||net[j].root!=old)fail("Invalid rewire");
            expected--;
            rootWire[old]=trim(expr);
            size_t off=expr.data()-part.data();
            f<<part.substr(0,off)<<nname(j);
            part.remove_prefix(off+expr.size());
        };
        SV rest=l.s;
        while(true){
            size_t k=rest.find('.');if(k==SV::npos)break;
            rest.remove_prefix(k+1);k=rest.find('(');if(k==SV::npos)break;
            SV tag=trim(rest.substr(0,k));
            rest.remove_prefix(k+1);k=rest.find(')');
            if(k==SV::npos)fail("Pin syntax");
            SV expr=trim(rest.substr(0,k));
            rest.remove_prefix(k+1);
            if(expr.starts_with("{")){
                Words list{expr.substr(1,expr.size()-2)};
                int index=count(list.s.begin(),list.s.end(),',');
                while(!list.s.empty()){
                    SV item=trim(list.take(','));
                    edit(g.cell().index(string(tag)+"["+to_string(index--)+"]"),item);
                }
            }else edit(g.cell().index(tag),expr);
        }
        f<<part;
    }
    int notFound=0;
    for(int i=0;i<firstIO;i++)if(!seen[i]&&!inst[i].fixed){
        if(notFound++<5)logmsg("No Verilog instance ",orig[i].name);
    }
    if(notFound||expected)fail("Verilog unmatched: "+to_string(notFound)+" pins: "+to_string(expected));
    for(int i=nOrig;i<int(inst.size());i++){
        auto &g=inst[i];int a=wireAt(g.base),b=wireAt(g.out());
        auto signal=[&](int j){
            if(j<nOrigNet){
                if(rootWire[j].empty())fail("Missing root wire");
                f<<rootWire[j]<<" ";
            }else f<<nname(j);
        };
        f<<"\n "<<g.cell().name<<" "<<iname(i)<<" (.A(";
        signal(a);
        f<<"), .Y(";
        signal(b);
        f<<"));";
    }
    f<<file.substr(pos);f.close();if(!f)fail("Verilog write failed");
}
void emit(string input,string out){
    labelNets();
    #pragma omp parallel sections num_threads(2)
    {
        #pragma omp section
        writeDef(out+".def");
        #pragma omp section
        writeVerilog(input+"/contest.v",out+".v");
    }
    logmsg("Saved ",out," with ",inst.size()-nOrig," new cells");
}
