// Included in Factor. Collapse a pair of binary selector levels into one
// decoded selector. Cache the shared two-to-four decoder by its cut pins.
    map<pair<int,int>,array<int,4>> codes;
    bool pack(int j,bool invert){
        int y=j;
        if(invert){
            auto a=args(j);
            if(a.size()!=1||tt(j)!=1)return false;
            y=a[0];
        }
        auto v=args(y);
        if(v.size()!=3||tt(y)!=202)return false;
        auto l=args(v[0]),r=args(v[1]);
        if(l.size()!=3||r.size()!=3||tt(v[0])!=202||tt(v[1])!=202||l[2]!=r[2]||l[2]==v[2])return false;
        auto key=make_pair(l[2],v[2]);
        if(!codes.count(key)){
            auto &a=codes[key];
            // Binary code uses the inner selector as the low bit.
            for(int k=0;k<4;k++)a[k]=gate(1<<k,{l[2],v[2]});
        }
        auto &s=codes[key];
        int a=gate(0x0777,{l[0],s[0],l[1],s[1]});
        int b=gate(0x0777,{r[0],s[2],r[1],s[3]});
        emit(lookup.at({2,invert?8:7}),{a,b},j);
        return true;
    }
    void collapse(vector<int> wires,int mode,bool invert){
        if(!mode)return;
        set<int> roots;
        for(int j:wires){
            if(mode==1)roots.insert(j);
            else{
                auto out=args(j);
                if(invert&&out.size()==1)out=args(out[0]);
                if(out.size()==3){roots.insert(out[0]);roots.insert(out[1]);}
            }
        }
        for(int j:roots)pack(j,invert&&mode==1);
    }
