#pragma once
#include "core.h"
// Linear-time connectivity check independent of the tree construction.
// Original endpoints retain their root. Every inserted cell is a unary
// non-inverting buffer, with one parent and a nonempty output net.
void verifyTrees(){
    vector<unsigned char> seen(pin.size(),0);
    vector<int> visit;
    for(int j=0;j<nOrigNet;j++){
        if(!net[j].edited)continue;
        if(net[j].unsafe||net[j].clock)fail("Modified protected net");
        int p=net[j].drv;
        if(p<0||p>=int(oldNet.size())||oldNet[p]!=j||pin[p].net!=j)fail("Driver changed");
        visit.push_back(j);
    }
    int newCount=0;
    while(!visit.empty()){
        int j=visit.back();visit.pop_back();
        int root=net[j].root;
        if(net[j].sinks.empty())fail("Empty tree branch");
        for(int s:net[j].sinks){
            if(seen[s]||pin[s].net!=j||port(s).out)fail("Tree inconsistency");
            seen[s]=1;
            if(s<int(oldNet.size())){
                if(oldNet[s]!=root)fail("Sink changed roots");
            }else{
                auto &b=gate(s);
                if(!b.cell().repeater()||b.base!=s||b.end()!=s+2)fail("Invalid buffer");
                int k=pin[s+1].net;
                if(k<nOrigNet||net[k].drv!=s+1||net[k].root!=root)fail("Invalid branch");
                visit.push_back(k);newCount++;
            }
        }
    }
    if(newCount!=int(inst.size())-nOrig)fail("Orphan buffer");
    for(int p=0;p<int(oldNet.size());p++){
        int j=oldNet[p];
        if(j<0||!net[j].edited){
            if(j!=pin[p].net)fail("Unexpected edit");
        }else if(!port(p).out&&!seen[p])fail("Lost sink");
    }
}
