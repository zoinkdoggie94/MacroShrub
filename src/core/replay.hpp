#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <stdexcept>
#include <vector>

namespace precision {
// Integer clock supplied by the simulation adapter. No wall-clock conversion.
struct Input {
    uint64_t tick;
    uint8_t player, button;
    bool down;
    bool operator==(Input const&) const = default;
};
struct Probe {
    uint64_t tick;float x1,y1,x2,y2;
    bool operator==(Probe const&) const = default;
};
struct Replay {
    uint32_t ticksPerSecond = 240;
    uint64_t level = 0;
    std::vector<Input> inputs;
    uint64_t createdUnix=0;
    std::string levelName;
    uint64_t endTick=0;
    uint64_t levelHash=0;
    std::vector<Probe> probes;
    bool operator==(Replay const&) const = default;
};
inline void validate(Replay const& r) {
    if (!r.ticksPerSecond || r.ticksPerSecond > 1000000000 || r.inputs.size() > 10000000 || r.levelName.size()>1024 || r.probes.size()>100000)
        throw std::runtime_error("Invalid replay clock or input count");
    uint64_t last = 0;
    for (auto const& i : r.inputs) {
        if (i.tick < last || i.player > 1 || i.button > 2)
            throw std::runtime_error("Invalid input order, player or button");
        last = i.tick;
    }
    last=0;
    for(auto const&p:r.probes){
        if(p.tick<last || !std::isfinite(p.x1) || !std::isfinite(p.y1) || !std::isfinite(p.x2) || !std::isfinite(p.y2))throw std::runtime_error("Invalid replay diagnostic sample");
        last=p.tick;
    }
}
inline uint64_t levelFingerprint(std::string_view data) {
    uint64_t hash=14695981039346656037ull;
    for(unsigned char c:data){hash^=c;hash*=1099511628211ull;}
    return hash;
}
inline uint32_t checksum(std::span<uint8_t const> bytes) {
    uint32_t crc=0xffffffffu;
    for(auto b:bytes){crc^=b;for(int i=0;i<8;++i)crc=(crc>>1)^(0xedb88320u & (0u-(crc&1u)));}
    return ~crc;
}
inline std::vector<uint8_t> encode(Replay const& r) {
    validate(r);
    std::vector<uint8_t> out;
    out.reserve(64 + r.levelName.size() + r.inputs.size() * 9+r.probes.size()*24);
    auto put = [&](uint64_t n, unsigned bytes) {
        for (unsigned j = 0; j < bytes; ++j) out.push_back(uint8_t(n >> (8*j)));
    };
    put(0x31524350,4); // PCR1, little endian
    put(5,4); put(r.ticksPerSecond,4); put(r.level,8); put(r.inputs.size(),8);
    put(r.createdUnix,8);put(r.endTick,8);put(r.levelHash,8);put(r.levelName.size(),4);
    for(unsigned char c:r.levelName)put(c,1);
    put(r.probes.size(),4);
    for (auto const& i : r.inputs) {
        put(i.tick,8); put(i.player | (i.button << 1) | (unsigned(i.down) << 3),1);
    }
    for(auto const&p:r.probes){put(p.tick,8);for(float value:{p.x1,p.y1,p.x2,p.y2})put(std::bit_cast<uint32_t>(value),4);}
    put(checksum(out),4);
    return out;
}
inline Replay decode(std::span<uint8_t const> bytes) {
    size_t cursor = 0;
    auto get = [&](unsigned n) {
        if (n > bytes.size()-cursor) throw std::runtime_error("Truncated replay");
        uint64_t v = 0;
        for (unsigned j=0; j<n; ++j) v |= uint64_t(bytes[cursor++]) << (8*j);
        return v;
    };
    if(get(4)!=0x31524350)throw std::runtime_error("Unsupported replay format");
    auto version=get(4);
    if(version<1 || version>5)throw std::runtime_error("Unsupported replay version");
    if(version>=2){
        if(bytes.size()<44)throw std::runtime_error("Truncated replay");
        size_t tail=bytes.size()-4;uint32_t stored=0;
        for(unsigned j=0;j<4;++j)stored|=uint32_t(bytes[tail+j])<<(8*j);
        if(checksum(bytes.first(tail))!=stored)throw std::runtime_error("Replay checksum mismatch");
        bytes=bytes.first(tail);
    }
    Replay r; r.ticksPerSecond = uint32_t(get(4)); r.level = get(8);
    auto count = get(8);
    if(version>=2){
        r.createdUnix=get(8);if(version>=3)r.endTick=get(8);if(version>=4)r.levelHash=get(8);auto length=get(4);
        if(length>1024 || length>bytes.size()-cursor)throw std::runtime_error("Invalid level name length");
        r.levelName.reserve(size_t(length));for(uint64_t n=0;n<length;++n)r.levelName.push_back(char(get(1)));
    }
    auto probes=version>=5?get(4):0;
    if (count > 10000000 || probes>100000 || count*9+probes*24!=bytes.size()-cursor)
        throw std::runtime_error("Invalid replay length");
    r.inputs.reserve(size_t(count));
    for (uint64_t j=0; j<count; ++j) {
        auto tick = get(8), flags = get(1);
        if (flags & ~uint64_t(15)) throw std::runtime_error("Unknown input flags");
        r.inputs.push_back({tick,uint8_t(flags&1),uint8_t((flags>>1)&3),bool(flags&8)});
    }
    r.probes.reserve(size_t(probes));
    for(uint64_t n=0;n<probes;++n){
        Probe p{};p.tick=get(8);
        for(float* value:{&p.x1,&p.y1,&p.x2,&p.y2})*value=std::bit_cast<float>(uint32_t(get(4)));
        r.probes.push_back(p);
    }
    validate(r); return r;
}
// Owns the replay so editor changes cannot invalidate playback memory.
class Playback {
    Replay replay;
    size_t cursor = 0;
    uint64_t last = 0;
    std::array<bool,6> held{};
public:
    explicit Playback(Replay r): replay(std::move(r)) { validate(replay); }
    template<class Emit> void release(Emit emit) {
        for (uint8_t p=0;p<2;++p) for(uint8_t b=0;b<3;++b)
            if (held[p*3+b]) { emit(Input{last,p,b,false}); held[p*3+b]=false; }
    }
    template<class Emit> void seek(uint64_t tick, Emit emit) {
        release(emit); cursor=0; last=tick;
        // Restore held state before tick; events at tick remain queued.
        while(cursor<replay.inputs.size() && replay.inputs[cursor].tick<tick) {
            auto const& i=replay.inputs[cursor++]; held[i.player*3+i.button]=i.down;
        }
        for(uint8_t p=0;p<2;++p) for(uint8_t b=0;b<3;++b)
            if(held[p*3+b]) emit(Input{tick,p,b,true});
    }
    template<class Emit> void advance(uint64_t tick, Emit emit) {
        if(tick<last) throw std::runtime_error("Clock moved backwards: explicit checkpoint seek required");
        while(cursor<replay.inputs.size() && replay.inputs[cursor].tick<=tick) {
            auto const& i=replay.inputs[cursor++]; emit(i); held[i.player*3+i.button]=i.down;
        }
        last=tick;
    }
    bool finished() const { return cursor==replay.inputs.size(); }
};
// Policy only: a game adapter must guard all persistence and submission paths.
class AttemptProtection {
    bool tainted=false;
public:
    void begin(bool manual) { tainted=manual; }
    void assist(bool automatic=true) { tainted |= automatic; }
    void enableManual() { tainted=true; }
    bool protectedAttempt() const { return tainted; }
};
class History {
    Replay current;
    std::vector<Replay> undoStack, redoStack;
    static size_t weight(Replay const& r) {return sizeof(Replay)+r.inputs.size()*sizeof(Input)+r.probes.size()*sizeof(Probe)+r.levelName.size();}
    void makeRoom() {
        size_t bytes=weight(current);
        for(auto const& r:undoStack)bytes+=weight(r);
        while(!undoStack.empty() && (undoStack.size()>=32 || bytes>8*1024*1024)) {
            bytes-=weight(undoStack.front());undoStack.erase(undoStack.begin());
        }
    }
public:
    explicit History(Replay r):current(std::move(r)) { validate(current); }
    Replay const& value() const { return current; }
    void commit(Replay r) {
        if(r==current)return;
        if(r.inputs!=current.inputs)r.probes.clear();
        if(!r.inputs.empty())r.endTick=std::max(r.endTick,r.inputs.back().tick);
        validate(r);redoStack.clear();makeRoom();undoStack.push_back(current);current=std::move(r);
    }
    bool canUndo() const {return !undoStack.empty();}
    bool canRedo() const {return !redoStack.empty();}
    bool undo() {
        if(undoStack.empty()) return false;
        redoStack.push_back(current); current=std::move(undoStack.back()); undoStack.pop_back(); return true;
    }
    bool redo() {
        if(redoStack.empty()) return false;
        undoStack.push_back(current); current=std::move(redoStack.back()); redoStack.pop_back(); return true;
    }
};
}
