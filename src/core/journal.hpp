#pragma once
#include "replay.hpp"
#include <filesystem>
#include <fstream>
namespace precision {
class Journal {
    std::ofstream stream;
public:
    explicit Journal(std::filesystem::path const& path,Replay const& baseline) {
        if(std::filesystem::exists(path))throw std::runtime_error("Recovery journal already exists");
        auto bytes=encode(baseline);
        stream.open(path,std::ios::binary);
        std::array<uint8_t,8> header{'S','J','R','1',0,0,0,0};
        auto length=uint32_t(bytes.size());for(unsigned j=0;j<4;++j)header[4+j]=uint8_t(length>>(8*j));
        stream.write(reinterpret_cast<char const*>(header.data()),header.size());
        stream.write(reinterpret_cast<char const*>(bytes.data()),bytes.size());stream.flush();
        if(!stream)throw std::runtime_error("Cannot create recovery journal");
    }
    bool append(Input const& input) {
        std::array<uint8_t,13> bytes{};
        for(unsigned j=0;j<8;++j)bytes[j]=uint8_t(input.tick>>(8*j));
        bytes[8]=input.player|(input.button<<1)|(uint8_t(input.down)<<3);
        auto crc=checksum(std::span(bytes).first(9));for(unsigned j=0;j<4;++j)bytes[9+j]=uint8_t(crc>>(8*j));
        stream.write(reinterpret_cast<char const*>(bytes.data()),bytes.size());stream.flush();
        return bool(stream);
    }
};
struct Recovery {Replay replay;bool incompleteTail=false;};
inline Recovery recoverJournal(std::filesystem::path const& path) {
    if(std::filesystem::file_size(path)>100000000)throw std::runtime_error("Recovery journal exceeds size limit");
    std::ifstream in(path,std::ios::binary);std::array<uint8_t,8> header{};
    if(!in.read(reinterpret_cast<char*>(header.data()),header.size()) || header[0]!='S'||header[1]!='J'||header[2]!='R'||header[3]!='1')throw std::runtime_error("Invalid recovery journal");
    uint32_t length=0;for(unsigned j=0;j<4;++j)length|=uint32_t(header[4+j])<<(8*j);
    if(length>100000000 || length>std::filesystem::file_size(path)-8)throw std::runtime_error("Invalid recovery baseline length");
    std::vector<uint8_t> bytes(length);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),bytes.size()))throw std::runtime_error("Truncated recovery baseline");
    Recovery result{decode(bytes)};
    std::array<uint8_t,13> event{};
    while(in.read(reinterpret_cast<char*>(event.data()),event.size())) {
        uint32_t crc=0;for(unsigned j=0;j<4;++j)crc|=uint32_t(event[9+j])<<(8*j);
        if(checksum(std::span(event).first(9))!=crc){result.incompleteTail=true;break;}
        uint64_t tick=0;for(unsigned j=0;j<8;++j)tick|=uint64_t(event[j])<<(8*j);
        auto flags=event[8];
        if(flags>15 || ((flags>>1)&3)>2 || (!result.replay.inputs.empty() && tick<result.replay.inputs.back().tick) || result.replay.inputs.size()>=10000000){result.incompleteTail=true;break;}
        result.replay.inputs.push_back({tick,uint8_t(flags&1),uint8_t((flags>>1)&3),bool(flags&8)});
        result.replay.endTick=std::max(result.replay.endTick,tick);
    }
    if(in.gcount()!=0)result.incompleteTail=true;
    validate(result.replay);return result;
}
}
