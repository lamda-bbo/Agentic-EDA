#pragma once
#include "detail.h"

// Placement and resizing can strand a weak driver with too much load,
// especially near a macro. Isolate a residual overload with a repeater
// on an actual free site. Evaluate the upstream and downstream loads
// before changing connectivity.
void repairLimits(){
    vector<int> issues;
    for(int j=0;j<int(net.size());j++){
        auto &n=net[j];int d=n.drv;
        if(d<0||n.unsafe||n.clock||n.sinks.empty()||gate(d).io||gate(d).cell().tie)continue;
        bool direct=j<nOrigNet&&!n.edited&&n.sinks.size()==1&&gate(n.sinks.front()).io&&!gate(d).fixed;
        if(worst(rc[j].c)>.965f*port(d).limit||worst(sta[d].slew)>maxTransition){
            bool keep=false;
            for(int s:n.sinks)if((gate(s).io&&!direct)||port(s).clk)keep=true;
            if(!keep)issues.push_back(j);
        }
    }
    if(issues.empty())return;
    Detail::Occupancy grid;
    int count=0;
    for(int j:issues){
        auto &n=net[j];int d=n.drv;
        auto &g=gate(d);auto &m=g.cell();
        auto &q=port(d);Point src=loc(d);
        bool direct=gate(n.sinks[0]).io;
        Box b;RF load{};
        for(int s:n.sinks){
            b.add(loc(s));
            for(int r=0;r<2;r++)load[r]+=direct?cap(s):port(s).cap[r];
        }
        Point toward=b.center()-src;
        float dist=src.dist(b.center());
        Point chosen{};
        int master=-1,flip=0;
        float best=INF;
        for(const string name:{"BUFx4","BUFx8","BUFx12f","BUFx16f"}){
            int k=mid.at(name+"_ASAP7_75t_L");auto &c=lib[k];
            int w=c.w/sx;
            for(float move:{0.f,4.f,12.f,24.f,40.f,64.f}){
                if(move>.65f*dist)break;
                Point desired=src+toward*(move/max(.01f,dist));
                int xc=clamp(int(round((desired.x*dbu-x0-.5f*c.w)/sx)),0,nx-w);
                int yc=clamp(int(round((desired.y*dbu-rowY-.5f*c.h)/sy)),0,ny-1);
                float near=INF;int row=-1,col=-1;
                for(int delta=0;delta<=60&&delta*sy*scale<near+.5f;delta++){
                    for(int y:{yc-delta,yc+delta})if(y>=0&&y<ny){
                        for(int dir:{1,-1}){
                            int x=grid.near(y,xc,dir,360,w,true);
                            if(x<0)continue;
                            float v=scale*(abs(x-xc)*sx+delta*sy);
                            if(v<near){near=v;row=y;col=x;}
                        }
                    }
                }
                if(row<0)continue;
                Point pos={(x0+col*sx+.5f*c.w)*scale,(rowY+row*sy+.5f*c.h)*scale};
                float wire1=src.dist(pos)*wireFactor*wireC+.075f;
                float wire2=estLength(pos,n.sinks)*wireFactor*wireC+.075f*n.sinks.size();
                RF ca=c.ports[0].cap,cb=load;
                for(int r=0;r<2;r++){ca[r]+=wire1;cb[r]+=wire2;}
                if(worst(ca)>.90f*q.limit||worst(cb)>.90f*c.ports[1].limit)continue;
                auto before=outputTiming(owner(d),m,d-g.base,ca,sta.data()+g.base);
                if(worst(before.slew)>maxTransition*.90f)continue;
                auto &a=c.ports[1].arcs[0];
                float delta=0,sl=0;
                for(int r=0;r<2;r++){
                    float delay=a.delay[r].get(before.slew[r],cb[r]);
                    sl=max(sl,a.slew[r].get(before.slew[r],cb[r]));
                    delta+=.5f*(before.at[r]-sta[d].at[r]+delay);
                }
                if(sl>maxTransition*.92f)continue;
                float score=delta+.2f*sl+.8f*(wire1+wire2)+.3f*w;
                if(score<best){best=score;master=k;flip=flipRow[row];chosen=pos;}
            }
        }
        if(master<0)continue;
        auto sinks=move(n.sinks);
        int root=n.root;
        int inserted=newBuffer(root,sinks,chosen,master);
        auto &buf=gate(inserted);
        buf.flip=flip;grid.set(buf,0);
        net[j].sinks={inserted};net[j].edited=true;pin[inserted].net=j;
        ++count;
    }
    logmsg("Final electrical repairs ",count," of ",issues.size());
    if(count){
        prepareTiming();parasitics();propagate();
        reportSTA("repaired");
    }
}
