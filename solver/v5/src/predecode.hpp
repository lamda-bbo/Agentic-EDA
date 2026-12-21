// Distribute a shared one-hot choice through a binary decoder.
// If the selected word is all zero on idle, retain code zero on idle.
    map<int,map<int,int>> linearForms;
    bool exclusive(vector<int> controls){
        set<int> vars;
        function<void(int,int)> rec=[&](int j,int depth){
            auto pins=args(j);
            if(depth==0||pins.empty())vars.insert(j);
            else for(int p:pins)rec(p,depth-1);
        };
        for(int x:controls)rec(x,4);
        if(vars.size()>9)return false;
        for(int r=0;r<(1<<vars.size());r++){
            int k=0,on=0;
            map<int,int> known;
            for(int j:vars)known[j]=(r>>k++)&1;
            for(int x:controls){
                int v=eval(x,known,8);if(v<0)return false;
                on+=v;
            }
            if(on>1)return false;
        }
        return true;
    }
    void predecode(){
        map<vector<int>,vector<int>> decoders;
        for(int j=0;j<int(d.nets.size());j++)if(fo(j)>=20){
            set<int> cut;
            function<bool(int,int)> find=[&](int x,int depth){
                if(linearForms.count(x)){cut.insert(x);return true;}
                auto pins=args(x);
                if(pins.empty()||depth==0)return false;
                for(int a:pins)if(!find(a,depth-1))return false;
                return cut.size()<=3;
            };
            if(find(j,4)&&cut.size()==3)decoders[vector<int>(cut.begin(),cut.end())].push_back(j);
        }
        double before=d.area();int done=0;
        for(auto &[pins,sel]:decoders){
            sel.erase(remove_if(sel.begin(),sel.end(),[&](int x){
                int count=0;
                for(int k=0;k<8;k++){
                    map<int,int> fixed;
                    for(int b=0;b<3;b++)fixed[pins[b]]=k>>b&1;
                    count+=eval(x,fixed,5);
                }
                return count!=1;
            }),sel.end());
            if(sel.size()!=8)continue;
            vector<int> controls;
            for(auto [c,v]:linearForms.at(pins[0]))controls.push_back(c);
            if(controls.size()!=4||!exclusive(controls))continue;
            bool ok=true;
            for(int p:pins)for(int c:controls)if(!linearForms.at(p).count(c))ok=false;
            if(!ok)continue;
            vector<int> rows;
            for(int k=0;k<8;k++){
                map<int,int> fixed;
                for(int b=0;b<3;b++)fixed[pins[b]]=k>>b&1;
                int one=-1;
                for(int j:sel){
                    int b=eval(j,fixed,5);
                    if(b<0||(b&&one>=0)){ok=false;break;}
                    if(b)one=j;
                }
                if(one<0)ok=false;
                rows.push_back(one);
            }
            if(!ok||set<int>(rows.begin(),rows.end()).size()!=8)continue;
            // With no source active a product of the idle select and
            // any linear word with the same coefficients vanishes.
            // Only substitute this select in proved zero products.
            set<int> zero;
            for(auto &[j,m]:linearForms){
                bool all=true;
                for(auto [c,a]:m)if(!count_if(controls.begin(),controls.end(),[&](int v){return c==v;}))all=false;
                if(all)zero.insert(j);
            }
            map<int,int> inv;
            int replaced=0;
            for(int k=0;k<8;k++){
                vector<int> terms;
                for(int c:controls){
                    vector<int> word;
                    for(int b=0;b<3;b++){
                        int v=linearForms.at(pins[b]).at(c);
                        if(!(k>>b&1)){
                            if(!inv.count(v))inv[v]=gate(1,{v});
                            v=inv.at(v);
                        }
                        word.push_back(v);
                    }
                    int lo=gate(128,word);
                    terms.push_back(c);terms.push_back(lo);
                }
                int a=gate(0x0777,{terms[0],terms[1],terms[2],terms[3]});
                int b=gate(0x0777,{terms[4],terms[5],terms[6],terms[7]});
                if(k==0){
                    int q=gate(7,{a,b});
                    vector<Term> keep;
                    for(auto t:d.nets[rows[k]].pins){
                        auto &g=d.cells[t.i];
                        bool replace=false;
                        if(!g.io&&!g.m->seq&&truth.count(g.m)&&truth.at(g.m)==0x0777){
                            auto &in=inputs.at(g.m);
                            for(int r=0;r<4;r++)if(in[r]==t.p&&zero.count(g.nets[in[r^1]]))replace=true;
                        }
                        if(replace){
                            g.nets[t.p]=q;d.nets[q].pins.push_back(t);replaced++;
                        }else keep.push_back(t);
                    }
                    d.nets[rows[k]].pins=move(keep);
                }
                else emit(lookup.at({2,7}),{a,b},rows[k]);
            }
            cerr<<"Zero products "<<replaced<<endl;done++;
        }
        prune();cerr<<"Predecoded "<<done<<" of "<<decoders.size()<<" area "<<d.area()-before<<endl;
    }
