#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
namespace precision {
// A normal reset may invoke the checkpoint hook internally, even with no checkpoint.
inline bool cancelAutoForCheckpoint(bool practice,bool checkpoint,bool restarting){return practice && checkpoint && !restarting;}
inline bool retryAutoAttempt(bool active,bool pending,bool failed,bool due){return active && pending && failed && due;}
inline bool wantsProtection(bool manual,bool automatic,bool assisted){return manual||(automatic&&assisted);}
class TapSequence {
    unsigned count=0;
    int64_t last=0;
public:
    void reset(){count=0;last=0;}
    bool tap(int64_t ms){
        if(!count || ms<last || ms-last>1200)count=0;
        last=ms;
        if(++count==5){reset();return true;}
        return false;
    }
};
struct PageBounds {std::size_t index,pages,begin,end;};
inline PageBounds paginate(std::size_t count,std::size_t requested,std::size_t pageSize){
    pageSize=std::max<std::size_t>(1,pageSize);
    auto pages=std::max<std::size_t>(1,count/pageSize+(count%pageSize!=0));
    auto index=std::min(requested,pages-1);
    auto begin=index*pageSize;
    return {index,pages,begin,begin+std::min(pageSize,count-begin)};
}
}
