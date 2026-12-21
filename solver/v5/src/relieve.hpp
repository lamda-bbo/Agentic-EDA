#pragma once
#include "trees.hpp"
#include "legal.hpp"
#include "sta.hpp"

// Compare isolating side loads and repeating a common trunk using
// characterized arcs, including the load seen by the original driver.
// Run before hold repair. All proposals in a sweep use the same STA.
struct Relieve {
    Trees &tr;
    Circuit &d;
    STA sta;
    Relieve(Trees &t,Library &lib):tr(t),d(t.d),sta(d,lib){}
    struct Plan {
        vector<Term> keep,group;
        Pt site;
        int drive=0;
        double score=0;
    };
    double price=setting("RELIEVE_PRICE",.0015);
    double lengthCost=setting("RELIEVE_LENGTH",.00020);
    double slewCost=setting("RELIEVE_SLEW",.45);
    void search(int j,Plan &best){
        auto original=move(d.nets[j].pins);
        auto pins=original;
        int count=pins.size()-1;
        auto src=pins.front();
        Pt start=d.pos(src);
        auto base=sta.t[j];
        // Evaluate the extra receiver capacitance at its actual pin
        // location. The resulting slew feeds the repeater timing arc.
        int i=d.cells.size()-1,k=d.nets.size()-1;
        auto &c=d.cells[i];c.nets={j,k};
        auto slack=[&](Term t){return sta.pinSlack[t.i][t.p]-base.slack;};
        auto delta=[&](int id){
            auto &v=sta.t[id];
            double loss=-1e9;
            for(int p:{0,1}){
                auto now=v.late[p],old=base.late[p];
                if(old.a < -1e4)continue;
                if(now.a < -1e4)return 1e9;
                double residual=min(.052,base.setup[p]-base.slack);
                loss=max(loss,now.a-old.a+slewCost*(now.s-old.s)-residual);
            }
            return loss<=-1e6?1e9:loss;
        };
        // Explore slack ranks and geometric neighborhoods. The extra net
        // is a scratch slot and isn't visible to downstream timing arcs.
        for(int mode=0;mode<2;mode++){
            auto key=[&](Term a){
                double r=(d.pos(a)-start).len();
                return mode?r:1000.*min(.35,slack(a))+.21*r;
            };
            stable_sort(pins.begin()+1,pins.end(),[&](Term a,Term b){return key(a)<key(b);});
            for(int p=mode?1:0;p<count;p++){
                if(p>3&&count>10&&p!=count-1&&p%(count/5))continue;
                vector<Term> keep(pins.begin(),pins.begin()+1+p),group(pins.begin()+1+p,pins.end());
                double rel=10,far=10;
                for(int a=1;a<=p;a++)rel=min(rel,slack(pins[a]));
                for(auto t:group)far=min(far,slack(t));
                auto loc=tr.median(group);
                auto dr=loc-start;
                double dist=dr.len();
                d.nets[j].pins=keep;d.nets[j].pins.push_back({i,0});
                d.nets[k].pins={{i,1}};
                d.nets[k].pins.insert(d.nets[k].pins.end(),group.begin(),group.end());
                for(double u:{min(.38,3./max(1.,dist)),.55,.95}){
                    if(dist<8&&u>.45)break;
                    c.r=d.core.clip(start+dr*u);
                    for(int drive:{2,4,8,16}){
                        if(!d.buf.count(drive)||!d.buf.at(drive))continue;
                        c.m=d.buf.at(drive);
                        for(int id:{j,k}){
                            sta.t[id]=TimingNet{};
                            sta.load(id);
                            sta.forward(id);
                        }
                        if(sta.t[k].cap>drive*24)continue;
                        double delay=max(delta(j)-rel,delta(k)-far);
                        double cost=price*c.m->area()+lengthCost*max(-10.,sta.t[j].len+sta.t[k].len-base.len);
                        double score=-delay-cost;
                        if(score>best.score)best={keep,group,c.r,drive,score};
                    }
                }
            }
        }
        sta.t[j]=base;
        d.nets[j].pins=move(original);
    }
    void run(int rounds,double limit,Legal *sites=nullptr){
        // The legal-site pass visits a wider slack window on loads
        // where detours and nonuniform Elmore delay can reorder paths.
        double minCap=setting("HEAVY_LOAD",70),hold=setting("HEAVY_HOLD",.155);
        double rate=setting("HEAVY_GAIN",.011);
        double span=setting("HEAVY_SPAN",690),reach=setting("HEAVY_REACH",27);
        int quota=sites?setting("HEAVY_LIMIT",125):setting("RELIEVE_LIMIT",270);
        if(sites)sta.localTree=setting("LOCAL_TREE",0);
        if(sites)sta.ioFraction=setting("LAG_LATENCY",.30);
        if(!d.buf.count(2)||!d.buf.at(2))return;
        while(rounds--){
            sta.analyze(-1);
            if(sta.ends.empty())break;
            int mark=d.cells.size();
            // Reuse one spare slot to evaluate both arcs without copying
            // the graph or changing any existing receiver connections.
            tr.buffer({},2,{},false);
            sta.t.emplace_back();
            vector<pair<int,Plan>> plans;
            for(int j:sta.order){
                auto &n=d.nets[j];auto &m=sta.t[j];
                if(n.clk||n.pins.size()<2||n.pins.size()>96||m.cap<17||m.slack>=limit)continue;
                if(sites&&(m.cap<minCap||m.hslack<hold||m.len>span))continue;
                auto &c=d.cells[n.pins[0].i];
                if(c.io||c.m->block||sta.models.arcs[c.m][n.pins[0].p].empty())continue;
                Plan best;
                search(j,best);
                if(best.score>=(sites?rate:setting("RELIEVE_GAIN",.008)))
                    plans.emplace_back(j,move(best));
            }
            d.cells.pop_back();d.logic.pop_back();d.nets.pop_back();tr.next--;
            stable_sort(plans.begin(),plans.end(),[](auto &a,auto &b){return a.second.score>b.second.score;});
            double worst=sta.ends.front().slack;
            int modified=0;
            for(auto &[j,b]:plans){
                if(modified>=quota)break;
                pair<int,int> site;
                if(sites){
                    site=sites->vacancy(d.cells.size(),d.buf.at(b.drive),b.site,reach);
                    if(site.first<0)continue;
                }
                auto t=tr.buffer(move(b.group),b.drive,b.site);
                if(sites)sites->assign(t.i,site.first,site.second,0);
                b.keep.push_back(t);
                d.nets[j].pins=move(b.keep);modified++;
            }
            if(mark==int(d.cells.size()))break;
            tr.rename();d.link();sta.analyze(-1);
            cerr<<"Isolated "<<modified<<" of "<<plans.size()<<" setup "<<worst<<" -> "<<sta.ends.front().slack<<" hold "<<sta.shorts.front().slack<<endl;
        }
    }
};
