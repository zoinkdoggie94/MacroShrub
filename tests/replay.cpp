#include "replay.hpp"
#include "edit.hpp"
#include "journal.hpp"
#include <iostream>
#include <random>
using namespace precision;
void check(bool b) { if(!b) throw std::runtime_error("Test assertion failed"); }
template<class F> void rejects(F f) { bool rejected=false; try { f(); } catch(std::runtime_error const&) { rejected=true; } check(rejected); }
int main() {
    Replay r{1000000,123,{{0,0,0,true},{3,1,2,true},{3,0,0,false},{3,0,0,true},{7,1,2,false},{9,0,0,false}}};
    r.createdUnix=1796886000;r.endTick=12;r.levelHash=levelFingerprint("1,1,2,30;");r.levelName="Test level";r.probes={{0,1,2,3,4},{5,5,6,7,8}};
    auto bytes=encode(r); check(decode(bytes)==r);
    for(size_t n=0;n<bytes.size();++n) rejects([&]{decode(std::span(bytes).first(n));});
    for(size_t n=0;n<bytes.size();++n) {auto corrupt=bytes;corrupt[n]^=1;rejects([&]{decode(corrupt);});}
    // Version 1 empty replay remains readable.
    std::vector<uint8_t> legacy(28,0);legacy[0]='P';legacy[1]='C';legacy[2]='R';legacy[3]='1';legacy[4]=1;legacy[8]=240;
    check(decode(legacy)==Replay{});
    auto bad=bytes; bad[4]=6; rejects([&]{decode(bad);});
    bad=bytes; bad.back()=255; rejects([&]{decode(bad);});
    bad=bytes; bad.push_back(0); rejects([&]{decode(bad);});
    Replay invalid=r; invalid.inputs[1].tick=10; rejects([&]{encode(invalid);});
    std::vector<Input> events; auto emit=[&](Input i){events.push_back(i);};
    Playback p(r); p.advance(0,emit); p.advance(3,emit); p.advance(9,emit);
    check(events==r.inputs); check(p.finished());
    rejects([&]{p.advance(2,emit);});
    events.clear(); p.seek(5,emit); check(events.size()==2);
    check(events[0]==Input{5,0,0,true}); check(events[1]==Input{5,1,2,true});
    p.advance(9,emit); check(events.size()==4);
    events.clear(); p.seek(0,emit); p.advance(9,emit); check(events==r.inputs);
    AttemptProtection guard; guard.begin(false); check(!guard.protectedAttempt());
    guard.assist(); guard.assist(false); check(guard.protectedAttempt());
    guard.begin(false); check(!guard.protectedAttempt()); guard.begin(true); check(guard.protectedAttempt());
    History h(r); auto edited=r; edited.inputs.pop_back(); h.commit(edited);
    check(h.undo() && h.value()==r); check(h.redo() && h.value()==edited);
    h.undo(); h.commit(r); check(!h.redo());
    check(levelFingerprint("abc")!=levelFingerprint("abd"));
    auto invalidProbe=r;invalidProbe.probes[0].x1=std::numeric_limits<float>::infinity();rejects([&]{encode(invalidProbe);});
    auto cut=eraseRange(r,1,3);check(cut.inputs.size()==3);check(cut.inputs[1]==r.inputs[4]);
    auto shifted=shiftRange(r,1,3,1,true);check(shifted.inputs[1].tick==2);check(shifted.inputs[3].down);
    rejects([&]{shiftRange(r,0,0,1,true);});rejects([&]{eraseRange(r,3,1);});
    auto high=r;high.inputs.back().tick=std::numeric_limits<uint64_t>::max();rejects([&]{shiftRange(high,5,5,1,false);});
    check(r.inputs[1].tick==3);
    History bounded(r);for(int n=0;n<100;++n)bounded.commit(r);
    unsigned undos=0;while(bounded.undo())++undos;check(undos==32);
    std::mt19937 random(42);
    for(unsigned trial=0;trial<2000;++trial){
        std::vector<uint8_t> corrupt(random()%256);for(auto& b:corrupt)b=uint8_t(random());
        try{decode(corrupt);}catch(std::runtime_error const&){}
    }
    auto path=std::filesystem::temp_directory_path()/"macroshrub-journal-test.bin";
    std::filesystem::remove(path);
    {Journal journal(path,Replay{});check(journal.append({1,0,0,true}));check(journal.append({2,1,2,false}));}
    auto recovered=recoverJournal(path);check(!recovered.incompleteTail);check(recovered.replay.inputs.size()==2);
    {std::ofstream tail(path,std::ios::binary|std::ios::app);tail.write("bad",3);}
    recovered=recoverJournal(path);check(recovered.incompleteTail);check(recovered.replay.inputs.size()==2);
    std::filesystem::resize_file(path,std::filesystem::file_size(path)-8);
    recovered=recoverJournal(path);check(recovered.incompleteTail);check(recovered.replay.inputs.size()==1);
    std::filesystem::remove(path);
    std::cout<<"Replay tests passed\n";
}
