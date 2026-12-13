#pragma once
#include "replay.hpp"
#include <filesystem>
#include <fstream>
#include <utility>
namespace precision {
struct TraceBounds {double minX,minY,maxX,maxY;};
inline TraceBounds traceBounds(Replay const& r) {
    if(r.probes.empty())throw std::runtime_error("No recorded position samples");
    validate(r);auto const&p=r.probes.front();TraceBounds b{p.x1,p.y1,p.x1,p.y1};
    for(auto const& s:r.probes){for(double x:{s.x1,s.x2}){b.minX=std::min(b.minX,x);b.maxX=std::max(b.maxX,x);}for(double y:{s.y1,s.y2}){b.minY=std::min(b.minY,y);b.maxY=std::max(b.maxY,y);}}
    return b;
}
inline std::pair<float,float> tracePoint(TraceBounds b,double x,double y,int width,int height){
    double scale=std::min(width/std::max(1.,b.maxX-b.minX),height/std::max(1.,b.maxY-b.minY));
    return {float((x-b.minX)*scale+(width-(b.maxX-b.minX)*scale)/2),float((y-b.minY)*scale+(height-(b.maxY-b.minY)*scale)/2)};
}
// Portable GIF89a animation of recorded samples, not rendered game footage.
// Bounded output and periodic dictionary resets avoid native codec dependencies.
inline void writeTraceGif(std::filesystem::path const& path,Replay const& r){
    auto bounds=traceBounds(r);
    if(std::filesystem::exists(path))throw std::runtime_error("Choose a new GIF filename");
    constexpr int w=240,h=120;
    auto tmp=path;tmp+=".tmp";if(std::filesystem::exists(tmp))throw std::runtime_error("Interrupted GIF exists; choose another name");
    try{
        std::ofstream out(tmp,std::ios::binary);
        auto byte=[&](unsigned n){out.put(char(n));};
        auto word=[&](unsigned n){byte(n&255);byte(n>>8);};
        out.write("GIF89a",6);word(w);word(h);byte(0xf1);byte(0);byte(0);
        for(unsigned c:{17,24,35,90,207,232,240,177,102,245,245,245})byte(c);
        byte(0x21);byte(0xff);byte(11);out.write("NETSCAPE2.0",11);byte(3);byte(1);word(0);byte(0);
        std::vector<uint8_t> pixels(w*h,0);
        auto dot=[&](float x,float y,int color){auto p=tracePoint(bounds,x,y,w-8,h-8);int px=4+int(p.first),py=h-5-int(p.second);
            for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)if(px+dx>=0&&px+dx<w&&py+dy>=0&&py+dy<h)pixels[(py+dy)*w+px+dx]=uint8_t(color);
        };
        auto stride=std::max<size_t>(1,(r.probes.size()+119)/120);
        for(size_t start=0;start<r.probes.size();start+=stride){
            auto end=std::min(start+stride,r.probes.size());
            for(size_t n=start;n<end;++n){auto const&p=r.probes[n];dot(p.x1,p.y1,1);dot(p.x2,p.y2,2);}
            auto next=end<r.probes.size()?r.probes[end].tick:std::max(r.endTick,r.probes[end-1].tick);
            auto delta=next-r.probes[start].tick;unsigned delay=unsigned(std::clamp(double(delta)*100/r.ticksPerSecond,2.,65535.));
            byte(0x21);byte(0xf9);byte(4);byte(4);word(delay);byte(0);byte(0);
            byte(0x2c);word(0);word(0);word(w);word(h);byte(0);byte(2);
            std::vector<uint8_t> encoded;unsigned bits=0,buffer=0;
            auto code=[&](unsigned value){buffer|=value<<bits;bits+=3;if(bits>=8){encoded.push_back(uint8_t(buffer));buffer>>=8;bits-=8;}};
            for(size_t n=0;n<pixels.size();n+=2){code(4);code(pixels[n]);if(n+1<pixels.size())code(pixels[n+1]);}
            code(5);if(bits)encoded.push_back(uint8_t(buffer));
            for(size_t n=0;n<encoded.size();n+=255){auto count=std::min<size_t>(255,encoded.size()-n);byte(unsigned(count));out.write(reinterpret_cast<char const*>(encoded.data()+n),count);}
            byte(0);
        }
        byte(0x3b);out.close();if(!out)throw std::runtime_error("GIF export failed");
        if(std::filesystem::exists(path))throw std::runtime_error("Destination already exists");
        std::filesystem::rename(tmp,path);
    }catch(...){std::error_code ec;std::filesystem::remove(tmp,ec);throw;}
}
}
