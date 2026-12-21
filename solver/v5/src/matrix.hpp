#pragma once
#include "circuit.hpp"

// Detect regular arrays of register input selectors using shared row
// enables and repeated data words. Both axes come from signal incidences.
struct Matrix {
    struct Bit {int mux,ff,data;};
    struct Array {
        vector<vector<int>> row,col;
    };
    vector<Array> arrays;
    double force=setting("ALIGN",0),rowForce=setting("ROW_FORCE",1.);
    int orient=setting("AXIS",0);
    Circuit &d;
    Matrix(Circuit &d):d(d){
        if(!force)return;
        // Group by word-enable signal and one common sequential sink.
        map<int,vector<Bit>> words;
        set<Master*> muxes;
        ifstream in("truth");
        string name;unsigned long long truth;
        while(in>>name>>truth)if(truth==202&&d.lib.at(name).ports.size()==4)muxes.insert(&d.lib.at(name));
        for(int i:d.logic){
            auto &c=d.cells[i];
            if(!muxes.count(c.m))continue;
            int out=-1;vector<int> args;
            for(int k=0;k<4;k++)if(c.m->ports[k].out)out=c.nets[k];else args.push_back(c.nets[k]);
            if(out<0||d.nets[out].pins.size()!=2||args.size()!=3||args[2]<0)continue;
            int a=d.nets[out].pins[1].i;
            auto &f=d.cells[a];
            if(f.io||!f.m->seq||f.m->block)continue;
            for(int j:{0,1})if(args[j]>=0&&args[1-j]>=0&&d.nets[args[j]].pins.front().i==a){
                words[args[2]].push_back({i,a,args[1-j]});break;
            }
        }
        map<vector<int>,vector<int>> groups;
        for(auto &[sel,v]:words)if(v.size()>=8){
            vector<int> key;
            for(auto &b:v)key.push_back(b.data);
            sort(key.begin(),key.end());
            key.erase(unique(key.begin(),key.end()),key.end());
            if(key.size()==v.size())groups[move(key)].push_back(sel);
        }
        for(auto &[data,sel]:groups)if(sel.size()>=6){
            auto &a=arrays.emplace_back();
            map<int,vector<int>> bycol;
            for(int s:sel){
                auto &r=a.row.emplace_back();
                for(auto &b:words[s]){
                    for(int i:{b.mux,b.ff}){r.push_back(i);bycol[b.data].push_back(i);}
                }
            }
            for(auto &[j,c]:bycol)a.col.push_back(move(c));
            cerr<<"Matched array "<<a.row.size()<<" x "<<a.col.size()<<endl;
        }
    }
    void apply(vector<Pt>&grad,double t){
        if(arrays.empty())return;
        double weight=force*min(1.,.15+t*4.)*(1.-.65*t*t);
        for(unsigned m=0;m<arrays.size();m++)for(int q:{0,1}){
            auto &a=arrays[m];
            int axis=q^((orient>>(m%16))&1);
            for(auto &v:(q?a.row:a.col)){
                double total=0;
                for(int i:v)total+=d.cells[i].r[axis];
                double center=total/v.size();
                for(int i:v){
                    double dx=d.cells[i].r[axis]-center;
                    grad[i][axis]+=dx/(abs(dx)+5.)*weight*(q?rowForce:1.);
                }
            }
        }
    }
};
