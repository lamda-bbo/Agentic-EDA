#pragma once
#include "circuit.hpp"
// Bottom-up spatial fanout reduction. Split at weighted medians along the longest axis.
struct Trees {
    Circuit &d;
    int next=0;
    Trees(Circuit &d):d(d){}
    static void resize(Cell &c,Master *m){
        if(c.m==m)return;
        vector<int> pins(m->ports.size(),-1);
        for(int p=0;p<(int)c.nets.size();p++)
            pins[m->find(c.m->ports[p].name)]=c.nets[p];
        c.nets=move(pins);c.m=m;
    }
    void change(int i,Master *m){
        Cell &c=d.cells[i];
        if(c.m==m)return;
        for(int j:c.nets)if(j!=-1)for(auto &t:d.nets[j].pins)
            if(t.i==i)t.p=m->find(c.m->ports[t.p].name);
        resize(c,m);
    }
    Master *size(int i,int drive){
        Master *m=d.cells[i].m;
        auto it=d.lib.find(m->base+"_X"+to_string(drive));
        return (it!=d.lib.end()&&it->second.func==m->func&&!d.forbidden.count(it->first))?&it->second:m;
    }
    // A platform may forbid just one intermediate size in a family.
    // Restrict the search to legal stronger masters with the same function.
    Master *stronger(int i){
        auto original=d.cells[i].m;
        Master *best=original;
        for(auto &[key,m]:d.lib){
            if(m.base!=original->base||m.func!=original->func||m.drive<=original->drive||
               d.forbidden.count(key)||m.ports.size()!=original->ports.size())continue;
            if(best==original||m.drive<best->drive)best=&m;
        }
        return best;
    }
    // Only fold constants feeding internal pins. Top-level port identities stay intact.
    void ties(){
        for(int i:d.logic)if(d.forbidden.count(d.cells[i].m->name)){
            for(int drive:{1,2,4,8}){
                auto m=size(i,drive);
                if(m!=d.cells[i].m){change(i,m);break;}
            }
        }
        using Key=pair<string,int>;
        map<Key,vector<int>> groups;
        for(int j=0;j<(int)d.nets.size();j++){
            auto &n=d.nets[j];
            if(n.pins.size()!=2)continue;
            int i=n.pins[0].i,m=n.pins[1].i;
            string f=d.cells[i].m->func;
            if((f=="1"||f=="0")&&d.cells[m].m->block)
                groups[{f,m}].push_back(j);
        }
        for(auto &[key,js]:groups){
            auto xy=[&](int j){return d.pos(d.nets[j].pins.back());};
            sort(js.begin(),js.end(),[&](int a,int b){return xy(a).y<xy(b).y;});
            int cur=-1;
            for(int j:js){
                auto &n=d.nets[j];
                if(cur==-1||d.nets[cur].pins.size()>8||(xy(j)-xy(cur)).len()>2){cur=j;continue;}
                auto &c=d.cells[n.pins[0].i];c.io=true;
                d.nets[cur].pins.push_back(n.pins.back());n.pins.clear();
            }
        }
        d.logic.erase(remove_if(d.logic.begin(),d.logic.end(),[&](int i){return d.cells[i].io;}),d.logic.end());
        d.link();
    }
    // Flatten pre-existing buffer chains so spatial synthesis can redistribute
    // the sinks. Leave boundary aliases and the clock interface intact.
    void flatten(){
        int removed=0;
        for(int i:d.logic){
            auto &c=d.cells[i];
            if(c.m->seq||c.nets.size()!=2||!c.m->ports[1].out||c.m->func!=c.m->ports[0].name)continue;
            int a=c.nets[0],b=c.nets[1];
            if(a<0||b<0||a==b||d.nets[a].clk||d.nets[b].clk)continue;
            auto &u=d.nets[a].pins,&v=d.nets[b].pins;
            if(any_of(v.begin(),v.end(),[&](Term p){return d.cells[p.i].io;}))continue;
            u.erase(remove_if(u.begin(),u.end(),[&](Term p){return p.i==i;}),u.end());
            for(int k=1;k<int(v.size());k++){
                auto p=v[k];d.cells[p.i].nets[p.p]=a;u.push_back(p);
            }
            v.clear();c.io=true;removed++;
        }
        d.logic.erase(remove_if(d.logic.begin(),d.logic.end(),[&](int i){return d.cells[i].io;}),d.logic.end());
        d.link();cerr<<"Removed "<<removed<<" transparent buffers"<<endl;
    }
    vector<vector<Term>> split(vector<Term> v,int count){
        vector<vector<Term>> clusters;
        function<void(int,int,int)> build=[&](int l,int h,int n){
            if(n<=1){clusters.emplace_back(v.begin()+l,v.begin()+h);return;}
            Box b;for(int j=l;j<h;j++)b.add(d.pos(v[j]));
            int a=b.h()>b.w();
            stable_sort(v.begin()+l,v.begin()+h,[&](Term x,Term y){return d.pos(x)[a]<d.pos(y)[a];});
            int m=l+int(round((h-l)*double(n/2)/n));
            build(l,m,n/2);build(m,h,n-n/2);
        };
        build(0,v.size(),count);
        return clusters;
    }
    Pt median(const vector<Term>&v){
        Pt p;
        for(int k=0;k<2;k++){
            vector<double>a;for(auto t:v)a.push_back(d.pos(t)[k]);sort(a.begin(),a.end());
            p[k]=(a[a.size()/2]+a[(a.size()-1)/2])*.5;
        }
        return p;
    }
    Term buffer(vector<Term> pins,int drive,Pt pos,bool clk=false){
        int i=d.cells.size();
        string suffix=to_string(++next);
        Cell c;
        c.name="pnr_buf_"+suffix;c.m=d.buf.at(drive);c.r=d.core.clip(pos);
        d.cells.push_back(c);d.logic.push_back(i);
        pins.insert(pins.begin(),Term{i,1});
        d.nets.push_back({"pnr_wire_"+suffix,clk,move(pins)});
        return {i,0};
    }
#include "branch.hpp"
    void distribute(int j,int criticalDegree=0){
        if(setting("SPINE",0)&&!d.nets[j].clk&&branchTree(j,criticalDegree))return;
        auto &n=d.nets[j];
        auto out=n.pins.front();
        vector<Term> v(n.pins.begin()+1,n.pins.end());
        int depth=0;
        bool clk=n.clk;
        int degree=clk?setting("CLK_FO",23):setting("SIGNAL_FO",26);
        if(criticalDegree)degree=criticalDegree;
        while((int)v.size()>degree || (depth==0&&(int)v.size()>11&&clk)){
            int k=ceil(v.size()*1./degree);
            vector<Term> u;
            for(auto &group:split(v,k)){
                Pt p=median(group);Box b;
                for(auto t:group)b.add(d.pos(t));
                int drive;
                if(clk){
                    drive=depth?8:4;
                    p=p*.36+b.center()*.64;
                }else{
                    drive=(depth||b.hp()>setting("BTH",160))?4:2;
                    // Bias toward the source along the path to the load cluster.
                    p=p*.7+b.clip(d.pos(out))*.3;
                    if(criticalDegree)drive=depth?8:b.hp()>75?8:4;
                }
                u.push_back(buffer(group,drive,p,clk));
            }
            v=move(u);depth++;
            degree=clk?8:12;
        }
        if(clk&&depth){
            Pt root=median(v);
            auto t=buffer(v,8,root,true);v={t};
        }else if(depth>0&&!clk&&!d.cells[out.i].io&&!d.cells[out.i].m->block&&v.size()>=3){
            Master *m=size(out.i,4);
            if(m==d.cells[out.i].m&&m->drive<2)m=size(out.i,2);
            change(out.i,m);
        }
        out=d.nets[j].pins.front();
        v.insert(v.begin(),out);
        d.nets[j].pins=move(v);
    }
    void run(bool clk,const vector<int> &degrees={}){
        int n=d.nets.size();
        for(int j=0;j<n;j++)if(d.nets[j].clk==clk){
            int degree=degrees.empty()?0:degrees[j];
            if(d.nets[j].pins.size()>(degree?unsigned(degree):clk?8u:30u))distribute(j,degree);
        }
        rename();d.link();d.report("buffered");
    }
    void rename(){
        // A buffered output must keep the external signal name on the leaf
        // carrying the boundary terminal. Rename the internal trunk, too.
        for(auto &n:d.nets){
            for(auto t:n.pins)if(d.cells[t.i].io&&n.name!=d.cells[t.i].name){
                for(auto &r:d.nets)if(r.name==d.cells[t.i].name){
                    swap(n.name,r.name);break;
                }
            }
        }
    }
};
