#pragma once
#include "butterfly.hpp"
#include "enable.hpp"

// Find bank selectors expressed with mixed output polarity and selectors
// whose positive and negative literals were synthesized separately.
struct Shuffle:Butterfly {
    using Butterfly::Butterfly;
#include "observe.hpp"
    // A pair of opposing gates on identical arguments is a single free
    // Boolean variable. Never assume a relationship between state outputs.
    pair<vector<int>,vector<int>> selectors(const vector<int> &sel){
        set<int> pool;
        function<void(int,int)> add=[&](int j,int depth){
            if(depth)for(int a:args(j))if(a>=0){pool.insert(a);add(a,depth-1);}
        };
        for(int x:sel)add(x,3);
        if(pool.size()>60)return {};
        map<int,int> opposite;
        for(int x:pool){
            auto u=args(x);if(u.empty())continue;
            sort(u.begin(),u.end());
            for(int y:pool)if(y>x){
                auto v=args(y);if(v.size()!=u.size())continue;
                sort(v.begin(),v.end());
                if(u!=v)continue;
                bool ok=true;
                for(int k=0;k<(1<<u.size());k++){
                    map<int,int> fixed;
                    for(int b=0;b<int(u.size());b++)fixed[u[b]]=k>>b&1;
                    if(eval(x,fixed,1)+eval(y,fixed,1)!=1){ok=false;break;}
                }
                if(ok){opposite[x]=y;opposite[y]=x;}
            }
        }
        for(int a:pool)for(int b:pool)if(a<b)for(int c:pool)if(b<c){
            vector<int> cut{a,b,c},idx;
            bool ok=true;
            for(int x:cut)if(opposite.count(x)&&find(cut.begin(),cut.end(),opposite[x])!=cut.end())ok=false;
            for(int k=0;k<8&&ok;k++){
                map<int,int> fixed;
                for(int i=0;i<3;i++){
                    int x=cut[i];fixed[x]=k>>i&1;
                    if(opposite.count(x))fixed[opposite[x]]=1-fixed[x];
                }
                int result=-1;
                for(int x:sel){
                    int v=eval(x,fixed,4);
                    if(v<0||(v&&result>=0)){ok=false;break;}
                    if(v)result=x;
                }
                if(result<0)break;
                idx.push_back(result);
            }
            if(ok&&set<int>(idx.begin(),idx.end()).size()==8)return {cut,idx};
        }
        return {};
    }
    int reduce(bool invert){
        map<vector<int>,vector<Function>> blocks;
        map<vector<int>,pair<vector<int>,vector<int>>> decoded;
        int seen=0,done=0;
        double before=d.area();
        for(int j=0;j<int(d.nets.size());j++){
            auto v=args(j);
            if(v.size()!=4||tt(j)!=(invert?0x8000:0x7fff))continue;
            map<int,int> row;
            for(int x:v){
                auto q=args(x);
                if(q.size()!=4||fo(x)!=1||tt(x)!=0x0777)break;
                for(int k:{0,2}){
                    int p=q[k],r=q[k+1];
                    if(fo(p)<fo(r))swap(p,r);
                    if(fo(p)>16&&fo(r)<=16)row[p]=r;
                }
            }
            if(row.size()!=8)continue;
            vector<int> sel,data;
            for(auto [c,x]:row){sel.push_back(c);data.push_back(x);}
            if(!decoded.count(sel))decoded[sel]=selectors(sel);
            auto &[cut,order]=decoded[sel];if(cut.empty())continue;
            sort(data.begin(),data.end());
            Function f{j,cut,{}};
            for(int x:order)f.data.push_back(row.at(x));
            blocks[data].push_back(move(f));seen++;
        }
        for(auto &[data,rows]:blocks){
            if(rows.size()<4)continue;
            set<int> used;
            for(auto &r:rows)for(int j:r.ctrl)used.insert(j);
            if(used.size()>6)continue;
            vector<int> seq(used.begin(),used.end());
            Tree best;
            do {
                Tree t{int(d.nets.size()),{},{},{}};
                for(auto &r:rows){
                    vector<int> v=r.data;
                    int mask=0;
                    for(int x:seq){
                        int k=find(r.ctrl.begin(),r.ctrl.end(),x)-r.ctrl.begin();
                        if(k>=3)continue;
                        mask|=1<<k;
                        for(int p=0;p<8;p++)if(!(p&mask))v[p]=t.mux(v[p],v[p|(1<<k)],x);
                    }
                    t.outputs.push_back(v[0]);
                }
                if(best.nodes.empty()||t.nodes.size()<best.nodes.size())best=move(t);
                if(best.nodes.size()==3*rows.size())break;
            }while(next_permutation(seq.begin(),seq.end()));
            if(best.nodes.size()>3*rows.size())continue;
            // Bind the final stage to the original outputs when possible.
            vector<int> ids(best.nodes.size(),-1);
            if(!invert){
                for(int k=0;k<int(rows.size());k++){
                    int id=best.outputs[k]-best.base;
                    if(id>=0)ids[id]=rows[k].j;
                }
                if(std::count(ids.begin(),ids.end(),-1)+rows.size()!=ids.size())continue;
            }
            auto resolve=[&](int j){return j<best.base?j:ids[j-best.base];};
            for(int k=0;k<int(ids.size());k++){
                auto [a,b,c]=best.nodes[k];
                ids[k]=emit(lookup.at({3,202}),{resolve(a),resolve(b),c},ids[k]);
            }
            if(invert)for(int k=0;k<int(rows.size());k++)
                emit(lookup.at({1,1}),{resolve(best.outputs[k])},rows[k].j);
            vector<int> roots;
            for(auto &r:rows)roots.push_back(r.j);
            int start=d.nets.size();
            collapse(roots,setting(invert?"SHUFFLE_NEG":"SHUFFLE_POS",0),invert);
            if(!invert&&setting("OBSERVE",0)){
                RowSet set{roots,{}};
                for(int j=start;j<int(d.nets.size());j++)
                    if(args(j).size()==4&&tt(j)==0x0777)set.products.push_back(j);
                if(!set.products.empty())fresh.push_back(move(set));
            }
            done+=rows.size();
        }
        prune();cerr<<"Shuffle polarity "<<invert<<" reduced "<<done<<" of "<<seen<<" area delta "<<d.area()-before<<endl;
        return done;
    }
};
