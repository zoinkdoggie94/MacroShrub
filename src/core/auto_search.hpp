#pragma once
#include "replay.hpp"
#include <random>
namespace precision {
// Bounded live-game search. Keep the longest surviving prefix and mutate its tail.
// No prediction or artificial collision bypass; the game evaluates each attempt.
class AutoSearch {
    std::mt19937 rng{0x53485242};
    std::vector<Input> best,trial;
    size_t cursor=0;
    uint64_t bestTick=0;
    unsigned attempt=0;
public:
    static constexpr unsigned limit=100;
    static constexpr uint64_t maxTick=240*180;
    bool active=false,failed=false;
    void start(uint32_t seed){rng.seed(seed);best.clear();trial.clear();cursor=0;bestTick=0;attempt=0;active=true;failed=false;}
    bool next(){
        if(!active||attempt>=limit){active=false;return false;}
        ++attempt;cursor=0;failed=false;trial.clear();
        uint64_t cut=bestTick>180?bestTick-uint64_t(30+rng()%150):0;
        if(attempt%10==0)cut=bestTick/2;
        bool held=false;
        for(auto const&i:best){if(i.tick>=cut)break;trial.push_back(i);held=i.down;}
        uint64_t t=cut;
        if(held){trial.push_back({t,0,0,false});++t;}
        while(t<maxTick){
            t+=1+rng()%100;if(t>=maxTick)break;
            trial.push_back({t,0,0,true});t+=1+rng()%100;
            if(t>=maxTick)break;trial.push_back({t,0,0,false});
        }
        return true;
    }
    template<class Emit> void advance(uint64_t tick,Emit emit){while(active&&!failed&&cursor<trial.size()&&trial[cursor].tick<=tick)emit(trial[cursor++]);}
    void observeFailure(uint64_t tick){if(!active||failed)return;failed=true;if(tick>bestTick){bestTick=tick;best.assign(trial.begin(),trial.begin()+cursor);}}
    std::vector<Input> solution(uint64_t tick)const{auto result=std::vector<Input>(trial.begin(),trial.begin()+cursor);if(!result.empty()&&result.back().down)result.push_back({std::max(tick,result.back().tick),0,0,false});return result;}
    unsigned attempts()const{return attempt;}
    uint64_t furthest()const{return bestTick;}
    void stop(){active=false;failed=false;}
};
}
