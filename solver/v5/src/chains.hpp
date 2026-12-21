#pragma once
#include "factor.hpp"
// Long single-use chains can be invisible to pre-buffering STA because
// of a very different, heavily loaded, critical path. Build local carry
// lookahead blocks on these chains before placement. Require monotone
// dependence on the previous gate in every section.
inline void shortenChains(Factor &f,int minimum){
    auto &d=f.d;
    STA sta(d,f.lib);
    sta.ideal=true;sta.analyze(-1);
    int n=d.nets.size();
    vector<int> depth(n),prev(n,-1);
    vector<char> covered(n);
    for(int j:sta.order){
        if(!f.fo(j)||d.nets[j].clk)continue;
        auto pins=f.args(j);
        if(pins.empty()||*min_element(pins.begin(),pins.end())<0)continue;
        depth[j]=1;
        for(int a:pins)if(depth[a]>=depth[j]&&f.fo(a)==1&&f.direction(j,a)){
            prev[j]=a;depth[j]=depth[a]+1;
        }
    }
    int blocks=0,chains=0;
    double before=d.area();
    int width=clamp(int(setting("SECTION",6)),4,12);
    for(auto it=sta.order.rbegin();it!=sta.order.rend();++it){
        int j=*it;
        if(depth[j]<minimum||covered[j])continue;
        vector<int> path;
        for(int a=j;a>=0&&!covered[a];a=prev[a])path.push_back(a);
        if(int(path.size())<minimum)continue;
        for(int a:path)covered[a]=1;
        reverse(path.begin(),path.end());chains++;
        // Early blocks use fewer levels while the carry settles. Prefer
        // negative sections as these compose in one compound gate.
        int start=2;
        for(int mark=start;mark+4<int(path.size());){
            int k=min(mark+width,int(path.size())-1);
            int phase=1;
            for(int h=mark+1;h<=k;h++)phase*=f.direction(path[h],path[h-1]);
            if(phase>0&&k>mark+4&&f.direction(path[k],path[k-1])<0)k--;
            f.accelerate(path,mark,k);
            mark=k;blocks++;
        }
    }
    f.prune();
    cerr<<"Chain lookahead across "<<chains<<" chains, "<<blocks<<" blocks, added area "<<d.area()-before<<endl;
}
