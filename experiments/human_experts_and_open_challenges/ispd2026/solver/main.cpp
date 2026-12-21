#include "library.h"
#include "design.h"
#include "constraints.h"
#include "legal.h"
#include "emit.h"
#include "buffer.h"
#include "sta.h"
#include "optimize.h"
#include "power.h"
#include "move.h"
#include "prune.h"
#include "verify.h"
#include "outliers.h"
#include "trees.h"
#include "window.h"
#include "detail.h"
#include "repair.h"
#include "mobile.h"
#include "critical.h"
#include "align.h"
#include "recover.h"

// Start near minimum input capacitance, with a low-leakage master.
// The swaps here and in the timing iterations preserve the pin layout
// in our flat array (the canonical order is direction, then pin name).
void initialMasters() {
    for (auto &g : inst) {
        if (g.fixed) continue;
        float best = INF;
        for (int k : groups[g.cell().group]) {
            const auto &cell = lib[k];
            if (cell.vt || cell.name.starts_with("HB") || cell.name.starts_with("CK")) continue;
            float score = cell.sumCap + .001f * cell.w;
            if (score < best) {
                g.m = k;
                best = score;
            }
        }
    }
}

void refreshActivity(int passes) {
    computeActivity(passes);
    activityCost();
}

void runOptimization() {
    prepareTiming();
    parasitics();
    propagate();
    initCost(reportSTA("initial"));

    // Remove long detours before placing repeaters on those wires.
    initialMasters();
    removeDetours(8);
    bufferDesign();
    legalize();
    verifyPlacement();
    prepareTiming();
    parasitics();
    propagate();
    reportSTA("buffered");

    refreshActivity(17);
    optimize(14);
    improvePlacement(2, 1);
    parasitics();
    propagate();
    reportSTA("moved");
    optimize(7);
    pruneBuffers();
    refreshActivity(17);
    reportSTA("pruned");
    optimize(9);
    Critical::place(42,52,4);
    Critical::compact(30,30,.56f,.46f);

    // Introduce the distributed wire slew term once initial sizing
    // has removed the gross overloads in the unbuffered design.
    refineSlew=true;
    parasitics();propagate();

    // Evaluate alternative topologies after the timing pressures
    // stabilize. Alternate sizing with small on-site placement moves.
    Routing::rebuild();
    reportSTA("trees");
    refreshActivity(17);
    optimize(12, [] { Detail::place(2, 1.8f); });
    refreshActivity(18);
    Critical::place(32,36,2.5f,15);
    Routing::rebuild();
    reportSTA("revised");
    refreshActivity(18);
    optimize(10, [] { Detail::place(1, 2.2f); });

    Align::run(2);
    Window::polish(5, 65);
    Mobile::run(6);
    recoverSlack();
    repairLimits();
    reportSTA("metrics");
    computeActivity(24);
    reportPower();
    reportLeakage();
}

void restoreNets(){
    // If even minimum-width buffers cannot be packed, return to the
    // original unbuffered connectivity and use minimum widths.
    inst.resize(nOrig);net.resize(nOrigNet);pin.resize(oldNet.size());
    for(int i=0;i<nOrig;i++){
        auto &g=inst[i];g.x=orig[i].x;g.y=orig[i].y;
    }
    for(int j=0;j<nOrigNet;j++)if(net[j].edited)net[j].sinks.clear();
    for(int p=0;p<int(oldNet.size());p++){
        int j=pin[p].net=oldNet[p];
        if(j>=0&&net[j].edited&&net[j].drv!=p)net[j].sinks.push_back(p);
    }
    for(auto &n:net)n.edited=false;
    legalize();
}

int main(int argc, char **argv) {
    if (argc != 6) return 1;
    try {
        readPlatform(argv[2], argv[5]);
        readDef(string(argv[1]) + "/contest.def");
        readSDC(string(argv[1]) + "/contest.sdc");
        prepareRows();
        try {
            runOptimization();
        } catch (const NoSpace &) {
            restoreNets();
        }
        verifyPlacement();
        verifyTrees();
        emit(argv[1], argv[3]);
    } catch (const NoSpace &) {
        cerr << "Insufficient legal row space for the minimum footprints\n";
        return 2;
    } catch (const exception &e) {
        cerr << e.what() << '\n';
        return 2;
    }
}
