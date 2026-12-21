#include "distribute.hpp"
#include "vent.hpp"
#include "chains.hpp"
#include "defer.hpp"
#include "phase.hpp"
#include "decode.hpp"
#include "select.hpp"
#include "multi.hpp"
#include "settle.hpp"
#include "compact.hpp"
#include "congestion.hpp"
#include "advance.hpp"
#include "fabric.hpp"
#include "masked.hpp"
#include "columns.hpp"
#include "decision.hpp"
#include "control.hpp"
#include "isolate.hpp"
#include "products.hpp"
#include "speculate.hpp"
#include "trim.hpp"
#include "trunks.hpp"
#include "shield.hpp"
#include "tune.hpp"
#include "common.hpp"
#include "size.hpp"
#include "shortcut.hpp"
#include "remap.hpp"
#include "power.hpp"
#include "delay.hpp"
#include "clock.hpp"
#include "optimize.hpp"
#include "global.hpp"
#include "shuffle.hpp"
#include "trees.hpp"
#include "legal.hpp"
#include "exchange.hpp"
#include "eco.hpp"
#include "share_select.hpp"
#include "finaltree.hpp"
#include "relieve.hpp"
#include "launch.hpp"
#include "reflow.hpp"
int main(){
    Circuit d;d.read(cin);
    ifstream is("timing");Library models;models.read(d,is);
    Trees opt(d);opt.ties();if(setting("FLAT",1))opt.flatten();
    ifstream tt("truth");
    Shuffle rewrite(d,models,tt);
    if(setting("MULTI",1))reduceOutputs(rewrite);
    if(setting("PHASE",1))choosePhase(rewrite);
    if(int fan=setting("DECODE",0))ReadTable(rewrite,fan).run();
    if(int fan=setting("READS",0))SelectTrees(rewrite,fan).run();
    if(int n=setting("EARLY_CSE",0))common(rewrite,n);
    if(setting("FAB",0)){
        STA s(d,models);s.ideal=true;s.analyze(-1);
        Fabric(rewrite).run(s.order);
    }
    if(setting("COL",0)){
        STA s(d,models);s.ideal=true;s.analyze(-1);
        Columns(rewrite,s.order).run(s.order);
    }
    if(setting("LINEAR",1))rewrite.linear();
    if(setting("PREDECODE",1))rewrite.predecode();
    if(setting("SHUFFLE",1))rewrite.permutations();
    if(setting("FOLD",1))rewrite.run();
    if(setting("BANKS",1)){rewrite.reduce(false);rewrite.reduce(true);}
    if(setting("MASK",0))Masked(rewrite).run();
    if(setting("PRODUCTS",1))products(rewrite);
    if(setting("OBSERVE",0))rewrite.observe();
    if(setting("ISOLATE_DATA",0))Isolate(rewrite).run();
    if(setting("CONTROL",0))simplifyControls(rewrite);
    if(int n=setting("COMPACT",0))Compact(rewrite).run(n);
    if(setting("PI_DEC",0))Decision(rewrite).inputs();
    if(setting("AHEAD",0)){
        STA s(d,models);s.ideal=true;s.analyze(-1);
        Advance(rewrite,s.order).run(s.order);
    }
    if(setting("SPEC",1))Speculate(rewrite).run();
    rewrite.Prefix::run(setting("REWRITE",12));
    if(int n=setting("DIV",0)){
        Decision(rewrite).internal(n);
        rewrite.Prefix::run(setting("POST_DIV",25));
    }
    if(setting("CSE",5)>1)common(rewrite,setting("CSE",5));
    if(int n=setting("DEFER",0))Defer(rewrite).run(n);
    if(int n=setting("CHAIN",0))shortenChains(rewrite,n);
    Activity power(rewrite);Global g(d);g.early();
    power.weigh(setting("EXPONENT",0));
    for(auto &n:d.nets)if(!n.clk&&!n.pins.empty()&&d.cells[n.pins[0].i].io)n.weight*=setting("IN_WEIGHT",.75);
    if(double v=setting("EARLY_ATTRACT",0)){
        STA s(d,models);s.wirecap=s.wireR=0;s.ideal=true;s.analyze(-1);
        g.critical(s,v);
    }
    g.run(setting("STEPS",470),true);
    vector<int> degree;
    if(setting("FAST_FO",0)>0){
        STA sta(d,models);sta.wirecap=sta.wireR=0;sta.analyze(-1);
        degree.resize(d.nets.size());
        for(int j:sta.order)if(!d.nets[j].clk&&sta.t[j].slack<setting("FAST_MARGIN",.32)*d.period)
            degree[j]=setting("FAST_FO",14);
    }
    opt.run(false,degree);
    if(setting("SKIP1",1))Shortcut(rewrite).run(setting("BYPASS",.015));
    Optimize phy(opt,models);phy.improve();
    power.weigh(setting("EXPONENT",0));
    for(auto &n:d.nets)if(!n.clk&&!n.pins.empty()&&d.cells[n.pins[0].i].io)n.weight*=setting("IN_WEIGHT",.75);
    g.critical(phy.sta,setting("LATE_ATTRACT",0));
    if(setting("RELAX",0))g.run(setting("RELAX",160),false);
    if(setting("BRANCHES",1))phy.branch();
    phy.resize(setting("FINAL",.12),setting("SLEW2",.070),2);
    if(setting("SKIP2",1))Shortcut(rewrite).run(setting("BYPASS",.015));
    phy.sta.skew.assign(d.cells.size(),.22);
    phy.resize(setting("GUARD",.20),setting("LIMIT",.18),2);
    phy.sta.skew.clear();
    Remap(rewrite).run(setting("REMAP",4));
    if(setting("RECOVER",1))Sizing(opt,models).run();
    if(int n=setting("PRESPREAD",0))Congestion::run(d,n,true);
    if(int n=setting("SETTLE",0))Settle(d).run(n);
    if(double target=setting("SMOOTH_ROWS",0))redistribute(d,target);
    if(setting("PRELEGAL",1)){
        Legal l(d);l.run();l.refine(3);
        if(int n=setting("INSERT",0)){
            Exchange e(l,models);
            fill(e.movable.begin(),e.movable.end(),true);
            e.insert(n);
        }
    }
    shield(opt,models);
    Tune(rewrite).run(opt,setting("TUNE",5));
    if(setting("BUS",1))reinforce(opt,models);
    if(setting("ISOLATE",0))boundaryLoad(opt,models);
    Clock(opt).run();
    if(int n=setting("PRE_SPLIT",0))
        Relieve(opt,models).run(n,setting("EARLY_SPLIT",-.97));
    if(int n=setting("FAST_LAUNCH",0))
        Launch(opt,models).run(setting("LAUNCH_THRESHOLD",-.78),n);
    Delay delay(opt,models);
    if(setting("SKEW",0)>0)delay.skew(setting("SKEW",0));
    if(setting("RECLAIM",1))reclaim(opt,models);
    Remap(rewrite).run(setting("POST_CUT",2),true);
    if(setting("DECOUPLE",1))decouple(opt,models);
    if(setting("TRUNKS",1))Trunks(opt,models).run();
    if(setting("COMPOUND",0))reduceDrivers(opt,models);
    if(int n=setting("POST_SPLIT",0))
        Relieve(opt,models).run(n,setting("LATE_SPLIT",-.91));
    int padStart=d.cells.size();
    delay.repair(setting("HOLD_ROUNDS",8));
    if(int n=setting("DILATIONS",0))Congestion::run(d,n);
    if(int n=setting("RESETTLE",0))Settle(d).run(n);
    if(double target=setting("SMOOTH_ROWS",0))redistribute(d,target);
    Legal l(d);
    if(double v=setting("VENT",0))openChannels(l,v);
    l.run();l.refine(3);
    if(int n=setting("FINAL_INSERT",0))Exchange(l,models).insert(n);
    if(setting("SWAPS",0))Exchange(l,models).run(setting("SWAPS",0),setting("RADIUS",6));
    if(int n=setting("REFINE_TREES",0))Exchange(l,models).refineTrees(n);
    if(setting("ECO",0))LateSizing(opt,l,models).run(setting("ECO",0));
    if(setting("LIGHT",0)>0)LateSizing(opt,l,models).recover(setting("LIGHT",0));
    if(double bound=setting("SLEW_GUARD",0))LateSizing(opt,l,models).run(1,bound);
    if(int n=setting("PATH_CHECKS",0))LateSizing(opt,l,models).focus(n);
    if(int n=setting("IO_CHECKS",0))
        LateSizing(opt,l,models).boundary(n,setting("IO_FRACTION",1.),
                                         setting("IO_RESERVE",min(.29,.11*d.period)));
    double saved=0;
    if(int n=setting("SELECT_FAN",0)){
        double start=d.area();
        shareSelect(rewrite,opt,l,n);
        saved=max(0.,start-d.area());
    }
    if(double x=setting("ELECTRIC",0))LateSizing(opt,l,models).electrical(x,saved);
    if(double x=setting("SPLIT_AREA",0))LateSizing(opt,l,models).splitLoads(x);
    if(double m=setting("MERGE_OUTPUT",0))LateSizing(opt,l,models).combine(m);
    double beforeRecovery=d.area();
    if(double x=setting("RECHECK",0))LateSizing(opt,l,models).recover(x,true);
    if(double r=setting("CENTER_RISK",0))LateSizing(opt,l,models).centerDrivers(r);
    // Spend a bounded share of the recovery on the most severe
    // residual overloads, including newly strengthened outputs.
    double reclaimed=max(0.,beforeRecovery-d.area());
    if(double share=setting("ELECTRIC_REUSE",0);share>0&&reclaimed>0)
        LateSizing(opt,l,models).electrical(0.,0.,min(1.,share)*reclaimed);
    if(int n=setting("CONE_CHECKS",0)){
        // Rebuild the timing graph and candidate ranking after each
        // batch. Changed drivers can uncover a parallel critical path.
        int rounds=clamp(int(setting("CONE_ROUNDS",1)),1,10);
        for(int k=0;k<rounds;k++){
            double area=d.area();
            LateSizing(opt,l,models).focus(n,true);
            if(d.area()==area)break;
        }
    }
    repairLoads(opt,l,models);
    balanceLoads(opt,l,models);
    if(setting("PIN_ROUNDS",0))Tune(rewrite).finish(opt,setting("PIN_ROUNDS",0));
    if(double f=setting("REMOTE_HOLD",0))delay.remote(l,f,setting("REMOTE_SPAN",190));
    if(setting("TRIM",0))Trim(d,models).run(padStart,setting("TRIM",0));
    if(models.readControls(d))delay.controls(l,setting("REMOVAL",.196));
    if(int n=setting("FINAL_TREE",0))finishTrees(opt,l,models,n);
    if(int n=setting("REFLOW",0))reflow(l,n);
    if(int n=setting("HEAVY_ROUNDS",0)){
        Relieve(opt,models).run(n,setting("HEAVY_WINDOW",-.53),&l);
        d.report("refined");
    }
    // Delaying a downstream capture can free an earlier register
    // to move. Use a fresh timing graph for the second sweep.
    if(int n=setting("PRECAPTURE",0))
        delay.capture(l,setting("PREGOAL",-.65),n);
    if(int n=setting("CAPTURE_PINS",0))
        delay.capture(l,setting("CAPTURE_GOAL",-.72),n);
    if(double f=setting("PATCH",0))delay.localHold(l,f,setting("LATE_ROUNDS",12));
    // At a short period, budget the final electrical repairs against
    // the measured critical cones after all clock and site changes.
    if(setting("LAST_BALANCE",0)>0){
        balanceLoads(opt,l,models,true);
        d.report("refined");
    }
    if(setting("DILATIONS",0)){
        Congestion check(d);
        if(setting("REFLOW",0))measurePeak(check);
    }
    l.write(cout);
    DemandMap(d,15).report();
    STA timer(d,models);timer.analyze(setting("PATHS",1));
    // Pass the selected placement's nominal setup and hold margins to the
    // router. These rows are metadata, separate from logical connectivity.
    bool loads=setting("TREE_RC",0)>0;
    for(int j:timer.order){
        auto &t=timer.t[j];
        if(d.nets[j].clk||t.len<40||t.slack>max(.5,d.period*.35))continue;
        cout<<"Q "<<d.nets[j].name<<" "<<t.slack<<" "<<t.hslack<<" "
            <<max(t.late[0].s,t.late[1].s)<<" "<<t.len<<"\n";
        auto &net=d.nets[j];
        if(loads&&net.pins.size()>2){
            cout<<"L "<<net.name;
            for(size_t k=1;k<net.pins.size();k++)cout<<" "<<d.port(net.pins[k]).cap;
            cout<<"\n";
        }
    }
    cerr<<"Final activity load "<<power.compute(timer,0)<<" fF"<<endl;
    double clockLoad=0;
    for(int j:timer.order)if(d.nets[j].clk)clockLoad+=timer.t[j].cap;
    cerr<<"Clock load "<<clockLoad<<" fF"<<endl;
    // The router can spend more of its coupling budget on active signals.
    if(setting("SWITCH_COST",0)>0)for(int j:timer.order){
        auto &n=d.nets[j];
        if(n.clk||n.pins.size()<2)continue;
        cout<<"A "<<n.name<<" "<<power.signals[j].alpha<<"\n";
    }
    if(!cout.flush()){
        cerr<<"Failed to write complete layout"<<endl;
        return 1;
    }
}
