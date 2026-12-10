#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <span>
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
struct Replay {
    uint32_t ticksPerSecond = 240;
    uint64_t level = 0;
    std::vector<Input> inputs;
    bool operator==(Replay const&) const = default;
};
inline void validate(Replay const& r) {
    if (!r.ticksPerSecond || r.ticksPerSecond > 1000000000 || r.inputs.size() > 10000000)
        throw std::runtime_error("Invalid replay clock or input count");
    uint64_t last = 0;
    for (auto const& i : r.inputs) {
        if (i.tick < last || i.player > 1 || i.button > 2)
            throw std::runtime_error("Invalid input order, player or button");
        last = i.tick;
    }
}
inline std::vector<uint8_t> encode(Replay const& r) {
    validate(r);
    std::vector<uint8_t> out;
    out.reserve(28 + r.inputs.size() * 9);
    auto put = [&](uint64_t n, unsigned bytes) {
        for (unsigned j = 0; j < bytes; ++j) out.push_back(uint8_t(n >> (8*j)));
    };
    put(0x31524350,4); // PCR1, little endian
    put(1,4); put(r.ticksPerSecond,4); put(r.level,8); put(r.inputs.size(),8);
    for (auto const& i : r.inputs) {
        put(i.tick,8); put(i.player | (i.button << 1) | (unsigned(i.down) << 3),1);
    }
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
    if (get(4) != 0x31524350 || get(4) != 1) throw std::runtime_error("Unsupported replay format/version");
    Replay r; r.ticksPerSecond = uint32_t(get(4)); r.level = get(8);
    auto count = get(8);
    if (count > 10000000 || count != (bytes.size()-cursor)/9 || (bytes.size()-cursor)%9)
        throw std::runtime_error("Invalid replay length");
    r.inputs.reserve(size_t(count));
    for (uint64_t j=0; j<count; ++j) {
        auto tick = get(8), flags = get(1);
        if (flags & ~uint64_t(15)) throw std::runtime_error("Unknown input flags");
        r.inputs.push_back({tick,uint8_t(flags&1),uint8_t((flags>>1)&3),bool(flags&8)});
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
public:
    explicit History(Replay r):current(std::move(r)) { validate(current); }
    Replay const& value() const { return current; }
    void commit(Replay r) {
        validate(r); undoStack.push_back(current); current=std::move(r); redoStack.clear();
    }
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
