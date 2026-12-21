// Local RC screening on the solver's own DEF dialect. See rc.py for
// the independent Python implementation. All lengths here are in DBU
// until computing branch RC. Values are kOhm, fF and ns.
#include <bits/stdc++.h>
using namespace std;
using Point=array<int,3>;
struct Layer {double r,c,via;int pitch[2];};
struct Pin {double cap;vector<array<int,5>> box;};
struct Master {int w,h,block;unordered_map<string,Pin> pins;};
struct Cell {Master *m;int x,y;bool mx,my;};
struct Term {Point p;double cap;};
struct Line {Point a,b;};
struct Net {
    string name;
    vector<Term> terms;
    vector<Point> cuts;
    vector<Line> wires;
    long long length=0,nearby=0;
};
struct Span {int lo,hi,id;};
using Rows=map<int,vector<Span>>;
struct Extraction {
    Layer metal[11]{};
    double units,neighbor,ceiling;
    unordered_map<string,Master> masters;
    unordered_map<string,Cell> cells;
    unordered_map<string,Point> ports;
    vector<Net> nets;
    Rows lines[11][2];
    void library(istream &in){
        in.exceptions(ios::failbit|ios::badbit);
        in>>units>>neighbor>>ceiling;
        for(int i=1;i<=10;i++){
            auto &m=metal[i];in>>m.r>>m.c>>m.via>>m.pitch[0]>>m.pitch[1];
        }
        string s;int n;in>>n;
        while(n--){in>>s;auto &p=ports[s];in>>p[0]>>p[1]>>p[2];}
        in>>n;
        while(n--){
            in>>s;auto &m=masters[s];int count;
            in>>m.w>>m.h>>m.block>>count;
            while(count--){
                in>>s;auto &p=m.pins[s];int k;
                in>>p.cap>>k;p.box.resize(k);
                for(auto &b:p.box)for(int &v:b)in>>v;
            }
        }
    }
    void terminals(Net &net,const vector<pair<string,string>>&pins){
        size_t contact=0;
        for(auto &[i,name]:pins){
            if(i=="PIN"){net.terms.push_back({ports.at(name),0.});continue;}
            auto c=cells.at(i);auto &m=*c.m;
            auto &p=m.pins.at(name);
            Point t;
            if(m.block){
                auto [z,x,y,a,b]=p.box.at(0);
                t={z,c.x+(c.mx?2*m.w-x-a:x+a)/2,c.y+(c.my?2*m.h-y-b:y+b)/2};
            }else{
                while(contact<net.cuts.size()&&net.cuts[contact][0]!=1)contact++;
                t=net.cuts.at(contact++);
                int x=t[1]-c.x,y=t[2]-c.y;
                if(c.mx)x=m.w-x;
                if(c.my)y=m.h-y;
                if(none_of(p.box.begin(),p.box.end(),[&](const auto &box){
                    return box[0]==1&&box[1]<=x&&x<=box[3]&&box[2]<=y&&y<=box[4];
                }))throw runtime_error("M1 access outside pin on "+net.name);
            }
            net.terms.push_back({t,p.cap});
        }
    }
    void read(istream &in){
        in.exceptions(ios::failbit|ios::badbit);
        string s,u,i,m,o;
        do{getline(in,s);}while(s.find("COMPONENTS ")!=0);
        int count=stoi(s.substr(11));
        cells.reserve(count);
        while(count--){
            int x,y;
            in>>s>>i>>m>>s>>s>>s>>x>>y>>s>>o>>s;
            cells.emplace(i,Cell{&masters.at(m),x,y,o=="FN"||o=="S",o=="FS"||o=="S"});
        }
        do{getline(in,s);}while(s.find("NETS ")!=0);
        count=stoi(s.substr(5));
        nets.reserve(count);
        for(int id=0;id<count;id++){
            auto &net=nets.emplace_back();
            in>>s>>net.name>>s;
            vector<pair<string,string>> pins;
            while(s=="("){
                in>>i>>m>>u>>s;
                pins.emplace_back(i,m);
            }
            if(s!="+")throw runtime_error("Bad net header "+net.name);
            in>>s>>u>>s;
            while(s!=";"){
                if(s=="+")in>>s;
                if(s!="ROUTED"&&s!="NEW")throw runtime_error("Bad routing record "+net.name);
                in>>m;
                int z=stoi(m.substr(5)),x,y,a,b;
                if(z<1||z>10)throw runtime_error("Invalid layer");
                in>>s>>x>>y>>s>>s;
                if(s=="("){
                    in>>a>>b>>s;
                    if(x!=a&&y!=b)throw runtime_error("Diagonal segment");
                    if(x!=a||y!=b){
                        int axis=x==a?0:1;
                        int coord=axis?y:x;
                        auto [lo,hi]=minmax(axis?x:y,axis?a:b);
                        lines[z][axis][coord].push_back({lo,hi,id});
                        net.wires.push_back({{z,min(x,a),min(y,b)},{z,max(x,a),max(y,b)}});
                        net.length+=hi-lo;
                    }
                }else if(s.find("via")==0&&z<10)net.cuts.push_back({z,x,y});
                else throw runtime_error("Bad cut on "+net.name);
                in>>s;
            }
            if(pins.size()>=2)terminals(net,pins);
        }
        in>>s>>u;
        if(s!="END"||u!="NETS")throw runtime_error("Incomplete signal geometry");
    }
    void coupling(){
        for(int z=1;z<=10;z++)for(int a:{0,1}){
            auto &rows=lines[z][a];
            for(auto &[coord,v]:rows)sort(v.begin(),v.end(),[](auto x,auto y){
                return tie(x.lo,x.hi,x.id)<tie(y.lo,y.hi,y.id);
            });
            for(auto it=rows.begin();it!=rows.end();++it){
                auto &left=it->second;
                for(auto jt=next(it);jt!=rows.end()&&jt->first-it->first<=metal[z].pitch[a];++jt){
                    auto &right=jt->second;
                    size_t i=0,k=0;
                    while(i<left.size()&&k<right.size()){
                        auto x=left[i],y=right[k];
                        int len=min(x.hi,y.hi)-max(x.lo,y.lo);
                        if(len>0&&x.id!=y.id){nets[x.id].nearby+=len;nets[y.id].nearby+=len;}
                        if(x.hi<=y.hi)i++;
                        if(x.hi>=y.hi)k++;
                    }
                }
            }
            rows.clear();
        }
    }
    void extract(const Net &net){
        if(net.terms.empty())return;
        struct Node {double cap=0,r=0,t=0;int parent=-1;vector<pair<int,double>> edges;};
        vector<Node> nodes;
        map<Point,int> ids;
        auto pin=[&](Point p){
            auto [it,ins]=ids.emplace(p,int(ids.size()));
            if(ins)nodes.emplace_back();
            return it->second;
        };
        auto link=[&](Point a,Point b,double r,double c){
            int i=pin(a),j=pin(b);
            nodes[i].edges.emplace_back(j,r);nodes[j].edges.emplace_back(i,r);
            nodes[i].cap+=.5*c;nodes[j].cap+=.5*c;
        };
        for(auto p:net.cuts)link(p,{p[0]+1,p[1],p[2]},metal[p[0]].via,.12);
        int root=pin(net.terms[0].p);
        for(size_t k=1;k<net.terms.size();k++){
            auto &t=net.terms[k];nodes[pin(t.p)].cap+=t.cap;
        }
        // Split oriented runs at every via and terminal on their axis.
        // Keep wire traversal order consistent with the DEF union order.
        map<pair<int,int>,vector<Point>> taps;
        for(auto &[p,id]:ids)taps[{p[0],p[p[0]%2?2:1]}].push_back(p);
        double extra=net.length?neighbor*(net.nearby/units)/(net.length/units):0;
        for(auto [a,b]:net.wires){
            int z=a[0],axis=z%2?1:2;
            auto &points=taps[{z,a[3-axis]}];
            auto extend=[&](Point p){
                double dist=(p[axis]-a[axis])/units;
                link(a,p,dist*metal[z].r,dist*(min(ceiling,metal[z].c)+extra));
                a=p;
            };
            for(auto p:points)if(a<p&&p<b)extend(p);
            extend(b);
        }
        vector<int> order{root};
        nodes[root].parent=root;
        for(size_t i=0;i<order.size();i++){
            int a=order[i];
            for(auto [b,r]:nodes[a].edges)if(nodes[b].parent<0){
                nodes[b].parent=a;nodes[b].r=r;order.push_back(b);
            }
        }
        if(order.size()!=nodes.size())throw runtime_error("Open net "+net.name);
        for(int k=int(order.size())-1;k>0;k--){
            auto &n=nodes[order[k]];nodes[n.parent].cap+=n.cap;
        }
        for(int a:order){
            auto &n=nodes[a];n.t=nodes[n.parent].t+n.r*n.cap*.001;
        }
        double mx=0;
        for(auto &t:net.terms)mx=max(mx,nodes[ids.at(t.p)].t);
        cout<<net.name<<'\t'<<setprecision(5)<<net.length/units<<'\t'<<nodes[root].cap
            <<'\t'<<setprecision(7)<<mx;
        for(size_t k=1;k<net.terms.size();k++)cout<<'\t'<<nodes[ids.at(net.terms[k].p)].t;
        cout<<'\n';
    }
};
int main(int argc,char **argv){
    ios::sync_with_stdio(false);cin.tie(nullptr);
    if(argc!=3)return 2;
    try{
        ifstream lib(argv[1]),def(argv[2]);Extraction db;
        db.library(lib);db.read(def);db.coupling();
        cout<<"net\tlength_um\ttotal_ff\tmax_ns\tsink_delays_ns_in_DEF_order\n"<<fixed;
        for(auto &n:db.nets)db.extract(n);
        if(!cout.flush())return 1;
    }catch(exception &e){cerr<<"RC screening failed: "<<e.what()<<endl;return 1;}
}
