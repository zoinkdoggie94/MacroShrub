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
inline Replay pasteRange(Replay replay,std::span<Input const> inputs,uint64_t at) {
    for(auto input:inputs){
        if(input.tick>std::numeric_limits<uint64_t>::max()-at)throw std::runtime_error("Pasted input time overflows");
        input.tick+=at;replay.inputs.push_back(input);
    }
    std::stable_sort(replay.inputs.begin(),replay.inputs.end(),[](auto const&a,auto const&b){return a.tick<b.tick;});
    validate(replay);return replay;
}
}
