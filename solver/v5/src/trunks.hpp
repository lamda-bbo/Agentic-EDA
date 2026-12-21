#pragma once
#include "trees.hpp"
#include "sta.hpp"

// Split exceptionally long spatial branches after CTS. Evaluate placing
// repeaters at cuts of the sink tree. Minimize worst source-to-sink
// estimated delay plus a small area and wire penalty.
struct Trunks {
    Trees &tr;
    Circuit &d;
    STA sta;
    Trunks(Trees &t,Library &lib):tr(t),d(t.d),sta(d,lib){}
    struct Load {
        double length=0,cap=0,radius=0;
    };
    struct Branch {
        vector<Term> pins;
        Pt site;
        int drive;
    };
    Load load(Pt src,const vector<Term> &sinks){
        Load l;
        double nearest=1e9;
        for(auto t:sinks){
            double w=(src-d.pos(t)).len();
            nearest=min(nearest,w);l.radius=max(l.radius,w);
            l.cap+=d.port(t).cap;
        }
        for(auto [a,b]:d.mst(sinks))l.length+=(d.pos(sinks[a])-d.pos(sinks[b])).len();
        l.length+=nearest;
        l.cap+=.18*l.length+.17*sinks.size();
        return l;
    }
    double estimate(Master *m,const Load &l){
        double cell=0;
        for(auto &a:sta.models.arcs[m][1])for(int p:{0,1})
            cell=max(cell,a.delay[p](.028,l.cap)+.25*a.slew[p](.028,l.cap));
        // The longest path can see a large fraction of tree capacitance
        // when many distant taps are clustered together.
        return cell+.001*.0025*l.radius*l.cap*.55;
    }
    void run(){
        sta.analyze(-1);
        double initial=d.area();
        int count=0,grown=0;
        // A long final hop at an SRAM or I/O port has little ability
        // to absorb unmodeled coupling. Identify nearby data cones.
        vector<int> depth(d.nets.size(),INT_MAX/2);
        for(auto it=sta.order.rbegin();it!=sta.order.rend();it++){
            int j=*it;auto &n=d.nets[j];
            if(n.clk||n.pins.size()<2)continue;
            for(size_t k=1;k<n.pins.size();k++){
                auto &sink=d.cells[n.pins[k].i];
                if(sink.io||sink.m->block)depth[j]=0;
            }
            auto out=n.pins[0];auto &c=d.cells[out.i];
            if(c.io||c.m->seq||c.m->block)continue;
            for(auto &a:sta.models.arcs[c.m][out.p]){
                int x=c.nets[a.input];
                if(x>=0)depth[x]=min(depth[x],1+depth[j]);
            }
        }
        for(int j:sta.order){
            auto &net=d.nets[j];auto &t=sta.t[j];
            bool near=depth[j]<=setting("RISK_DEPTH",2);
            if(net.clk||net.pins.size()<2||t.slack>(near?setting("IO_MARGIN",.49):setting("NET_MARGIN",.46)))continue;
            auto src=net.pins.front();
            auto &c=d.cells[src.i];
            if(c.io||c.m->block||c.m->seq)continue;
            auto m=c.m;
            if(t.len>setting("STAGE_LENGTH",700)&&t.cap>130&&net.pins.size()>=4&&
               m->ports.size()==2&&m->func==m->ports[0].name){
                Pt center=d.pos(src);
                vector<Term> loads(net.pins.begin()+1,net.pins.end());
                vector<Branch> plan;
                double best=estimate(m,load(center,loads))-.015;
                for(int k=2;k<=min(4,int(loads.size()));k++){
                    auto groups=tr.split(loads,k);
                    for(double scale:{.50,.75,1.}){
                        vector<Branch> trial;
                        Load parent;
                        double worst=0,length=0,area=0;
                        for(auto &g:groups){
                            Pt site=center+(tr.median(g)-center)*scale;
                            auto l=load(site,g);
                            double dist=(site-center).len();
                            int drive=l.cap>110?8:l.cap>48?4:2;
                            auto b=d.buf.at(drive);
                            parent.length+=dist;
                            parent.radius=max(parent.radius,dist);
                            parent.cap+=.18*dist+b->ports[0].cap;
                            length+=dist+l.length;
                            worst=max(worst,estimate(b,l));
                            area+=b->area();
                            trial.push_back({g,site,drive});
                        }
                        double score=estimate(m,parent)+worst+area*.002+max(0.,length-t.len)*.00008;
                        if(score<best){plan=move(trial);best=score;}
                    }
                }
                if(!plan.empty()){
                    vector<Term> pins{src};
                    for(auto &b:plan)pins.push_back(tr.buffer(b.pins,b.drive,b.site));
                    d.nets[j].pins=move(pins);count++;
                    continue;
                }
            }
            if(t.len<setting("STRESS_SPAN",135)||t.cap<20||m->drive>=4)continue;
            double s=max(t.late[0].s,t.late[1].s);
            double threshold=setting("STRESS_SLEW",.185);
            if(near&&m->drive==1&&net.pins.size()==2)
                threshold=min(threshold,setting("IO_SLEW",.16));
            if(s<threshold)continue;
            auto next=tr.size(src.i,2*m->drive);
            if(next!=m){tr.change(src.i,next);grown++;}
        }
        tr.rename();d.link();
        cerr<<"Long branches split "<<count<<" reinforced "<<grown<<" area delta "<<d.area()-initial<<endl;
    }
};
