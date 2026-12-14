#pragma once
#include "replay.hpp"
namespace precision {
// Strict bounded readers for documented input-only replay formats.
class WireReader {
    std::span<uint8_t const> data;
    size_t pos=0;
public:
    explicit WireReader(std::span<uint8_t const> bytes):data(bytes){}
    size_t remaining()const{return data.size()-pos;}
    size_t position()const{return pos;}
    uint64_t fixed(unsigned n,bool big=false){
        if(n>8||n>remaining())throw std::runtime_error("Truncated replay");
        uint64_t v=0;for(unsigned i=0;i<n;++i){auto shift=big?(n-i-1)*8:i*8;v|=uint64_t(data[pos++])<<shift;}return v;
    }
    uint64_t var(){
        uint64_t v=0;for(unsigned i=0;i<10;++i){auto b=fixed(1);if(i==9&&b>1)throw std::runtime_error("Invalid variable integer");v|=(b&127)<<(7*i);if(!(b&128))return v;}throw std::runtime_error("Invalid variable integer");
    }
    std::string str(bool varLength=true){
        auto n=varLength?var():fixed(2);if(n>4096||n>remaining())throw std::runtime_error("Invalid replay string");
        std::string result(reinterpret_cast<char const*>(data.data()+pos),size_t(n));pos+=size_t(n);return result;
    }
    std::span<uint8_t const> take(uint64_t n){if(n>remaining())throw std::runtime_error("Truncated replay section");auto r=data.subspan(pos,size_t(n));pos+=size_t(n);return r;}
};
inline uint64_t wholeTick(double seconds){
    auto tick=seconds*240.0;if(!std::isfinite(tick)||tick<0||tick>86400.0*240||std::abs(tick-std::round(tick))>0.0001)throw std::runtime_error("Subframe or unsupported timing cannot be imported losslessly");return uint64_t(std::llround(tick));
}
inline Replay importGdr2Bytes(std::span<uint8_t const> bytes){
    WireReader r(bytes);auto magic=r.take(3);if(std::string_view(reinterpret_cast<char const*>(magic.data()),3)!="GDR"||r.var()!=2)throw std::runtime_error("Unsupported GDR2 version");
    if(!r.str().empty())throw std::runtime_error("GDR2 custom input extensions require their original bot");
    r.str();r.str();auto duration=std::bit_cast<float>(uint32_t(r.fixed(4,true)));r.var();auto rate=std::bit_cast<double>(r.fixed(8,true));
    if(rate!=240.0)throw std::runtime_error("Only 240 TPS input-only GDR2 is supported");
    r.var();r.var();auto ldm=r.var(),platformer=r.var();if(ldm>1||platformer>1)throw std::runtime_error("Invalid GDR2 flags");
    auto bot=r.str();r.var();Replay result;result.level=r.var();result.levelName=r.str();
    if(bot=="xdBot"||bot=="XDBot")throw std::runtime_error("GDR2 xdBot timing adapter has not been verified; export a compatible GDR JSON");
    if(r.var()!=0||r.var()!=0)throw std::runtime_error("GDR2 replay extensions or death sequences cannot be imported losslessly");
    auto count=r.var(),p1=r.var();if(!count||count>65536||p1>count||count>r.remaining())throw std::runtime_error("Invalid GDR2 input count");
    uint64_t tick=0;result.inputs.reserve(size_t(count));
    for(uint64_t i=0;i<count;++i){if(i==p1)tick=0;auto packed=r.var(),delta=packed>>(platformer?3:1);auto button=platformer?((packed>>1)&3):1;
        if(delta>86400ull*240-tick||button<1||button>3)throw std::runtime_error("Invalid GDR2 input");tick+=delta;
        result.inputs.push_back({tick,uint8_t(i>=p1),uint8_t(button-1),bool(packed&1)});
    }
    if(r.remaining())throw std::runtime_error("Unexpected GDR2 trailing data");
    std::stable_sort(result.inputs.begin(),result.inputs.end(),[](auto const&a,auto const&b){return a.tick<b.tick;});
    if(std::isfinite(duration)&&duration>=0&&duration<86400)result.endTick=uint64_t(std::round(duration*240));
    result.endTick=std::max(result.endTick,result.inputs.back().tick);validate(result);return result;
}
inline Replay importTtr3Bytes(std::span<uint8_t const> bytes){
    WireReader r(bytes);auto magic=r.take(4);if(std::string_view(reinterpret_cast<char const*>(magic.data()),4)!="TTR3"||r.fixed(2)!=1||r.fixed(2)!=0)throw std::runtime_error("Unsupported TTR3 version");
    auto flags=r.fixed(4),header=r.fixed(4);
    if(flags&~uint64_t((1<<0)|(1<<2)|(1<<3)|(1<<9)))throw std::runtime_error("TTR3 requires a plain uncompressed Vanilla replay without anchors, RNG, or checkpoints");
    if(header<16||header>bytes.size())throw std::runtime_error("Invalid TTR3 header");
    WireReader meta(r.take(header-16));meta.fixed(8);meta.fixed(8);Replay result;result.level=meta.fixed(4);if(result.level>INT32_MAX)throw std::runtime_error("Invalid TTR3 level ID");
    result.levelName=meta.str(false);meta.str(false);if(std::bit_cast<double>(meta.fixed(8))!=240.0)throw std::runtime_error("Only 240 TPS TTR3 is supported");
    meta.fixed(4);meta.fixed(4);result.createdUnix=meta.fixed(8);meta.fixed(4);
    if(meta.remaining()&&meta.fixed(1)!=0)throw std::runtime_error("CBS or CBF TTR3 needs a substep adapter");
    if(meta.remaining()==8){auto duration=std::bit_cast<double>(meta.fixed(8));if(std::isfinite(duration)&&duration>=0&&duration<86400)result.endTick=uint64_t(std::round(duration*240));}
    if(meta.remaining())throw std::runtime_error("Unknown TTR3 metadata");
    if(r.fixed(2)!=1||r.fixed(1)!=1||r.fixed(3)!=0||r.fixed(8)!=0)throw std::runtime_error("TTR3 contains unsupported extra sections");
    auto size=r.fixed(8);if(size!=r.remaining())throw std::runtime_error("Invalid TTR3 section length");WireReader inputs(r.take(size));auto n=inputs.fixed(8);
    if(!n||n>65536||inputs.remaining()!=n*12)throw std::runtime_error("Invalid TTR3 input count");
    result.inputs.reserve(size_t(n));for(uint64_t i=0;i<n;++i){auto tick=wholeTick(std::bit_cast<double>(inputs.fixed(8)));auto button=inputs.fixed(1),flags=inputs.fixed(1),reserved=inputs.fixed(2);if(button<1||button>3||flags>3||reserved)throw std::runtime_error("Unsupported TTR3 input flags");result.inputs.push_back({tick,uint8_t(flags&1),uint8_t(button-1),bool(flags&2)});}
    result.endTick=std::max(result.endTick,result.inputs.back().tick);validate(result);return result;
}
}
