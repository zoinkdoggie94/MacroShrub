#pragma once
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <span>
#include <vector>
namespace precision {
// AVI 1.0, uncompressed 24-bit BGR, positive-height bottom-up DIB.
// No platform-specific codec, subprocess, or external binary required.
class AviWriter {
    std::ofstream out;
    std::filesystem::path dest,tmp;
    uint32_t w,h,fps,stride,bytes,count=0;
    std::streampos riffSize,totalFrames,streamFrames,moviSize,moviBase;
    std::vector<uint32_t> offsets;
    std::vector<uint8_t> row;
    bool finished=false;
    void u16(uint16_t n){out.put(char(n));out.put(char(n>>8));}
    void u32(uint32_t n){u16(uint16_t(n));u16(uint16_t(n>>16));}
    void four(char const* s){out.write(s,4);}
    std::streampos mark(){auto p=out.tellp();u32(0);return p;}
    void patch(std::streampos p,uint32_t n){auto end=out.tellp();out.seekp(p);u32(n);out.seekp(end);}
    void listEnd(std::streampos p){patch(p,uint32_t(out.tellp()-p-std::streamoff(4)));}
public:
    AviWriter(std::filesystem::path path,uint32_t width,uint32_t height,uint32_t rate):dest(std::move(path)),tmp(dest),w(width),h(height),fps(rate) {
        if(!w||!h||w>1920||h>1080||!fps||fps>120)throw std::runtime_error("Unsupported video dimensions or frame rate");
        stride=(w*3+3)&~3u;bytes=stride*h;row.resize(stride);tmp+=".partial";
        if(std::filesystem::exists(dest)||std::filesystem::exists(tmp))throw std::runtime_error("Choose a new video filename");
        out.open(tmp,std::ios::binary);if(!out)throw std::runtime_error("Cannot create video");
        four("RIFF");riffSize=mark();four("AVI ");
        four("LIST");auto hdrl=mark();four("hdrl");
        four("avih");u32(56);u32(1000000/fps);u32(bytes*fps);u32(0);u32(0x10);totalFrames=mark();u32(0);u32(1);u32(bytes);u32(w);u32(h);for(int n=0;n<4;++n)u32(0);
        four("LIST");auto strl=mark();four("strl");
        four("strh");u32(56);four("vids");four("DIB ");u32(0);u16(0);u16(0);u32(0);u32(1);u32(fps);u32(0);streamFrames=mark();u32(bytes);u32(0xffffffff);u32(bytes);u16(0);u16(0);u16(uint16_t(w));u16(uint16_t(h));
        four("strf");u32(40);u32(40);u32(w);u32(h);u16(1);u16(24);u32(0);u32(bytes);for(int n=0;n<4;++n)u32(0);
        listEnd(strl);listEnd(hdrl);
        four("LIST");moviSize=mark();moviBase=out.tellp();four("movi");
        if(!out)throw std::runtime_error("Video header could not be written");
    }
    ~AviWriter(){if(!finished){try{finish();}catch(...){}}}
    uint32_t frames()const{return count;}
    bool full()const{return uint64_t(count+1)*(bytes+24)>512ull*1024*1024;}
    void frame(std::span<uint8_t const> rgb,uint32_t sw,uint32_t sh,uint32_t channels) {
        if(finished||full())throw std::runtime_error("Video reached its storage limit");
        if(!sw||!sh||(channels!=3&&channels!=4)||uint64_t(sw)*sh*channels!=rgb.size())throw std::runtime_error("Invalid captured frame");
        offsets.push_back(uint32_t(out.tellp()-moviBase));four("00db");u32(bytes);
        for(uint32_t y=0;y<h;++y){
            auto sy=uint64_t(h-1-y)*sh/h;
            for(uint32_t x=0;x<w;++x){auto src=(sy*sw+uint64_t(x)*sw/w)*channels;row[x*3]=rgb[src+2];row[x*3+1]=rgb[src+1];row[x*3+2]=rgb[src];}
            out.write(reinterpret_cast<char const*>(row.data()),row.size());
        }
        if(!out)throw std::runtime_error("Video write failed");++count;
    }
    void finish(){
        if(finished)return;
        if(!count){out.close();std::filesystem::remove(tmp);finished=true;return;}
        listEnd(moviSize);four("idx1");u32(count*16);
        for(uint32_t n=0;n<count;++n){four("00db");u32(0x10);u32(offsets[n]);u32(bytes);}
        patch(totalFrames,count);patch(streamFrames,count);listEnd(riffSize);
        out.close();if(!out)throw std::runtime_error("Video could not be finalized");
        if(std::filesystem::exists(dest))throw std::runtime_error("Video destination already exists");
        std::filesystem::rename(tmp,dest);finished=true;
    }
};
}
