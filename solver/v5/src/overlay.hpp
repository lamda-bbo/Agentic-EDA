#pragma once
// Hard-blockage search sees an immutable snapshot of the solved grid.
// Materialize small contiguous blocks only while a proposal needs them.
// A fixed scratch arena bounds memory even for very long detours.
struct Overlay {
    static constexpr unsigned bits=4,width=1u<<bits;
    static constexpr unsigned slotBits=20,slots=1u<<slotBits;
    struct Full {};
    const State *base;
    unsigned epoch=0,count,limit;
    mutable unsigned used=0;
    mutable vector<unsigned> index;
    unique_ptr<State[]> arena;
    Overlay(const vector<State> &original,size_t bytes):base(original.data()),count(original.size()),
        limit(min<size_t>(slots,bytes/(sizeof(State)*width))),index((count+width-1)/width),
        arena(new State[limit*width]){}
    void restart(){
        used=0;
        epoch+=slots;
        if(!epoch){fill(index.begin(),index.end(),0u);epoch=slots;}
    }
    __attribute__((noinline)) unsigned fetch(unsigned block)const{
        if(used>=limit)throw Full{};
        unsigned k=used++;
        unsigned start=block*width;
        if(start+width<=count)memcpy(arena.get()+k*width,base+start,sizeof(State)*width);
        else copy_n(base+start,count-start,arena.get()+k*width);
        index[block]=epoch+k;
        return k;
    }
    State &operator[](unsigned v)const{
        unsigned block=v>>bits,tag=index[block];
        unsigned k=tag-epoch;
        if(k>=slots)k=fetch(block);
        return arena[(k<<bits)+(v&(width-1))];
    }
};

struct StateArray {
    vector<State> dense;
    unique_ptr<Overlay> view;
    void resize(size_t n){dense.resize(n);}
    size_t size()const{return view?view->count:dense.size();}
    State& operator[](int v){return view?(*view)[v]:dense[v];}
    const State& operator[](int v)const{return view?(*view)[v]:dense[v];}
};
