// Place homogeneous SRAM arrays in pairs of facing columns. Nets
// replicated across a subset of blocks (e.g. write buses) define
// groups, independently of hierarchy and instance naming.
bool bankGrid(){
    const int n=blocks.size();
    if(n<8)return false;
    auto *m=blocks[0]->m;
    for(auto *c:blocks)if(c->m!=m)return false;
    double pitch=m->h+2*gap+.50;
    int maxRows=int(d.core.h()/pitch);
    if(maxRows<2||n<=maxRows*4)return false;
    map<int,vector<int>> incidence;
    for(int k=0;k<n;k++){
        auto &c=*blocks[k];
        set<int> once;
        for(int p=0;p<int(c.nets.size());p++){
            int j=c.nets[p];
            if(j<0||c.m->ports[p].out||d.nets[j].clk)continue;
            if(once.insert(j).second)incidence[j].push_back(k);
        }
    }
    map<vector<int>,int> bundles;
    vector<vector<double>> shared(n,vector<double>(n));
    for(auto &[j,ids]:incidence){
        int size=ids.size();
        if(size<2||size>n*.92)continue;
        if(size<=max(4,n/4))bundles[ids]++;
        for(int i:ids)for(int k:ids)shared[i][k]+=1./size;
    }
    vector<pair<int,vector<int>>> rank;
    for(auto &[ids,count]:bundles)if(count>=3)rank.emplace_back(-count,ids);
    sort(rank.begin(),rank.end());
    vector<bool> used(n);
    vector<vector<int>> groups;
    int covered=0;
    for(auto &[cost,ids]:rank){
        if(any_of(ids.begin(),ids.end(),[&](int i){return used[i];}))continue;
        groups.push_back(ids);
        for(int i:ids)used[i]=true,covered++;
    }
    if(covered<.55*n)return false;
    for(int i=0;i<n;i++)if(!used[i])groups.push_back({i});
    sort(groups.begin(),groups.end());
    int pairs=(n+2*maxRows-1)/(2*maxRows);
    pairs=max(pairs,int(setting("BANK_PAIRS",0)));
    double aisle=setting("AISLE",.55)*m->w;
    double pad=gap+.25;
    double wide=2*m->w+4*pad+aisle;
    double middle=d.core.w()-pairs*wide;
    if(middle<.26*d.core.w())return false;
    // Segment the ordered groups into columns using shared signals as
    // cut costs. Keep the non-macro center near the placement seed.
    vector<int> ids;
    for(auto &g:groups)ids.insert(ids.end(),g.begin(),g.end());
    vector<double> cut(n+1);
    for(int a=0;a<n;a++)for(int b=a+1;b<n;b++){
        double value=shared[ids[a]][ids[b]];
        cut[a+1]+=value;cut[b+1]-=value;
    }
    partial_sum(cut.begin(),cut.end(),cut.begin());
    // Optionally fold two related sets into opposing bands. Partition
    // on the lightest bus cut first, then fill facing columns in pairs.
    if(int count=setting("BANDS",0);count>=2){
        int split=-1;
        double bestValue=1e30;
        for(int k=n/4;k<=3*n/4;k++){
            double value=cut[k]+.001*abs(k-n/2);
            if(value<bestValue)split=k,bestValue=value;
        }
        int cols[2]={min(count,int(d.core.w()/wide)),min(count,int(d.core.w()/wide))};
        if(cols[0]<=0)return false;
        int sizes[2]={split,n-split};
        if(int p=setting("NARROW",0);p>0)cols[split<n-split?0:1]=min(cols[0],p);
        int height=0;
        for(int i:{0,1})height+=(sizes[i]+2*cols[i]-1)/(2*cols[i]);
        int extra=clamp(int(setting("RAGGED",0)),0,max(0,(maxRows-height)/2));
        if(height<=maxRows){
            best.resize(n);
            double pi=0;int total=0;
            for(int i:d.ios){pi+=d.cells[i].r.x;total++;}
            double side=total?clamp((pi/total-d.core.xl)/d.core.w(),0.,1.):.5;
            for(int z:{0,1}){
                int direction=z^int(setting("BANK_FLIP",0));
                int a=z?split:0,b=a+sizes[z];
                if(int order=setting("BUS_ORDER",0);order&&sizes[z]>=8){
                    vector<vector<int>> sub;
                    for(int j=a;j<b;){
                        auto &v=*find_if(groups.begin(),groups.end(),[&](const vector<int> &x){
                            return find(x.begin(),x.end(),ids[j])!=x.end();
                        });
                        int end=j+1;
                        while(end<b&&find(v.begin(),v.end(),ids[end])!=v.end())end++;
                        sub.emplace_back(ids.begin()+j,ids.begin()+end);j=end;
                    }
                    if(order&1)reverse(sub.begin(),sub.end());
                    int i=a;
                    for(auto &v:sub){
                        if((order&2)&&v.size()%2==0){
                            for(int j=0;j<int(v.size())/2;j++){
                                ids[i++]=v[j];ids[i++]=v[j+v.size()/2];
                            }
                        }else for(int x:v)ids[i++]=x;
                    }
                }
                double start=d.core.xl+(d.core.w()-wide*cols[z])*setting("BANK_X",.12+.76*side);
                for(int col=0;col<cols[z];col++){
                    int stop=b,remaining=cols[z]-col;
                    double target=double(b-a)/remaining;
                    if(remaining>1){
                        double bestCost=1e30;
                        int maxCount=2*((sizes[z]+2*cols[z]-1)/(2*cols[z])+extra);
                        int low=max(a+1,b-(remaining-1)*maxCount);
                        for(int j=low;j<=min(b-remaining+1,a+maxCount);j++){
                            double cost=cut[j]+.15*pow(j-a-target,2);
                            if(extra){
                                // Avoid splitting a particular bus across
                                // columns just to achieve equal heights.
                                for(auto &bundle:groups){
                                    auto first=find(ids.begin(),ids.end(),bundle.front())-ids.begin();
                                    if(first<j&&j<first+int(bundle.size()))cost+=setting("RAG_PEN",40);
                                }
                            }
                            if(cost<bestCost)bestCost=cost,stop=j;
                        }
                    }
                    double x=start+(col+.5)*wide;
                    for(int j=a;j<stop;j++){
                        int i=ids[j],row=(j-a)/2,s=(j-a)%2;
                        double xx=x+(s?1:-1)*(.5*(m->w+aisle)+pad);
                        double y=direction?d.core.yh-(row+.5)*pitch:d.core.yl+(row+.5)*pitch;
                        best[i]={{xx,y},1-s};
                    }
                    a=stop;
                }
            }
            cerr<<"Memory bands "<<split<<" / "<<n-split<<" in "<<cols[0]<<" / "<<cols[1]<<" pairs\n";
            return true;
        }
    }
    vector<vector<double>> dp(pairs+1,vector<double>(n+1,1e20));
    vector<vector<int>> prev(pairs+1,vector<int>(n+1));
    dp[0][0]=0;
    int left=clamp(int(round((cx-d.core.xl-middle/2)/wide)),1,pairs-1);
    for(int g=1;g<=pairs;g++)for(int b=1;b<=n;b++){
        for(int a=max(0,b-2*maxRows);a<b;a++){
            double v=dp[g-1][a]+cut[b]*(g==left?4:1)+.09*pow(b-a-double(n)/pairs,2);
            if(v<dp[g][b])dp[g][b]=v,prev[g][b]=a;
        }
    }
    if(dp[pairs][n]>1e19)return false;
    best.resize(n);
    for(int g=pairs,b=n;g>0;g--){
        int a=prev[g][b],rows=(b-a+1)/2;
        double center=d.core.xl+(g-.5)*wide+(g>left?middle:0.);
        double y=clamp(cy,d.core.yl+rows*pitch/2,d.core.yh-rows*pitch/2);
        for(int j=a;j<b;j++){
            int i=ids[j],row=(j-a)/2,side=(j-a)%2;
            double x=center+(side?1:-1)*(.5*(m->w+aisle)+pad);
            double yy=y+pitch*(row-.5*(rows-1));
            best[i]={{x,yy},1-side};
        }
        cerr<<"Bank aisle "<<g<<": "<<b-a<<" memories at "<<center<<", pitch "<<pitch<<endl;
        b=a;
    }
    return true;
}
