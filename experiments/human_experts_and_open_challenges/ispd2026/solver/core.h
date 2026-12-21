#pragma once
#include <bits/stdc++.h>
#include <omp.h>
using namespace std;
using SV=string_view;
namespace fs=std::filesystem;
static const double startTime=omp_get_wtime();
double elapsed(){return omp_get_wtime()-startTime;}
template<class...T> void logmsg(T&&...a){
    cerr<<fixed<<setprecision(6)<<"["<<elapsed()<<"] ";
    (cerr<<...<<a)<<'\n';
}
[[noreturn]] void fail(string msg){throw runtime_error(msg);}
string readAll(string path){
    ifstream f(path,ios::binary|ios::ate);
    if(!f)fail("Cannot read "+path);
    string s; s.resize(f.tellg()); f.seekg(0);
    if(!f.read(s.data(),s.size()))fail("Short read "+path);
    return s;
}
vector<string> files(string dir,string ext){
    vector<string> v;
    for(auto &e:fs::directory_iterator(dir))if(e.path().extension()==ext)v.push_back(e.path());
    sort(v.begin(),v.end());
    return v;
}
int num(SV s){int n=0;from_chars(s.data(),s.data()+s.size(),n);return n;}
float realnum(SV s){float n=0;from_chars(s.data(),s.data()+s.size(),n);return n;}
SV trim(SV s){
    while(s.size()&&s.front()<=' ')s.remove_prefix(1);
    while(s.size()&&s.back()<=' ')s.remove_suffix(1);
    return s;
}
struct Words {
    SV s;
    SV next(){
        size_t p=0;
        while(p<s.size()&&s[p]<=' ')++p;
        s.remove_prefix(p);
        p=0;
        while(p<s.size()&&s[p]>' ')++p;
        SV t=s.substr(0,p); s.remove_prefix(p); return t;
    }
    SV through(SV a){
        while(!s.empty())if(next()==a)return a;
        return {};
    }
    SV take(char c){
        size_t p=s.find(c);
        if(p==SV::npos){auto t=s;s={};return t;}
        auto t=s.substr(0,p);s.remove_prefix(p+1);return t;
    }
    int n(){return num(next());}
    float f(){return realnum(next());}
};
struct Point {
    float x=0,y=0;
    Point operator+(Point b)const{return {x+b.x,y+b.y};}
    Point operator-(Point b)const{return {x-b.x,y-b.y};}
    Point operator*(float f)const{return {x*f,y*f};}
    float dist(Point b)const{return abs(x-b.x)+abs(y-b.y);}
};
struct Box {
    float x=1e15,y=1e15,u=-1e15,v=-1e15;
    void add(Point p){
        x=min(x,p.x);y=min(y,p.y);u=max(u,p.x);v=max(v,p.y);
    }
    float w()const{return max(u-x,0.f);}
    float h()const{return max(v-y,0.f);}
    float hp()const{return w()+h();}
    Point center()const{return {(x+u)/2,(y+v)/2};}
};
constexpr float INF=1e12;
using RF=array<float,2>;
float worst(RF a){return max(a[0],a[1]);}
float meanrf(RF a){return (a[0]+a[1])*.5f;}
struct Table{
    int n=0,m=0;
    float x[8]={},y[8]={},z[8][8]={};
    struct Location { int i,j; float u,v; };
    bool sameGrid(const Table &t)const{
        return n==t.n&&m==t.m&&n>0&&equal(x,x+n,t.x)&&equal(y,y+m,t.y);
    }
    Location locate(float a,float b)const{
        int i=0,j=0;
        while(i+2<n && a>x[i+1])++i;
        while(j+2<m && b>y[j+1])++j;
        float u=n<2?0:(a-x[i])/(x[i+1]-x[i]),v=m<2?0:(b-y[j])/(y[j+1]-y[j]);
        return {i,j,u,v};
    }
    float value(Location pos)const{
        auto [i,j,u,v]=pos;
        float f=z[i][j]+v*(z[i][j+1]-z[i][j]);
        float g=z[i+1][j]+v*(z[i+1][j+1]-z[i+1][j]);
        return f+u*(g-f);
    }
    float get(float a,float b)const{
        return n?value(locate(a,b)):0.f;
    }
    void merge(const Table &b){
        if(!n){*this=b;return;}
        for(int i=0;i<n;i++)for(int j=0;j<m;j++)
            z[i][j]=max(z[i][j],b.get(x[i],y[j]));
    }
};
struct Arc {
    int input=-1, sense=0; // +1 positive, -1 negative, 0 both
    Table delay[2],slew[2];
    // Liberty usually gives delay and transition on the same grid.
    // Share the interpolation coordinates only when the axes match.
    bool shared[2]={};
    pair<float,float> lookup(int r,float s,float c)const{
        if(!shared[r])return {delay[r].get(s,c),slew[r].get(s,c)};
        auto pos=delay[r].locate(s,c);
        return {delay[r].value(pos),slew[r].value(pos)};
    }
};
struct Port {
    string name;
    bool out=false,clk=false;
    Point offset;
    RF cap={0,0},setup={0,0};
    float limit=1e8;
    vector<Arc> arcs;
    vector<unsigned char> truth;
    vector<Table> constraints;
    bool async=false;
    float check(int r,float slew)const{
        if(constraints.empty())return setup[r];
        if(!constraints[r].n)return -INF;
        return constraints[r].get(clamp(slew,0.f,400.f),0);
    }
    // Energy per transition in fJ, sampled at a representative load.
    float energy=0,slope=0;
    float avgCap()const{return meanrf(cap);}
};
int bufferGroup=-2;
struct Master {
    // Conditional leakage in pW. The mask selects pins named in the guard.
    struct LeakState {int mask, bits; float value;};vector<LeakState> states;
    string name;
    int w=0,h=0,group=-1,vt=0,ni=0;
    bool seq=false,macro=false,buf=false,inv=false,tie=false;
    vector<Port> ports;
    float leak=0,sumCap=0;
    int index(SV s)const{
        for(int j=0;j<int(ports.size());j++)if(ports[j].name==s)return j;
        return -1;
    }
    int np()const{return int(ports.size());}
    bool repeater()const{return group==bufferGroup;}
    bool softOK()const{return buf||inv;}
};
vector<Master> lib;
unordered_map<string,int> mid;
vector<vector<int>> groups;
int piMaster,poMaster;
int dbu=1000,sx=54,sy=270;
float scale=0.001f,wireC=.173323f,wireR=.0323151f;
struct Inst {
    int m=-1,base=0;
    int x=0,y=0;
    unsigned char flip=0; // bit 0 = mirror left/right, bit 1 = upside down
    bool fixed=false,io=false;
    Master& cell()const{return lib[m];}
    int end() const{return base+cell().np();}
    int out() const{return base+cell().ni;}
    Point center()const{return {(x+.5f*cell().w)*scale,(y+.5f*cell().h)*scale};}
};
struct Original {
    SV name,record;
    int m,x,y;
};
struct Pin {
    int inst=-1,net=-1;
};
struct Net {
    int drv=-1;
    vector<int> sinks;
    bool clock=false,unsafe=false,edited=false;
    int root=-1;
};
vector<Inst> inst;
vector<Pin> pin;
vector<Net> net;
vector<Original> orig;
vector<SV> netName,netRecord;
vector<int> oldNet;
int firstIO,nOrig,nOrigNet;
struct Row{int x,y,n;bool fs;};
struct Rect{int x,y,u,v;bool soft;};
vector<Row> rows;
vector<Rect> blocks;
unordered_map<SV,int> ioByName;
struct IOData {
    float arrival=0,delay=0,tran=0,load=0;
    int driver=-1,domain=-1;
    bool inputTimed=false,outputTimed=false,clock=false,fall=false,cut=false;
    int cycles=1;
};
struct Clock{string name;float period,unc=0,rise=0,fall=0;};
vector<vector<int>> clockCycles;
vector<int> clockTag;
float maxTransition=320;
vector<IOData> ioData;
vector<Clock> clocks;
float period=1000,uncertainty=0;
int maxFanout=100000000;
IOData& io(int i){return ioData[i-firstIO];}
int owner(int p){return pin[p].inst;}
Inst &gate(int p){return inst[owner(p)];}
Port &port(int p){auto &g=gate(p);return g.cell().ports[p-g.base];}
Point loc(int p){
    auto &g=gate(p);
    auto &m=g.cell();
    Point a=m.ports[p-g.base].offset;
    return {g.x*scale+((g.flip&1)?m.w*scale-a.x:a.x),g.y*scale+((g.flip&2)?m.h*scale-a.y:a.y)};
}
float cap(int p){int i=owner(p);return inst[i].io?io(i).load:port(p).avgCap();}
int addInst(int m,int x,int y,int flip=0,bool fixed=false,bool io=false){
    int id=inst.size();
    inst.push_back({m,int(pin.size()),x,y,(unsigned char)flip,fixed,io});
    pin.insert(pin.end(),lib[m].np(),Pin{id,-1});
    return id;
}
int orient(SV s){return s=="N"?0:s=="FN"?1:s=="FS"?2:3;}
const char* orientation(int f){return array{"N","FN","FS","S"}[f];}
string prefix="pdOpt_";
string iname(int i){return i<nOrig?string(orig[i].name):prefix+"b"+to_string(i-nOrig);}
string nname(int n){return n<nOrigNet?string(netName[n]):prefix+"w"+to_string(n-nOrigNet);}

