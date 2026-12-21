// g++ -std=c++17 -O3 tools/time.cpp -o timer
// Run from a retained job directory. Usage: timer [layout [routed.tsv]]
// Generate routed.tsv from the matching DEF with tools/rc.py.
#include "probes.hpp"
#include "layout.hpp"
int main(int argc,char**argv){
    Circuit d;
    Library models;
    loadLayout(d,models,argc>1?argv[1]:"layout");
    models.readControls(d);
    string line;
    STA timer(d,models);
    if(argc>2){
        ifstream rc(argv[2]);
        map<string,int> ids;
        for(int j=0;j<int(d.nets.size());j++)if(d.nets[j].pins.size()>1)ids[d.nets[j].name]=j;
        timer.parasitic.resize(d.nets.size());
        timer.elmore.resize(d.cells.size());
        for(int i=0;i<int(d.cells.size());i++)timer.elmore[i].resize(d.cells[i].nets.size());
        getline(rc,line);
        while(getline(rc,line)){
            string n;double length,cap,maxDelay;
            istringstream row(line);
            if(!(row>>n>>length>>cap>>maxDelay)||!ids.count(n))
                throw runtime_error("Unexpected RC entry "+n);
            int j=ids.at(n);ids.erase(n);
            timer.parasitic[j]={length,cap};
            auto &pins=d.nets[j].pins;
            for(int k=1;k<int(pins.size());k++){
                auto t=pins[k];
                double delay;
                if(!(row>>delay))throw runtime_error("Missing delay on "+n);
                timer.elmore[t.i][t.p]=setting("ELMORE",1.)*delay;
            }
            if(row>>n)throw runtime_error("Extra delay entry");
        }
        if(!ids.empty())throw runtime_error("Incomplete parasitics");
    }
    timer.analyze(setting("PATHS",1));
    if(auto file=getenv("PAD_PATHS"))padPaths(timer,file);
    if(auto file=getenv("BRANCH_TSV"))earlyBranches(timer,file,setting("POST_MEMORY",0),setting("POST_EXTRA",0));
    if(auto file=getenv("ENDPOINT_TSV"))endpointReport(timer,file);
    if(auto p=getenv("FROM_TSV")){
        try{launchReport(timer,p);}
        catch(const exception &e){cerr<<e.what()<<"\n";return 1;}
    }
    if(auto p=getenv("SWITCHING_TSV"))switchingReport(timer,models,p);
    if(auto p=getenv("HOLD_TSV"))holdReport(timer,p);
    cout<<"net\tlength_um\tcap_ff\tarrival\tslew\tsetup\thold\n";
    for(int j=0;j<(int)d.nets.size();j++){
        auto &a=timer.t[j];
        cout<<d.nets[j].name<<"\t"<<a.len<<"\t"<<a.cap<<"\t"<<max(a.late[0].a,a.late[1].a)<<"\t"<<max(a.late[0].s,a.late[1].s)<<"\t"<<a.slack<<"\t"<<a.hslack<<"\n";
    }
}
