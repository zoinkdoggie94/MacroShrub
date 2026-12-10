#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include "core/replay.hpp"
#include <fstream>
#include <chrono>

using namespace geode::prelude;
namespace shrub {
enum class Mode { Idle, Record, Play };
struct Session {
    Mode mode=Mode::Idle;
    precision::Replay replay;
    size_t cursor=0;
    bool injecting=false, protectedAttempt=false, originalTest=false;
    uint64_t frame=0;
    std::string error;
    void protect(PlayLayer* p) {
        if (!p) return;
        if (!protectedAttempt) originalTest=p->m_isTestMode;
        protectedAttempt=true; p->m_isTestMode=true;
    }
    void stop() { mode=Mode::Idle; cursor=0; }
};
Session session;
void alert(std::string const& message) { FLAlertLayer::create("MacroShrub",message,"OK")->show(); }
// Never overwrite a saved macro. Each save receives a fresh unique filename.
std::filesystem::path directory() {
    auto path=std::filesystem::path(Mod::get()->getSaveDir().string())/"macros";
    std::filesystem::create_directories(path); return path;
}
void save() {
    auto bytes=precision::encode(session.replay);
    auto stamp=std::chrono::system_clock::now().time_since_epoch().count();
    auto path=directory()/(std::to_string(stamp)+".shrub");
    for(unsigned suffix=0;std::filesystem::exists(path);++suffix)
        path=directory()/(std::to_string(stamp)+"-"+std::to_string(suffix)+".shrub");
    auto temp=path; temp += ".tmp";
    std::ofstream out(temp,std::ios::binary|std::ios::trunc);
    out.write(reinterpret_cast<char const*>(bytes.data()),std::streamsize(bytes.size()));
    out.flush(); if(!out) throw std::runtime_error("Macro could not be written");
    out.close(); if(!out) throw std::runtime_error("Macro could not be closed");
    std::filesystem::rename(temp,path);
}
void load(std::filesystem::path const& path) {
    auto size=std::filesystem::file_size(path);
    if(size>90000028) throw std::runtime_error("Macro exceeds size limit");
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    std::ifstream in(path,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size)))
        throw std::runtime_error("Macro could not be read");
    auto replay=precision::decode(bytes);
    session.stop(); session.replay=std::move(replay);
}
class Manager : public Popup {
    CCLabelBMFont* status=nullptr;
    std::vector<std::filesystem::path> files;
    size_t selected=0;
    void refresh() {
        auto const& s=session;
        std::string mode=s.mode==Mode::Record?"Recording":s.mode==Mode::Play?"Playback":"Idle";
        status->setString(fmt::format("{} | {} inputs\nLevel {} | {}\n{}",mode,s.replay.inputs.size(),s.replay.level,
            s.protectedAttempt?"Protected attempt":"Unassisted",
            files.empty()?"No saved macros":files[selected].filename().string()).c_str());
    }
    void button(char const* text,float x,float y,SEL_MenuHandler action) {
        auto item=CCMenuItemSpriteExtra::create(ButtonSprite::create(text),this,action);
        item->setScale(.65f); item->setPosition({x,y}); m_buttonMenu->addChild(item);
    }
    template<class F> void attempt(F f) { try {f();refresh();} catch(std::exception const& e){alert(e.what());} }
    void record(CCObject*) { attempt([&]{
        auto p=PlayLayer::get(); if(!p) throw std::runtime_error("Open a level first");
        if(session.mode==Mode::Record) {save();session.stop();return;}
        if(!session.replay.inputs.empty()) save();
        session.replay={240,static_cast<uint64_t>(p->m_level->m_levelID.value()),{}};
        session.replay.inputs.reserve(65536); session.mode=Mode::Record;
        p->resetLevelFromStart();
    }); }
    void play(CCObject*) { attempt([&]{
        auto p=PlayLayer::get(); if(!p) throw std::runtime_error("Open a level first");
        if(session.replay.inputs.empty()) throw std::runtime_error("Load or record a macro first");
        if(session.replay.level!=static_cast<uint64_t>(p->m_level->m_levelID.value()))
            throw std::runtime_error("This macro belongs to a different level");
        // Substep support must be implemented before active CBF playback is enabled.
        if(auto cbf=Loader::get()->getLoadedMod("syzzi.click_between_frames"))
            if(!cbf->getSettingValue<bool>("soft-toggle"))
                throw std::runtime_error("CBF substep playback is not validated in this development build");
        session.mode=Mode::Play; p->resetLevelFromStart(); session.protect(p);
    }); }
    void stop(CCObject*) { attempt([&]{
        if(session.mode==Mode::Record) save();
        session.stop(); if(auto p=PlayLayer::get()) {
            session.injecting=true;
            for(int b=1;b<=3;++b) {p->handleButton(false,b,true);p->handleButton(false,b,false);}
            session.injecting=false;
        }
    }); }
    void saveMacro(CCObject*) { attempt([&]{save();scan();}); }
    void loadMacro(CCObject*) { attempt([&]{if(files.empty()) throw std::runtime_error("No saved macros");load(files[selected]);}); }
    void next(CCObject*) { if(!files.empty()) selected=(selected+1)%files.size(); refresh(); }
    void previous(CCObject*) { if(!files.empty()) selected=(selected+files.size()-1)%files.size(); refresh(); }
    void scan() {
        files.clear(); for(auto const& entry:std::filesystem::directory_iterator(directory()))
            if(entry.is_regular_file() && entry.path().extension()==".shrub") files.push_back(entry.path());
        std::sort(files.begin(),files.end()); selected=0;
    }
public:
    static Manager* create() {
        auto p=new Manager;
        if(p->init(360,230)) {p->autorelease();p->setup();return p;}
        delete p;return nullptr;
    }
    void setup() {
        setTitle("MacroShrub • Development");
        status=CCLabelBMFont::create("","chatFont.fnt");status->setScale(.65f);
        status->setPosition({180,153});m_mainLayer->addChild(status);
        button("Record",65,96,menu_selector(Manager::record));
        button("Play",180,96,menu_selector(Manager::play));
        button("Stop",295,96,menu_selector(Manager::stop));
        button("Save copy",95,58,menu_selector(Manager::saveMacro));
        button("Load",250,58,menu_selector(Manager::loadMacro));
        button("<",35,25,menu_selector(Manager::previous));
        button(">",325,25,menu_selector(Manager::next));
        attempt([&]{scan();});
    }
};
}
class $modify(ShrubPause,PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto menu=CCMenu::create();menu->setPosition({0,0});
        auto item=CCMenuItemSpriteExtra::create(ButtonSprite::create("Macros"),this,menu_selector(ShrubPause::open));
        item->setScale(.6f);item->setPosition({55,25});menu->addChild(item);addChild(menu);
    }
    void open(CCObject*) { if(auto popup=shrub::Manager::create()) popup->show(); }
};
class $modify(ShrubGame,GJBaseGameLayer) {
    void handleButton(bool down,int button,bool player1) {
        auto& s=shrub::session;
        if(s.mode==shrub::Mode::Play && !s.injecting && PlayLayer::get()==this) return;
        if(s.mode==shrub::Mode::Record && PlayLayer::get()==this && button>=1 && button<=3) {
            if(s.replay.inputs.size()<65536) s.replay.inputs.push_back({s.frame,uint8_t(!player1),uint8_t(button-1),down});
            else {s.stop();s.error="Recording capacity reached";}
        }
        GJBaseGameLayer::handleButton(down,button,player1);
    }
    void processCommands(float dt,bool half,bool last) {
        GJBaseGameLayer::processCommands(dt,half,last);
        auto& s=shrub::session;
        if(s.mode==shrub::Mode::Idle || PlayLayer::get()!=this) return;
        s.frame=m_gameState.m_currentProgress;
        if(s.mode==shrub::Mode::Play) {
            s.injecting=true;
            while(s.cursor<s.replay.inputs.size() && s.replay.inputs[s.cursor].tick<=s.frame) {
                auto const& i=s.replay.inputs[s.cursor++];
                GJBaseGameLayer::handleButton(i.down,i.button+1,i.player==0);
            }
            s.injecting=false;
        }
    }
};
class $modify(ShrubPlay,PlayLayer) {
    void resetLevel() {
        auto& s=shrub::session;
        if(s.protectedAttempt) m_isTestMode=s.originalTest;
        s.protectedAttempt=false;s.frame=0;s.cursor=0;
        if(s.mode==shrub::Mode::Record && !s.replay.inputs.empty()) {
            try {shrub::save();s.replay.inputs.clear();}
            catch(std::exception const& e) {s.error=e.what();s.stop();}
        }
        if(Mod::get()->getSettingValue<bool>("safe-mode") ||
            (s.mode!=shrub::Mode::Idle && Mod::get()->getSettingValue<bool>("auto-safe-mode"))) s.protect(this);
        PlayLayer::resetLevel();
        if(s.protectedAttempt) m_isTestMode=true;
    }
    void levelComplete() {
        auto& s=shrub::session;
        if(s.protectedAttempt) m_isTestMode=true;
        PlayLayer::levelComplete();
        if(s.mode==shrub::Mode::Record) try {shrub::save();}catch(std::exception const& e){s.error=e.what();}
    }
    void onQuit() {
        auto& s=shrub::session;
        if(s.mode==shrub::Mode::Record) try {shrub::save();}catch(std::exception const& e){s.error=e.what();}
        PlayLayer::onQuit();s.stop();s.protectedAttempt=false;
    }
};
class $modify(ShrubLevel,GJGameLevel) {
    void savePercentage(int percent,bool practice,int clicks,int attempts,bool valid) {
        if(shrub::session.protectedAttempt && PlayLayer::get() && PlayLayer::get()->m_level==this) return;
        GJGameLevel::savePercentage(percent,practice,clicks,attempts,valid);
    }
};
