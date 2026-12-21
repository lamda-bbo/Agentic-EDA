#pragma once
#include "factor.hpp"

// Truth-table cuts for shared decoders. Literals are 2*node+polarity,
// with node zero reserved for constants. Never identify the two outputs
// of a state element. Canonicalization only uses combinational identities.
struct BooleanDag {
    using Args=vector<int>;
    struct Gate {Word t;Args in;};
    map<pair<Args,Word>,int> table;
    vector<Gate> nodes{{0,{}}};
    vector<int> value,original;
    using Tree=vector<vector<int>>;
    Factor &f;
    Circuit &d;
    static Word permute(Word t,const Args& a,const Args& vars){
        Word code=0;
        int idx[6],neg[6];
        for(size_t k=0;k<a.size();k++){
            idx[k]=lower_bound(vars.begin(),vars.end(),a[k]&~1)-vars.begin();
            neg[k]=a[k]&1;
        }
        for(int r=0;r<(1<<vars.size());r++){
            int key=0;
            for(int k=int(a.size())-1;k>=0;k--)
                key=2*key+((a[k]<2?0:((r>>idx[k])&1))^neg[k]);
            code|=Word(Prefix::bit(t,key))<<r;
        }
        return code;
    }
    int make(Word t,const Args& a){
        Args vars;
        for(int x:a)if(x>=2)vars.push_back(x&~1);
        sort(vars.begin(),vars.end());vars.erase(unique(vars.begin(),vars.end()),vars.end());
        Word w=permute(t,a,vars);
        for(int i=int(vars.size())-1;i>=0;i--){
            int n=vars.size();bool used=false;Word c=0;
            for(int r=0;r<(1<<(n-1));r++){
                int k=(r&((1<<i)-1))+((r>>i)<<(i+1));
                if(Prefix::bit(w,k)!=Prefix::bit(w,k+(1<<i))){used=true;break;}
                c|=Word(Prefix::bit(w,k))<<r;
            }
            if(!used)vars.erase(vars.begin()+i),w=c;
        }
        int sign=w&1;
        if(vars.empty())return sign;
        if(vars.size()==1)return vars[0]^sign;
        if(sign)w^=Prefix::full(vars.size());
        auto [it,added]=table.emplace(make_pair(vars,w),int(nodes.size()));
        if(added)nodes.push_back({w,vars});
        return 2*it->second+sign;
    }
    BooleanDag(Factor& f,const vector<int>& order):f(f),d(f.d){
        value.resize(d.nets.size(),-1);
        for(int j:order){
            Args v=f.args(j);
            bool leaf=v.empty();
            for(int &x:v){
                if(x<0||value[x]<0){leaf=true;break;}
                x=value[x];
            }
            if(leaf){
                value[j]=2*nodes.size();
                nodes.push_back({0,{}});
            }else value[j]=make(f.tt(j),v);
        }
        original.resize(2*nodes.size(),-1);
        for(int j:order)if(original[value[j]]<0||f.fo(original[value[j]])<f.fo(j))original[value[j]]=j;
    }
    int wire(int x)const{return x<int(original.size())?original[x]:-1;}
    int representative(int lit)const{
        int w=wire(lit);return w>=0?w:wire(lit^1);
    }
    using Cuts=set<Args>;
    // Enumerate all k-feasible cuts of a small combinational cone.
    Cuts cuts(int x,int depth,int width){
        Cuts result{{x}};
        if(!depth||nodes[x/2].in.empty())return result;
        Cuts combo{Args{}};
        for(int y:nodes[x/2].in){
            Cuts next;
            for(auto &v:cuts(y,depth-1,width))for(auto &u:combo){
                Args merged;
                set_union(u.begin(),u.end(),v.begin(),v.end(),back_inserter(merged));
                if(int(merged.size())<=width)next.insert(move(merged));
            }
            combo.swap(next);
            if(combo.empty())break;
        }
        result.insert(combo.begin(),combo.end());return result;
    }
};
struct Columns:BooleanDag {
    using BooleanDag::BooleanDag;
    struct WordLane {
        int root;
        Args data;
        Word code;
        Args fixed;
    };
    // Factor a common function of the selected word after the selection.
    // The other inputs, if any, must be shared across every cofactor.
    bool reduce(int j,const Args& result, WordLane& lane){
        if(set<int>(result.begin(),result.end()).size()!=result.size())return false;
        lane={j,result,2,{}};
        auto shared=[&](int lit){
            int x=representative(lit);
            return x>=0&&(f.fo(x)>=int(result.size())/2||nodes[lit/2].in.empty());
        };
        if(all_of(result.begin(),result.end(),shared))return true;
        Args common=nodes[result[0]/2].in;
        for(int x:result){
            Args v;
            auto &a=nodes[x/2].in;
            set_intersection(a.begin(),a.end(),common.begin(),common.end(),back_inserter(v));
            common.swap(v);
        }
        if(common.empty())return false;
        Word match=0;lane.fixed=common;
        for(int i=0;i<int(result.size());i++){
            int lit=result[i];auto &g=nodes[lit/2];
            if(g.in.size()!=common.size()+1)return false;
            int y=-1;Args v;
            for(int a:g.in){
                int pos=find(common.begin(),common.end(),a)-common.begin();
                if(pos==int(common.size()))y=a;
                v.push_back(2*(pos+1));
            }
            if(y<0)return false;
            Args order(v.size());iota(order.begin(),order.end(),1);for(int &a:order)a*=2;
            Word w=permute(g.t,v,order)^(lit%2?f.full(v.size()):0);
            int shift=1<<common.size();
            if(i==0)match=w;
            if(w==match)lane.data[i]=y;
            else if(((w>>shift)|((w&f.full(common.size()))<<shift))==match)lane.data[i]=y^1;
            else return false;
        }
        lane.code=match;
        return all_of(common.begin(),common.end(),[&](int x){return representative(x)>=0;});
    }
    // Choose the variable order with the fewest distinct subtrees.
    // When selector phases have aliases, prefer the phase already driven.
    map<int,int> built;
    int materialize(int x){
        if(x<2)return -1-x;
        if(wire(x)>=0)return wire(x);
        if(built.count(x))return built[x];
        if(wire(x^1)>=0)return built[x]=f.gate(1,{wire(x^1)});
        auto g=nodes[x/2];
        Args a;
        for(int v:g.in)a.push_back(materialize(v));
        return built[x]=f.gate(g.t^((x&1)?f.full(a.size()):0),a);
    }
    void replace(int j,int source){
        if(j==source)return;
        if(source<0||d.nets[j].pins.empty())throw runtime_error("Invalid decoder leaf");
        auto &p=d.nets[j].pins;
        for(size_t r=1;r<p.size();r++){
            d.nets[source].pins.push_back(p[r]);
            d.cells[p[r].i].nets[p[r].p]=source;
        }
        p.resize(1);
    }
    void build(const Args &inputs,const vector<WordLane>& rows){
        using Key=array<int,3>;
        Args order{0,1,2},best;
        int cost=INT_MAX;
        int rank=0,chosen=int(setting("COLUMN_ORDER",0))%6;
        do{
            map<Key,int> cache;
            for(auto &row:rows){
                Args data=row.data;
                int mask=0;
                for(int b:order){
                    for(int i=0;i<8;i++)if(!(i&(mask|(1<<b)))){
                        Key k{data[i],data[i+(1<<b)],b};
                        data[i]=cache.emplace(k,-1-int(cache.size())).first->second;
                    }
                    mask|=1<<b;
                }
            }
            if(int(cache.size())<cost||(int(cache.size())==cost&&rank==chosen))
                cost=cache.size(),best=order;
            rank++;
        }while(next_permutation(order.begin(),order.end()));
        map<Key,int> cache;
        for(auto &row:rows){
            Args data;
            for(int x:row.data)data.push_back(materialize(x));
            int mask=0;
            for(int b:best){
                for(int i=0;i<8;i++)if(!(i&(mask|(1<<b)))){
                    Key k{data[i],data[i+(1<<b)],b};
                    if(!cache.count(k)){
                        int sel=inputs[b];
                        if(wire(sel)<0)cache[k]=f.gate(202,{k[1],k[0],materialize(sel^1)});
                        else cache[k]=f.gate(202,{k[0],k[1],materialize(sel)});
                    }
                    data[i]=cache[k];
                }
                mask|=1<<b;
            }
            Args v;
            for(int x:row.fixed)v.push_back(materialize(x));
            v.push_back(data[0]);
            replace(row.root,f.gate(row.code,v));
        }
    }
    void run(const vector<int>& order){
        map<Args,pair<int,int>> supports;
        int minimum=setting("COL_FO",64);
        for(int j:order)if(f.fo(j)>=minimum&&!d.nets[j].clk&&value[j]>=2)
            for(auto &a:cuts(value[j]&~1,3,3))if(a.size()==3){
                auto &r=supports[a];r.first++;r.second+=f.fo(j);
            }
        vector<pair<int,Args>> choices;
        for(auto &[a,r]:supports)if(r.first>=5)choices.push_back({-r.second,a});
        sort(choices.begin(),choices.end());if(choices.size()>16)choices.resize(16);
        int n=nodes.size();
        set<int> done;
        for(auto &[score,inputs]:choices){
            const int width=8;
            vector<array<int,width>> vals(n);
            vector<unsigned> deps(n);
            map<Args,vector<WordLane>> lanes;
            int good=0;
            for(int k=1;k<n;k++){
                int idx=find(inputs.begin(),inputs.end(),2*k)-inputs.begin();
                auto gate=nodes[k];
                if(idx<3){
                    for(int r=0;r<width;r++)vals[k][r]=(r>>idx)&1;
                    deps[k]=1u<<idx;continue;
                }
                for(int a:gate.in)deps[k]|=deps[a/2];
                if(!deps[k]){vals[k].fill(2*k);continue;}
                for(int r=0;r<width;r++){
                    Args args;
                    for(int a:gate.in)args.push_back(vals[a/2][r]);
                    vals[k][r]=make(gate.t,args);
                }
                if(deps[k]!=7)continue;
                for(int phase:{0,1}){
                    int j=wire(2*k+phase);
                    if(j<0||done.count(j)||d.nets[j].clk)continue;
                    bool endpoint=false;
                    for(auto p:d.nets[j].pins)if(d.cells[p.i].m->seq)endpoint=true;
                    if(!endpoint||f.fo(j)<1||any_of(d.nets[j].pins.begin()+1,d.nets[j].pins.end(),
                        [&](Term p){return !d.cells[p.i].m->seq;}))continue;
                    Args out;
                    for(int a:vals[k])out.push_back(a^phase);
                    WordLane lane;
                    if(!reduce(j,out,lane))continue;
                    Args key=lane.data;
                    if(any_of(key.begin(),key.end(),[&](int x){return representative(x)<0;}))continue;
                    sort(key.begin(),key.end());
                    lanes[key].push_back(lane);good++;
                }
            }
            cerr<<"Word decoder "<<-score<<" cut";
            for(int x:inputs)cerr<<" "<<d.nets[representative(x)].name;
            map<int,int> hist;
            for(auto &[a,v]:lanes)hist[v.size()]++;
            cerr<<" lanes "<<good<<" widths";
            for(auto [a,b]:hist)cerr<<" "<<a<<"x"<<b;
            cerr<<endl;
            double before=d.area();
            int total=0;
            for(auto &[data,rows]:lanes)if(rows.size()>=size_t(setting("COL_MIN",5))){
                // No dependence between rows. Each replaced wire drives
                // only sequential sinks, never an internal gate.
                build(inputs,rows);
                for(auto &r:rows)done.insert(r.root);
                total+=rows.size();
            }
            if(total){
                f.prune();
                cerr<<"Grouped "<<total<<" outputs area change "<<d.area()-before<<endl;
            }
        }
    }
};
