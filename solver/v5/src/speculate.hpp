#pragma once
#include "factor.hpp"
// Move a common late decision after a reconvergent cone. Each result is
// computed for both values of the delayed input. Use the existing gate
// reducer to propagate the fixed input through all affected branches.
struct Speculate {
    Factor &f;
    Circuit &d;
    STA sta;
    Speculate(Factor &f):f(f),d(f.d),sta(d,f.lib){
        sta.wireR=sta.wirecap=0;
    }
    double at(int j){return max(sta.t[j].late[0].a,sta.t[j].late[1].a);}
    void run(){
        sta.analyze(-1);
        if(sta.ends.empty()||sta.ends[0].slack>0)return;
        int n=d.nets.size();
        vector<int> candidates;
        for(int j:sta.order){
            if(f.fo(j)<setting("SPEC_FAN",24)||at(j)<setting("SPEC_LATE",.26)*d.period||
               sta.t[j].slack>.08*d.period||f.args(j).empty())continue;
            candidates.push_back(j);
            auto c=f.args(j);
            for(int x:c)if(f.fo(x)>1&&at(x)>at(j)-.12&&!f.args(x).empty())
                candidates.push_back(x);
        }
        vector<int> choice;
        int pivot=-1;
        double best=0;
        for(int x:candidates){
            if(at(x)>.62*d.period)continue;
            vector<int> depth(n);
            vector<set<int>> influence(n);
            depth[x]=1;
            vector<int> roots;
            int visits=0;
            for(int j:sta.order){
                if(j==x||sta.t[j].slack>.12*d.period)continue;
                auto &src=d.cells[d.nets[j].pins[0].i];
                if(src.io||src.m->seq)continue;
                for(int a:src.nets)if(a>=0&&a!=j&&depth[a]){
                    depth[j]=max(depth[j],depth[a]+1);
                    if(a==x||f.fo(a)>10)influence[j].insert(j);
                    influence[j].insert(influence[a].begin(),influence[a].end());
                }
                if(!depth[j])continue;
                if(++visits>2500)break;
                bool end=false;
                for(auto t:d.nets[j].pins)if(d.cells[t.i].io||d.cells[t.i].m->seq)end=true;
                if((end||f.fo(j)>12)&&influence[j].size()>=10&&depth[j]>=7){
                    roots.push_back(j);
                    depth[j]=0;
                }
            }
            if(roots.size()>size_t(setting("ROOTS",3))){sort(roots.begin(),roots.end(),[&](int a,int b){return sta.t[a].slack<sta.t[b].slack;});roots.resize(setting("ROOTS",3));}
            if(roots.empty()||roots.size()>12)continue;
            double score=0;
            for(int r:roots)score+=influence[r].size();
            score=at(x)*score/roots.size();
            cerr<<"Reconvergent candidate "<<d.nets[x].name<<" arrival "<<at(x)<<" roots "<<roots.size()<<" score "<<score<<endl;
            if(score>best)best=score,pivot=x,choice=roots;
        }
        if(pivot<0)return;
        // Stop at a common driver where more than one output shares a
        // reduction. Never propagate across a sequential cut point.
        vector<int> depends(n);
        for(int j:sta.order){
            depends[j]=j==pivot;
            auto &src=d.cells[d.nets[j].pins[0].i];
            if(!src.io&&!src.m->seq)
                for(int a:src.nets)if(a>=0)depends[j]|=depends[a];
        }
        vector<int> roots;
        set<int> done;
        function<void(int)> mark=[&](int j){
            if(!done.insert(j).second)return;
            auto args=f.args(j);if(args.empty()||j==pivot)return;
            int num=0,one=-1;
            for(int a:args)if(depends[a])num++,one=a;
            if(num==1&&one!=pivot&&f.fo(one)<10)mark(one);
            else roots.push_back(j);
        };
        for(int j:choice)mark(j);
        vector<array<int,2>> pair(n);
        pair[pivot]={-1,-2};
        set<int> cone;
        function<void(int)> include=[&](int j){
            if(!depends[j]||j==pivot||!cone.insert(j).second)return;
            for(int a:f.args(j))include(a);
        };
        for(int j:roots)include(j);
        if(cone.size()>setting("SPEC_LIMIT",560))return;
        double before=d.area();
        for(int j:sta.order){
            if(!cone.count(j))continue;
            auto args=f.args(j);
            if(args.empty())throw runtime_error("Unsupported decision cone");
            for(int b:{0,1}){
                auto v=args;
                for(int &a:v)if(depends[a])a=pair[a][b];
                pair[j][b]=f.gate(f.tt(j),v);
            }
        }
        for(int j:roots){
            int a=pair[j][0],b=pair[j][1];
            if(a<0||b<0)continue;
            f.emit(f.lookup.at({3,202}),{a,b,pivot},j);
            cerr<<"Speculated "<<d.nets[j].name<<" on "<<d.nets[pivot].name<<"\n";
        }
        f.prune();cerr<<"Decision area "<<d.area()-before<<" cone "<<cone.size()<<endl;
    }
};
