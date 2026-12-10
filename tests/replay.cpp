#include "replay.hpp"
#include <iostream>
using namespace precision;
void check(bool b) { if(!b) throw std::runtime_error("Test assertion failed"); }
template<class F> void rejects(F f) { bool rejected=false; try { f(); } catch(std::runtime_error const&) { rejected=true; } check(rejected); }
int main() {
    Replay r{1000000,123,{{0,0,0,true},{3,1,2,true},{3,0,0,false},{3,0,0,true},{7,1,2,false},{9,0,0,false}}};
    auto bytes=encode(r); check(decode(bytes)==r);
    for(size_t n=0;n<bytes.size();++n) rejects([&]{decode(std::span(bytes).first(n));});
    auto bad=bytes; bad[4]=2; rejects([&]{decode(bad);});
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
    std::cout<<"Replay tests passed\n";
}
