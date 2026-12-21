// Routing geometry is private to one job and one compiled executable.
// The same original route database supplies the grid and all terminals.
void geometry(bool loading){
    fstream file("routing.bin",ios::binary|(loading?ios::in:ios::out));
    file.exceptions(ios::badbit|ios::failbit);
    auto transfer=[&](auto &v){
        size_t size=v.size();
        if(loading){
            file.read(reinterpret_cast<char*>(&size),sizeof(size));
            if(size>state.size())throw runtime_error("Invalid saved route size");
            v.resize(size);
            if(size)file.read(reinterpret_cast<char*>(v.data()),size*sizeof(v[0]));
        }else{
            file.write(reinterpret_cast<char*>(&size),sizeof(size));
            if(size)file.write(reinterpret_cast<char*>(v.data()),size*sizeof(v[0]));
        }
    };
    for(auto &r:nets){
        transfer(r.points);transfer(r.vias);transfer(r.segs);
        if(loading){
            r.length=0;
            for(auto s:r.segs)r.length+=abs(s.x-s.a)+abs(s.y-s.b);
            stamp(r,1);
        }
    }
    file.close();
}

// Split a private delay branch or isolate a weak source at a free site. All other networks
// remain occupied, including the new cell's other terminal.
// Bound total replacement wire. The restart stores physical shapes,
// so no original route cost is needed to apply this short-path limit.
bool reconnect(Route &a,Route &b,long original=0){
    for(auto t:{a.pins.back(),b.pins.front()}){
        auto n=nodes[t.id];
        if(n.x!=t.x||n.y!=t.y||state[t.id].occ)return false;
    }
    reserve(a,100);reserve(b,100);
    bool first=route(a,9000);
    bool second=false;
    if(first&&(!original||a.length<=setting("POST_REACH",26.)*u)){
        second=route(b,original?26000:9000);
        if(original&&!second)second=route(b,26000,int(b.pins.size())-1);
    }
    if(second&&!conflict(a,false)&&!conflict(b,false)&&
       a.length+b.length<=(original?1.18*original+26*u:14.*u))return true;
    if(first)stamp(a,-1);
    if(second)stamp(b,-1);
    reserve(a,-100);reserve(b,-100);
    return false;
}
// Collapse disjoint runs of one-sink data nets. Route each bypass
// with the full original chain removed, then commit or restore as a unit.
void bypass(vector<string> &headers){
    ifstream input("bypass");
    ofstream log("bypassed");
    via_cost=int(1.1*u);
    mult=1.26;
    string line,header;
    while(getline(input,line)){
        istringstream ids(line);
        vector<size_t> chain;
        size_t k;
        long length=0;
        while(ids>>k){
            auto &r=nets.at(k);
            if(r.clk||r.pins.size()!=2||find(chain.begin(),chain.end(),k)!=chain.end())
                throw runtime_error("Invalid bypass");
            chain.push_back(k);
            length+=r.length;
        }
        if(chain.size()<2||!ids.eof()||!getline(input,header))
            throw runtime_error("Missing bypass terms");
        for(auto j:chain){stamp(nets[j],-1);reserve(nets[j],-100);}
        auto a=chain.front();
        Route merged;
        merged.name=nets[a].name;
        merged.pins={nets[a].pins.front(),nets[chain.back()].pins.back()};
        reserve(merged,100);
        bool done=route(merged,7000);
        if(done&&!conflict(merged,false)&&merged.length<=length+u/2){
            nets[a]=move(merged);
            headers[a]=header;
            for(auto j:chain)if(j!=a){
                nets[j]=Route{};
                headers[j].clear();
            }
            log<<a<<"\n";
        }else{
            if(done)stamp(merged,-1);
            reserve(merged,-100);
            for(auto j:chain){stamp(nets[j],1);reserve(nets[j],100);}
        }
    }
    log.close();
    if(!log)throw runtime_error("Failed to record bypasses");
}

#include "condense.hpp"

void patch(istream &terms,ostream &out){
    geometry(true);
    hard=true;polishing=true;pressure=0;
    ifstream changes("sites");
    ofstream accepted("accepted");
    vector<string> headers(nets.size());
    for(auto &s:headers)if(!getline(terms,s))throw runtime_error("Missing terms");
    int count;
    if(!(changes>>count)||count<0||count>4*int(nets.size()))throw runtime_error("Missing updates");
    nets.reserve(nets.size()+count);
    map<int,vector<pair<int,int>>> occupied;
    auto access=[&](int x,int y){return Terminal{1,x,y,0,layer[2].nearest(x,y)};};
    set<size_t> stopped;
    while(count--){
        size_t id;int options,split;
        string name,newName,driver,sink;
        if(!(changes>>id>>options>>name>>newName>>split))throw runtime_error("Bad update");
        auto &old=nets.at(id);
        if(old.name!=name||old.clk||old.pins.size()<2||(!split&&old.pins.size()!=2))throw runtime_error("Invalid branch");
        changes.ignore(numeric_limits<streamsize>::max(),'\n');
        if(!getline(changes,driver)||!getline(changes,sink))throw runtime_error("Missing net headers");
        // A failed split invalidates the subsequent dependent headers.
        auto startSearch=expanded;
        bool done=stopped.count(id);
        if(!done){stamp(old,-1);reserve(old,-100);}
        for(int i=0;i<options;i++){
            int x,y,w,x1,y1,x2,y2;
            if(!(changes>>x>>y>>w>>x1>>y1>>x2>>y2))throw runtime_error("Missing site");
            // Budget the optional fanout work in visited track points.
            // A single congested source must not consume the whole pass.
            if(done||(split&&(expanded-startSearch>2000000||expanded>24000000)))continue;
            auto &used=occupied[y];
            if(any_of(used.begin(),used.end(),[&](auto p){return x<p.second&&p.first<x+w;}))continue;
            Route a,b;
            a.name=name;b.name=newName;
            a.pins={old.pins.front(),access(x1,y1)};
            b.pins=old.pins;
            b.pins.front()=access(x2,y2);
            if(split)b.hp=old.hp;
            if(!reconnect(a,b,split?max(1L,old.length):0))continue;
            used.emplace_back(x,x+w);
            headers[id]=driver;headers.push_back(sink);
            accepted<<id<<" "<<i<<"\n";
            done=true;
            old=move(a);nets.push_back(move(b));
        }
        if(!done){reserve(old,100);stamp(old,1);stopped.insert(id);}
    }
    accepted.close();
    if(!accepted)throw runtime_error("Failed to write accepted updates");
    if(setting("POST_TRIM",0)>0)bypass(headers);
    if(int budget=setting("POST_CLEAN",0))condense(budget);
    ostringstream lines;
    size_t used=0;
    for(size_t i=0;i<headers.size();i++)if(!headers[i].empty()){
        lines<<headers[i]<<"\n";
        if(i!=used)nets[used]=move(nets[i]);
        used++;
    }
    nets.resize(used);
    istringstream updated(lines.str());
    write(out,updated);
}
