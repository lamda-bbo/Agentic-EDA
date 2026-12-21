#pragma once
#include "decision.hpp"
// Estimate load-dependent delay before spatial synthesis. On the
// paths serving many endpoints, look for a single decision variable
// whose removal lets all other inputs reach a merge point earlier.
// The two candidate cones are built by exact cofactoring.
struct Defer:Decision {
    using Decision::Decision;
    using V=vector<int>;
    void run(int rounds){
        sta.logicFO=setting("LOGFO",.021);
        sta.ideal=true;
        const int limit=setting("DEFER_LIMIT",250);
        set<int> excluded;
        double area=d.area();
        for(int it=0;it<rounds;it++){
            sta.analyze(-1);
            if(sta.ends.empty())break;
            double wns=sta.ends.front().slack;
            cerr<<"Delay model setup "<<wns<<" at "<<d.cells[sta.ends.front().i].name<<endl;
            if(wns>.16*d.period||d.area()-area>setting("DEFER_COST",1600))break;
            int n=d.nets.size();
            vector<V> pred(n);
            vector<double> arrival(n),step(n),count(n);
            V roots;
            for(int j:sta.order){
                arrival[j]=at(j);
                if(sta.t[j].slack>wns+.80)continue;
                pred[j]=f.args(j);
                if(pred[j].empty()||*min_element(pred[j].begin(),pred[j].end())<0){pred[j].clear();continue;}
                double prev=0;
                for(int x:pred[j])prev=max(prev,arrival[x]);
                step[j]=clamp(arrival[j]-prev,.015,.082)+sta.t[j].wire*.25;
            }
            for(auto &e:sta.ends){
                if(e.slack>wns+.48)break;
                for(int r=2*e.j+e.p;r>=0;r=sta.t[r/2].late[r%2].prev){
                    int j=r/2;
                    if(pred[j].empty())break;
                    if(!count[j]&&!excluded.count(j)&&arrival[j]>.31*d.period&&
                       (f.fo(j)>=4||j==e.j))roots.push_back(j);
                    count[j]+=exp((wns-e.slack)*7.);
                }
            }
            auto importance=[&](int j){return .32+log1p(count[j])+.35*log1p(f.fo(j));};
            stable_sort(roots.begin(),roots.end(),[&](int x,int y){return importance(x)>importance(y);});
            int root=-1,pivot=-1;
            double gain=0,score=0;
            vector<double> late(n);
            V stamp(n);int trial=0;
            for(int z:roots){
                if(trial>850)break;
                int r=2*z+(sta.t[z].late[1].a>sta.t[z].late[0].a);
                for(int k=1;k<=45;k++){
                    r=sta.t[r/2].late[r%2].prev;
                    if(r<0||pred[r/2].empty())break;
                    if(k<4)continue;
                    int x=r/2;
                    if(arrival[x]<.16*d.period)break;
                    if(arrival[z]-arrival[x]<.22)continue;
                    int visit=0;++trial;
                    auto solve=[&](auto &self,int j)->double{
                        if(j==x)return 0.;
                        if(stamp[j]==trial)return late[j];
                        if(pred[j].empty()||arrival[j]<arrival[x]-.02||visit>1000)return arrival[j];
                        ++visit;double a=0;
                        for(int y:pred[j])a=max(a,self(self,y));
                        stamp[j]=trial;return late[j]=min(arrival[j],a+step[j]);
                    };
                    double other=solve(solve,z);
                    double delta=arrival[z]-max(arrival[x]+sta.t[z].wire,other)-.055;
                    if(delta<.08||visit>limit*2)continue;
                    double s=delta*importance(z)/sqrt(1.+visit*.012);
                    if(s>score)score=s,pivot=x,root=z,gain=delta;
                }
            }
            if(root<0)break;
            cerr<<"Defer "<<d.nets[pivot].name<<" -> "<<d.nets[root].name<<" gain "<<gain
                <<" count "<<count[root]<<" fan "<<f.fo(root)<<endl;
            excluded.insert(root);
            apply(pivot,{root},limit);
        }
        sta.analyze(setting("DEFER_PATH",0));
    }
};
