#pragma once
#include "sta.hpp"
// Critical-path lookahead through unate gate chains. A section maps its input
// x to mux(x, F(0), F(1)). Cofactors are built by truth-table reduction,
// with the two constants represented by negative indices.
using Word=uint64_t;
struct Prefix {
    Circuit &d;
    Library &lib;
    using Key=pair<int,Word>;
    struct Match {Master*m;vector<int> perm;int output;};
    map<Key,Match> lookup;
    map<Master*,Word> truth;
    map<Master*,vector<int>> inputs;
    int count=0;
    vector<int> created;
    static Word full(int n){return n>=6?~Word(0):(Word(1)<<(1<<n))-1;}
    static int bit(Word w,int i){return (w>>i)&1;}
    Prefix(Circuit &d,Library &lib,istream &is):d(d),lib(lib){
        string name;Word t;
        while(is>>name>>t){
            if(d.forbidden.count(name))continue;
            auto &m=d.lib.at(name);
            truth[&m]=t;
            int o=-1;
            for(int p=0;p<int(m.ports.size());p++)
                if(m.ports[p].out)o=p;else inputs[&m].push_back(p);
            int n=inputs[&m].size();
            if(m.drive!=1||o<0)continue;
            vector<int> v(n);iota(v.begin(),v.end(),0);
            do{
                Word code=0;
                for(int k=0;k<(1<<n);k++){
                    int j=0;
                    for(int b=0;b<n;b++)j|=((k>>v[b])&1)<<b;
                    code|=Word(bit(t,j))<<k;
                }
                lookup.emplace(Key{n,code},Match{&m,v,o});
            }while(next_permutation(v.begin(),v.end()));
        }
    }
    // Emit one new gate, or substitute the driver on an existing wire.
    int emit(Match mat,const vector<int>&xs,int wire=-1){
        int i=d.cells.size();
        string tag=to_string(++count);
        if(wire<0){
            wire=d.nets.size();d.nets.push_back({"pnr_la_w"+tag,false,{}});
        }else{
            auto &n=d.nets[wire];
            auto &c=d.cells[n.pins[0].i];
            for(int p:inputs[c.m]){
                auto &pins=d.nets[c.nets[p]].pins;
                pins.erase(remove_if(pins.begin(),pins.end(),[&](Term t){return t.i==n.pins[0].i;}),pins.end());
            }
            c.io=true;
            n.pins.erase(n.pins.begin());
        }
        Cell c{"pnr_la_g"+tag,mat.m,d.core.center(),0,false,0,{}};
        c.nets.resize(mat.m->ports.size());
        for(int k=0;k<int(mat.perm.size());k++){
            int j=xs[mat.perm[k]],p=inputs[mat.m][k];
            if(j<0)throw runtime_error("Unmapped constant");
            c.nets[p]=j;d.nets[j].pins.push_back({i,p});
        }
        c.nets[mat.output]=wire;
        auto &net=d.nets[wire];
        net.pins.insert(net.pins.begin(),{i,mat.output});
        d.logic.push_back(i);d.cells.push_back(move(c));
        return wire;
    }
    int gate(Word t,vector<int> xs){
        int n=xs.size();
        // Collapse tied literals and redundant variables. The mask order is little endian.
        for(int b=n-1;b>=0;b--){
            int same=find(xs.begin(),xs.begin()+b,xs[b])-xs.begin();
            if(xs[b]>=0&&same==b)continue;
            Word z=0;
            for(int k=0;k<(1<<(n-1));k++){
                int v=xs[b]<0?-1-xs[b]:(k>>same)&1;
                int j=(k&((1<<b)-1))|((k>>b)<<(b+1))|(v<<b);
                z|=Word(bit(t,j))<<k;
            }
            xs.erase(xs.begin()+b);n--;t=z;
        }
        if(t==0)return -1;
        if(t==full(n))return -2;
        for(int b=n-1;b>=0;b--){
            bool relevant=false;Word z=0;
            for(int k=0;k<(1<<(n-1));k++){
                int j=(k&((1<<b)-1))|((k>>b)<<(b+1));
                if(bit(t,j)!=bit(t,j|(1<<b))){relevant=true;break;}
                z|=Word(bit(t,j))<<k;
            }
            if(!relevant){xs.erase(xs.begin()+b);n--;t=z;}
        }
        if(n==1&&t==2)return xs.front();
        auto it=lookup.find({n,t});
        if(it!=lookup.end())return emit(it->second,xs);
        auto jt=lookup.find({n,full(n)^t});
        if(jt!=lookup.end())return gate(1,{emit(jt->second,xs)});
        if(n==2){
            for(int flip=1;flip<4;flip++){
                Word v=0;
                for(int k=0;k<4;k++)v|=Word(bit(t,k^flip))<<k;
                auto jt=lookup.find({n,v});
                if(jt==lookup.end())continue;
                for(int k=0;k<2;k++)if(flip&(1<<k))xs[k]=gate(1,{xs[k]});
                return emit(jt->second,xs);
            }
            throw runtime_error("missing two-input truth table");
        }
        // Decompose a reducible series/parallel pair.
        for(int a=0;a<n;a++)for(int b=a+1;b<n;b++)for(int op:{8,14}){
            Word z=0,seen=0;bool valid=true;
            for(int k=0;k<(1<<n);k++){
                int v=bit(op,2*((k>>a)&1)+((k>>b)&1));
                int j=(k&((1<<b)-1))|((k>>(b+1))<<b);
                j=(j&~(1<<a))|(v<<a);
                if(bit(seen,j)&&bit(z,j)!=bit(t,k)){valid=false;break;}
                seen|=Word(1)<<j;z|=Word(bit(t,k))<<j;
            }
            if(valid){
                xs[a]=gate(op,{xs[a],xs[b]});xs.erase(xs.begin()+b);return gate(z,xs);
            }
        }
        int sel=xs.back();xs.pop_back();
        int a=gate(t&full(n-1),xs),b=gate(t>>(1<<(n-1)),xs);
        return gate(202,{a,b,sel});
    }
    void prune(){
        vector<int> todo;
        auto dead=[&](int j){
            auto &v=d.nets[j].pins;
            if(v.size()!=1)return false;
            Cell &c=d.cells[v[0].i];
            return !c.io&&!c.m->seq&&truth.count(c.m)&&!c.m->block;
        };
        for(int j=0;j<int(d.nets.size());j++)if(dead(j))todo.push_back(j);
        while(!todo.empty()){
            int j=todo.back();todo.pop_back();if(!dead(j))continue;
            int i=d.nets[j].pins[0].i;Cell &c=d.cells[i];
            for(int p:inputs[c.m]){
                int k=c.nets[p];auto &v=d.nets[k].pins;
                v.erase(remove_if(v.begin(),v.end(),[&](Term t){return t.i==i;}),v.end());
                if(dead(k))todo.push_back(k);
            }
            c.io=true;d.nets[j].pins.clear();
        }
        d.logic.erase(remove_if(d.logic.begin(),d.logic.end(),[&](int i){return d.cells[i].io;}),d.logic.end());
        d.link();
    }
    int direction(int j,int prev){
        auto &n=d.nets[j];auto &c=d.cells[n.pins[0].i];
        if(!truth.count(c.m)||c.io||c.m->seq)return 0;
        bool inc=false,dec=false;
        auto &pins=inputs[c.m];
        Word t=truth[c.m];
        for(int r=0;r<int(pins.size());r++)if(c.nets[pins[r]]==prev){
            for(int k=0;k<(1<<pins.size());k++)if(!(k&(1<<r))){
                int delta=bit(t,k|(1<<r))-bit(t,k);
                inc|=delta>0;dec|=delta<0;
            }
        }
        return int(inc)-int(dec);
    }
    void accelerate(vector<int> path,int l,int r){
        // Compose in both polarities. For a decreasing section
        // y = !(!F0 | (x & !F1)), a single late-input stage.
        int lo=-1,hi=-2,phase=1;
        for(int k=l+1;k<=r;k++){
            int j=path[k],prev=path[k-1];
            phase*=direction(j,prev);
            auto &c=d.cells[d.nets[j].pins[0].i];
            Word t=truth.at(c.m);
            vector<int>a,b;
            for(int p:inputs[c.m]){
                int x=c.nets[p];
                a.push_back(x==prev?lo:x);b.push_back(x==prev?hi:x);
            }
            if(k==r&&phase<0)t^=full(a.size());
            lo=gate(t,a);hi=gate(t,b);
        }
        int x=path[l],j=path[r];
        if(lo>=0&&hi>=0){
            if(phase<0)emit(lookup.at({3,21}),{lo,hi,x},j);
            else emit(lookup.at({3,202}),{lo,hi,x},j);
        }else if(lo<0&&hi>=0){
            // Normalized cofactors increase monotonically with x.
            emit(lookup.at({2,phase<0?7:8}),{x,hi},j);
        }else if(hi<0&&lo>=0){
            emit(lookup.at({2,phase<0?1:14}),{x,lo},j);
        }
    }
    void run(int rounds){
        STA timer(d,lib);timer.wirecap=0;timer.wireR=0;
        int first=d.cells.size();
        int batch=setting("LOOK_BATCH",1);
        for(int it=0;it<rounds;it++){
            timer.analyze(-1);auto &ts=timer.t;
            if(timer.ends.empty()||timer.ends[0].slack>setting("LOGIC_GOAL",.10)*d.period)break;
            // Screen bottlenecks as well as endpoints. A fast side input
            // may be hidden by the currently dominant parallel path.
            struct Choice {vector<int> v;int l=-1,r=-1;double gain=0,score=-1e8;} pick;
            vector<Choice> extra;
            double cutoff=setting("LOGIC_GOAL",.10)*d.period;
            bool expand=setting("CONE_PATHS",0);
            vector<Endpoint> sources{timer.ends.front()};
            if(expand){
                set<int> seen{timer.ends.front().j};
                for(auto e:timer.ends)if(e.slack<cutoff&&seen.insert(e.j).second)sources.push_back(e);
                for(int j:timer.order)if(ts[j].slack<cutoff&&d.nets[j].pins.size()>8&&!seen.count(j))
                    for(int p:{0,1})sources.push_back({ts[j].setup[p],j,p,0,0});
            }
            double minGain=setting("MINGAIN",.06);
            for(auto end:sources){
            if(end.slack>=cutoff)continue;
            vector<int> path;
            for(int p=2*end.j+end.p;p>=0;){
                auto &c=d.cells[d.nets[p/2].pins.front().i];
                if(c.io||c.m->seq)break;
                path.push_back(p/2);p=ts[p/2].late[p%2].prev;
            }
            reverse(path.begin(),path.end());
            double best=0;int l=-1,r=-1;
            auto at=[&](int j){return max(ts[j].late[0].a,ts[j].late[1].a);};
            for(int a=0;a+4<int(path.size());a++){
                int phase=1;
                double side=-1e6;
                for(int b=a+1;b<int(path.size())&&b<=a+int(setting("GROUP",7));b++){
                    int j=path[b],x=path[b-1];
                    phase*=direction(j,x);if(!phase)break;
                    int i=d.nets[j].pins[0].i;
                    if((i>=first&&!setting("DEEP",0))||d.nets[j].pins.size()>9)break;
                    Cell &c=d.cells[i];
                    for(int k:inputs[c.m])if(c.nets[k]!=x)
                        side=max(side,at(c.nets[k]));
                    side+=.033;
                    if(b-a<4)continue;
                    double gain=at(j)-max(at(path[a]),side)-(phase<0?.040:.070);
                    if(gain>best)best=gain,l=a,r=b;
                }
            }
            if(l<0||best<minGain)continue;
            double score=min(best,.27)*.44-end.slack;
            if(batch>1)extra.push_back({path,l,r,best,score});
            if(score>pick.score)pick={move(path),l,r,best,score};
            }
            auto &[path,l,r,best,score]=pick;
            if(l<0)break;
            cerr<<"Lookahead "<<it<<" slack "<<timer.ends[0].slack<<" path "<<path.size()<<" "<<l<<".."<<r<<" gain "<<best<<" area "<<d.area()<<endl;
            if(batch<=1)accelerate(path,l,r);
            else{
                stable_sort(extra.begin(),extra.end(),[](auto &a,auto &b){return a.score>b.score;});
                set<int> used;
                int num=0;
                for(auto &x:extra){
                    if(x.score<extra.front().score-setting("LOOK_WINDOW",.12))break;
                    bool ok=true;
                    for(int k=x.l;k<=x.r;k++)if(used.count(x.v[k]))ok=false;
                    if(!ok)continue;
                    accelerate(x.v,x.l,x.r);
                    for(int k=x.l;k<=x.r;k++)used.insert(x.v[k]);
                    if(++num>=batch||it+num>=rounds)break;
                }
                it+=num-1;
            }
            prune();
        }
        timer.analyze(setting("PATHS",0));
    }
};
