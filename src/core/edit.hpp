#pragma once
#include "replay.hpp"
namespace precision {
inline void checkRange(Replay const& replay,size_t first,size_t last) {
    if(first>last || last>=replay.inputs.size())throw std::runtime_error("Selected input range is out of bounds");
}
inline Replay eraseRange(Replay replay,size_t first,size_t last) {
    checkRange(replay,first,last);
    replay.inputs.erase(replay.inputs.begin()+first,replay.inputs.begin()+last+1);
    return replay;
}
inline Replay shiftRange(Replay replay,size_t first,size_t last,uint64_t amount,bool earlier) {
    checkRange(replay,first,last);
    for(size_t n=first;n<=last;++n){
        auto& tick=replay.inputs[n].tick;
        if(earlier){if(amount>tick)throw std::runtime_error("Input would move before frame zero");tick-=amount;}
        else {if(amount>std::numeric_limits<uint64_t>::max()-tick)throw std::runtime_error("Input time overflows");tick+=amount;}
    }
    std::stable_sort(replay.inputs.begin(),replay.inputs.end(),[](Input const&a,Input const&b){return a.tick<b.tick;});
    return replay;
}
inline std::vector<Input> copyRange(Replay const& replay,size_t first,size_t last) {
    checkRange(replay,first,last);
    std::vector<Input> result(replay.inputs.begin()+first,replay.inputs.begin()+last+1);
    auto origin=result.front().tick;
    for(auto& input:result)input.tick-=origin;
    return result;
}
inline Replay moveInput(Replay replay,size_t index,uint64_t tick,size_t& newIndex) {
    checkRange(replay,index,index);
    auto event=replay.inputs[index];event.tick=tick;
    replay.inputs.erase(replay.inputs.begin()+index);
    auto pos=std::upper_bound(replay.inputs.begin(),replay.inputs.end(),tick,[](auto t,auto const&i){return t<i.tick;});
    newIndex=size_t(pos-replay.inputs.begin());replay.inputs.insert(pos,event);
    replay.probes.clear();replay.endTick=std::max(replay.endTick,tick);validate(replay);return replay;
}
inline Replay branchPrefix(Replay replay,size_t consumed,uint64_t tick) {
    if(consumed>replay.inputs.size() || (consumed && replay.inputs[consumed-1].tick>tick) ||
       (consumed<replay.inputs.size() && replay.inputs[consumed].tick<tick))throw std::runtime_error("Playback position is not aligned with the recording");
    replay.inputs.resize(consumed);
    replay.probes.erase(std::upper_bound(replay.probes.begin(),replay.probes.end(),tick,[](auto t,auto const&p){return t<p.tick;}),replay.probes.end());
    replay.endTick=tick;validate(replay);return replay;
}
inline Replay replaceSegment(Replay base,Replay const& take,uint64_t first,uint64_t last) {
    if(first>last)throw std::runtime_error("Segment start must precede end");
    if(!base.levelHash || base.levelHash!=take.levelHash || base.level!=take.level || base.ticksPerSecond!=take.ticksPerSecond)
        throw std::runtime_error("Segment requires the same level fingerprint and tick rate");
    auto begin=std::lower_bound(base.inputs.begin(),base.inputs.end(),first,[](auto const&i,auto t){return i.tick<t;});
    auto end=std::upper_bound(base.inputs.begin(),base.inputs.end(),last,[](auto t,auto const&i){return t<i.tick;});
    auto from=std::lower_bound(take.inputs.begin(),take.inputs.end(),first,[](auto const&i,auto t){return i.tick<t;});
    auto to=std::upper_bound(take.inputs.begin(),take.inputs.end(),last,[](auto t,auto const&i){return t<i.tick;});
    auto heldBefore=[](auto const& inputs,auto end){std::array<bool,6> held{};for(auto it=inputs.begin();it!=end;++it)held[it->player*3+it->button]=it->down;return held;};
    if(heldBefore(base.inputs,begin)!=heldBefore(take.inputs,from) || heldBefore(base.inputs,end)!=heldBefore(take.inputs,to))
        throw std::runtime_error("The takes have different held inputs at the segment boundary");
    auto index=base.inputs.erase(begin,end);base.inputs.insert(index,from,to);
    base.probes.clear();base.endTick=std::max(base.endTick,last);validate(base);return base;
}
inline Replay pasteRange(Replay replay,std::span<Input const> inputs,uint64_t at) {
    for(auto input:inputs){
        if(input.tick>std::numeric_limits<uint64_t>::max()-at)throw std::runtime_error("Pasted input time overflows");
        input.tick+=at;replay.inputs.push_back(input);
    }
    std::stable_sort(replay.inputs.begin(),replay.inputs.end(),[](auto const&a,auto const&b){return a.tick<b.tick;});
    validate(replay);return replay;
}
}
