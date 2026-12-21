    // Deterministic fallback for dense or narrow floorplans. Maximal
    // empty rectangles can overlap each other. Split every rectangle
    // touched by a new block and discard those contained in another.
    struct FreeSpace {
        vector<Box> available;
        static bool covers(const Box&a,const Box&b){
            return a.xl<=b.xl&&a.yl<=b.yl&&a.xh>=b.xh&&a.yh>=b.yh;
        }
        void take(Box r){
            vector<Box> next;
            for(auto b:available){
                if(r.xl>=b.xh||r.xh<=b.xl||r.yl>=b.yh||r.yh<=b.yl){
                    next.push_back(b);continue;
                }
                if(b.xl<r.xl)next.push_back({b.xl,b.yl,r.xl,b.yh});
                if(r.xh<b.xh)next.push_back({r.xh,b.yl,b.xh,b.yh});
                if(b.yl<r.yl)next.push_back({b.xl,b.yl,b.xh,r.yl});
                if(r.yh<b.yh)next.push_back({b.xl,r.yh,b.xh,b.yh});
            }
            available.clear();
            for(int i=0;i<int(next.size());i++){
                bool redundant=false;
                for(int j=0;j<int(next.size());j++)
                    if(i!=j&&covers(next[j],next[i])&&(j<i||!covers(next[i],next[j]))){
                        redundant=true;break;
                    }
                if(!redundant)available.push_back(next[i]);
            }
        }
    };
    void pack(){
        int n=blocks.size();
        vector<int> ids(n);
        for(int mode=0;mode<4;mode++)for(int axis=0;axis<2;axis++){
            iota(ids.begin(),ids.end(),0);
            auto size=[&](int i){
                Master &m=*blocks[i]->m;
                return mode==0?m.area():mode==1?m.h:mode==2?m.w:max(m.w,m.h);
            };
            stable_sort(ids.begin(),ids.end(),[&](int i,int j){
                if(size(i)!=size(j))return size(i)>size(j);
                return targets[i][axis]<targets[j][axis];
            });
            vector<Pt> xy(n);
            FreeSpace space{{d.core}};
            bool fit=true;
            for(int i:ids){
                auto &m=*blocks[i]->m;
                double w=m.w+2*gap+.02,h=m.h+2*gap+.02;
                pair<double,double> bestKey{1e30,1e30};
                Box chosen;
                bool found=false;
                for(auto b:space.available)if(b.w()>=w&&b.h()>=h){
                    auto key=axis?make_pair(b.xl,b.yl):make_pair(b.yl,b.xl);
                    if(mode==3)key={min(b.w()-w,b.h()-h),max(b.w()-w,b.h()-h)};
                    if(key<bestKey){
                        chosen={b.xl,b.yl,b.xl+w,b.yl+h};
                        bestKey=key;found=true;
                    }
                }
                if(!found){fit=false;break;}
                xy[i]=chosen.center();space.take(chosen);
            }
            if(!fit)continue;
            for(int mirror=0;mirror<4;mirror++){
                for(int i=0;i<n;i++){
                    auto &c=*blocks[i];c.r=xy[i];
                    if(mirror&1)c.r.x=d.core.xl+d.core.xh-c.r.x;
                    if(mirror&2)c.r.y=d.core.yl+d.core.yh-c.r.y;
                    c.flip=targets[i].x>c.r.x;
                }
                bool legal=true;
                double score=0;
                for(int k=0;k<n;k++)score+=cost(k,0,legal);
                if(legal&&score<bestcost){
                    bestcost=score;best.clear();
                    for(auto c:blocks)best.push_back({c->r,c->flip});
                }
            }
        }
        if(!best.empty())cerr<<"Packed "<<n<<" macros with maximal empty rectangles\n";
    }
