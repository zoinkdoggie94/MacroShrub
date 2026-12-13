#pragma once
#include <Geode/cocos/misc_nodes/CCRenderTexture.h>
#include <Geode/cocos/platform/CCImage.h>
#include "core/avi.hpp"
#include "native_capture.hpp"
namespace shrub {
struct Capture {
    std::unique_ptr<precision::AviWriter> writer;
    Ref<CCRenderTexture> target;
    uint64_t nextTick=0;
    std::filesystem::path path;
    std::string status;
    static constexpr bool native=
#ifdef MACROSHRUB_NATIVE_CAPTURE
        true;
#else
        false;
#endif
    static std::string extension(){return native?".mp4":".avi";}
    bool active()const{
#ifdef MACROSHRUB_NATIVE_CAPTURE
        auto s=shrub_native_state();return s>=1&&s<=3;
#else
        return bool(writer);
#endif
    }
    std::string message()const{
#ifdef MACROSHRUB_NATIVE_CAPTURE
        return shrub_native_status();
#else
        return status;
#endif
    }
    bool failureAcknowledged=false;
    bool failed()const{
#ifdef MACROSHRUB_NATIVE_CAPTURE
        return !failureAcknowledged && shrub_native_state()==5;
#else
        return false;
#endif
    }
    void acknowledgeFailure(){failureAcknowledged=true;}
    bool saving()const{
#ifdef MACROSHRUB_NATIVE_CAPTURE
        return shrub_native_state()==3;
#else
        return false;
#endif
    }
    bool starting()const{
#ifdef MACROSHRUB_NATIVE_CAPTURE
        return shrub_native_state()==1;
#else
        return false;
#endif
    }
    bool ready()const{
#ifdef MACROSHRUB_NATIVE_CAPTURE
        return shrub_native_state()==4;
#else
        return !active()&&!path.empty()&&std::filesystem::exists(path);
#endif
    }
    void finish() {
#ifdef MACROSHRUB_NATIVE_CAPTURE
        shrub_native_stop();return;
#endif
        if(!writer)return;
        try{auto n=writer->frames();writer->finish();status=n?fmt::format("Saved {} frames: {}",n,path.filename().string()):"Capture ended before the first frame";}
        catch(std::exception const&e){status=e.what();}
        writer.reset();target=nullptr;
    }
    void start(std::filesystem::path destination){
        if(active())throw std::runtime_error("Finish the current capture first");
        failureAcknowledged=false;
#ifdef MACROSHRUB_NATIVE_CAPTURE
        if(!shrub_native_start(destination.string().c_str()))throw std::runtime_error(shrub_native_status());
        path=std::move(destination);return;
#endif
        auto size=CCDirector::sharedDirector()->getWinSize();
        if(size.width<1||size.height<1)throw std::runtime_error("Invalid game viewport");
        auto texture=CCRenderTexture::create(int(size.width),int(size.height));
        if(!texture)throw std::runtime_error("Could not allocate capture texture");
        auto width=480u,height=uint32_t(std::clamp(std::round(480.f*size.height/size.width),2.f,1080.f));
        auto output=std::make_unique<precision::AviWriter>(destination,width,height,30);
        target=texture;writer=std::move(output);path=std::move(destination);nextTick=0;status="Capturing gameplay at 30 FPS";
    }
    void update(PlayLayer* layer,uint64_t tick){
        if(native||!active()||tick<nextTick||!layer)return;
        try{
            target->beginWithClear(0,0,0,1);
            layer->visit();
            target->end();
            std::unique_ptr<CCImage> image(target->newCCImage(true));
            if(!image||!image->getData()||image->getBitsPerComponent()!=8)throw std::runtime_error("Game framebuffer read failed");
            auto w=uint32_t(image->getWidth()),h=uint32_t(image->getHeight()),channels=image->hasAlpha()?4u:3u;
            auto pixels=std::span<uint8_t const>(image->getData(),size_t(w)*h*channels);
            // Repeat the most recent available frame if a display update spans multiple output ticks.
            auto frames=std::min<uint64_t>(8,(tick-nextTick)/8+1);
            for(uint64_t n=0;n<frames;++n){if(writer->full()){finish();return;}writer->frame(pixels,w,h,channels);}
            nextTick=tick-((tick-nextTick)%8)+8;
        }catch(std::exception const&e){auto error=std::string(e.what());finish();status=error+"; capture stopped";}
    }
};
inline Capture capture;
}
