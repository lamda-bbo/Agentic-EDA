#pragma once
#include "../src/sta.hpp"
// Load a retained physical database. Preserve cell and net order so
// extracted branch delays map to the same sink pin as in the DEF.
inline void loadLayout(Circuit &d,Library &models,const char *path){
    ifstream f("logic"),t("timing"),p(path);
    if(!f||!t||!p)throw runtime_error("Expected logic, timing and layout in job directory");
    d.read(f);models.read(d,t);
    vector<Cell> orig=move(d.cells);
    d.logic.clear();d.macros.clear();d.nets.clear();
    map<string,int> index;
    vector<int> ios;
    for(int i:d.ios){
        ios.push_back(d.cells.size());
        index[orig[i].name]=d.cells.size();
        d.cells.push_back(orig[i]);
    }
    d.ios=move(ios);
    string line;
    while(getline(p,line)){
        string k,i,name;istringstream is(line);is>>k;
        if(k=="C"){
            double x,y;int o;is>>i>>name>>x>>y>>o;
            auto m=&d.lib.at(name);
            int n=d.cells.size();index[i]=n;
            (m->block?d.macros:d.logic).push_back(n);
            d.cells.push_back(Cell{i,m,{x/d.u+m->w/2,y/d.u+m->h/2},o,false,0,{}});
        }
        if(k=="N"){
            Net r;is>>r.name>>r.clk;
            while(is>>i>>name){
                if(i=="PIN"){r.pins.push_back({index.at(name),0});continue;}
                int id=index.at(i);
                r.pins.push_back({id,d.cells[id].m->find(name)});
            }
            d.nets.push_back(move(r));
        }
    }
    d.link();
}
