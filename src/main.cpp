#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include "core/replay.hpp"
#include "core/journal.hpp"
#include <fstream>
#include <chrono>

using namespace geode::prelude;
#include "progress.hpp"
namespace shrub {
enum class Mode { Idle, Record, Play };
struct Session {
    Mode mode=Mode::Idle;
    precision::Replay replay;
    size_t cursor=0,probeCursor=0;
    uint64_t lateInputs=0,positionMismatches=0;
    bool endApplied=false,pausedAtEnd=false;
    bool injecting=false, protectedAttempt=false, originalTest=false;
    uint64_t frame=0;
    bool stepping=false; unsigned pendingSteps=0; float speed=1.f;
    std::string error;
    std::unique_ptr<precision::Journal> journal;
    std::filesystem::path journalPath;
    bool journalClean=false;
    std::unique_ptr<ProgressSnapshot> progress;
    void restoreProgress() {if(protectedAttempt && progress)progress->restore();}
    void closeJournal() {
        journal.reset();
        if(journalClean && !journalPath.empty()){std::error_code ec;std::filesystem::remove(journalPath,ec);}
        journalPath.clear();journalClean=false;
    }
    void protect(PlayLayer* p) {
        if (!p || !p->m_level) return;
        if (!protectedAttempt) {originalTest=p->m_isTestMode;progress=std::make_unique<ProgressSnapshot>(p->m_level);}
        protectedAttempt=true; p->m_isTestMode=true;

    }
    void stop() { closeJournal();mode=Mode::Idle; cursor=0; stepping=false; pendingSteps=0; speed=1.f; }
};
Session session;
bool hitboxes=false;
std::string endBehavior="Release";
void alert(std::string const& message) { FLAlertLayer::create("MacroShrub",message,"OK")->show(); }
// Never overwrite a saved macro. Each save receives a fresh unique filename.
std::filesystem::path directory() {
    auto path=std::filesystem::path(Mod::get()->getSaveDir().string())/"macros";
    std::filesystem::create_directories(path); return path;
}
void startJournal() {
    session.closeJournal();
    auto stamp=std::chrono::system_clock::now().time_since_epoch().count();
    auto path=directory()/(std::to_string(stamp)+".shrubjournal");
    while(std::filesystem::exists(path))path=directory()/(std::to_string(++stamp)+".shrubjournal");
    session.journal=std::make_unique<precision::Journal>(path,session.replay);
    session.journalPath=path;session.journalClean=false;
}
void save() {
    if(session.mode==Mode::Record)session.replay.endTick=session.frame;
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
    std::filesystem::rename(temp,path);session.journalClean=true;
}
void load(std::filesystem::path const& path) {
    auto size=std::filesystem::file_size(path);
    if(size>100000000) throw std::runtime_error("Macro exceeds size limit");
    std::vector<uint8_t> bytes(static_cast<size_t>(size));
    std::ifstream in(path,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size)))
        throw std::runtime_error("Macro could not be read");
    auto replay=precision::decode(bytes);
    session.stop(); session.replay=std::move(replay);
}
void controlRecord() {
        auto p=PlayLayer::get(); if(!p) throw std::runtime_error("Open a level first");
        if(session.mode==Mode::Record) {save();session.stop();return;}
        if(auto cbf=Loader::get()->getLoadedMod("syzzi.click_between_frames"))
            if(!cbf->getSettingValue<bool>("soft-toggle")) throw std::runtime_error("CBF substep recording is not validated in this development build");
        if(!session.replay.inputs.empty()) save();
        session.replay={240,static_cast<uint64_t>(p->m_level->m_levelID.value()),{}};
        session.replay.levelHash=precision::levelFingerprint(p->m_level->m_levelString);
        session.replay.levelName=p->m_level->m_levelName.c_str();
        session.replay.createdUnix=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        session.error.clear();session.replay.inputs.reserve(65536);session.replay.probes.reserve(8192); session.mode=Mode::Record;
        p->resetLevelFromStart();
}
void controlPlay() {
        auto p=PlayLayer::get(); if(!p) throw std::runtime_error("Open a level first");
        if(session.replay.ticksPerSecond!=240)throw std::runtime_error("This replay requires an unsupported TPS");
        if(session.replay.inputs.empty()) throw std::runtime_error("Load or record a macro first");
        if(session.replay.level!=static_cast<uint64_t>(p->m_level->m_levelID.value()))
            throw std::runtime_error("This macro belongs to a different level");
        if(session.replay.levelHash && session.replay.levelHash!=precision::levelFingerprint(p->m_level->m_levelString))
            throw std::runtime_error("Level contents differ from the recording");
        if(!session.replay.levelHash && !session.replay.level)
            throw std::runtime_error("This older/imported local replay lacks a level fingerprint");
        // Substep support must be implemented before active CBF playback is enabled.
        if(auto cbf=Loader::get()->getLoadedMod("syzzi.click_between_frames"))
            if(!cbf->getSettingValue<bool>("soft-toggle"))
                throw std::runtime_error("CBF substep playback is not validated in this development build");
        if(session.mode==Mode::Record)save();
        session.closeJournal();session.mode=Mode::Play; p->resetLevelFromStart(); session.protect(p);
}
void controlStop() {
        bool releaseInputs=session.mode==Mode::Play || session.stepping || session.speed!=1.f;
        if(session.mode==Mode::Record) save();
        session.stop(); if(auto p=PlayLayer::get();p && releaseInputs) {
            session.injecting=true;
            for(int b=1;b<=3;++b) {p->handleButton(false,b,true);p->handleButton(false,b,false);}
            session.injecting=false;
        }
}
}
#include "editor.hpp"
#include "gdr.hpp"
namespace shrub {
class Manager : public Popup {
    std::vector<std::filesystem::path> files;
    size_t selected=0;
    TextInput* filename=nullptr;
    enum class Page {Home, Library, File, Tools};
    Page page=Page::Home;
    CCNode* content=nullptr;
    void label(std::string const& text,float y,float scale=.55f,float width=310) {
        auto node=CCLabelBMFont::create(text.c_str(),"chatFont.fnt");node->setScale(scale);
        node->limitLabelWidth(width,scale,.25f);node->setPosition({180,y});content->addChild(node);
    }
    void button(char const* text,float x,float y,SEL_MenuHandler action,float width=140,bool primary=false) {
        auto background=NineSlice::create("rounded.png"_spr);
        background->setContentSize({width,32});background->setColor(primary?ccColor3B{51,119,140}:ccColor3B{58,65,79});
        auto caption=CCLabelBMFont::create(text,"bigFont.fnt");caption->setScale(.4f);
        caption->limitLabelWidth(width-14,.4f,.25f);caption->setPosition({width/2,16});background->addChild(caption);
        auto item=CCMenuItemSpriteExtra::create(background,this,action);item->setPosition({x,y});m_buttonMenu->addChild(item);
    }
    void refresh() {
        if(!content)return;
        content->removeAllChildren();m_buttonMenu->removeAllChildren();filename=nullptr;
        auto const& state=session;
        if(page==Page::Home){
            setTitle("MacroShrub","bigFont.fnt",.65f);
            label(state.mode==Mode::Record?"Recording - pause here to save and stop":state.mode==Mode::Play?"Playing your macro":"Record a run, then play it back",190);
            if(state.mode==Mode::Idle && !state.stepping && state.speed==1.f){
                button("Record",100,145,menu_selector(Manager::record),140,true);
                button("Play",260,145,menu_selector(Manager::play));
            }else button(state.mode==Mode::Record?"Save & stop":"Stop assistance",180,145,menu_selector(Manager::stop),270,true);
            button("Saved macros",180,100,menu_selector(Manager::library),300);
            button("Tools",180,55,menu_selector(Manager::tools),140);
            label(state.protectedAttempt?"Progress protection is active":"Start recording from the beginning of this level",22,.42f);
        }else if(page==Page::Library){
            setTitle("Saved macros","bigFont.fnt",.65f);
            filename=TextInput::create(225,"Search saved macros","chatFont.fnt");filename->setPosition({145,190});content->addChild(filename);
            button("Find",295,190,menu_selector(Manager::search),65);
            label(files.empty()?"No saved macros yet":files[selected].stem().string(),145,.65f,230);
            label(files.empty()?"Record a run, then choose Save & stop":fmt::format("{} of {}",selected+1,files.size()),123,.45f);
            if(!files.empty()){
                button("<",40,145,menu_selector(Manager::previous),30);button(">",320,145,menu_selector(Manager::next),30);
                button("Load",100,85,menu_selector(Manager::loadMacro),140,true);
                button("Manage",260,85,menu_selector(Manager::manage));
            }
            button("Back",100,35,menu_selector(Manager::home));button("Import",260,35,menu_selector(Manager::importMacro));
        }else if(page==Page::File){
            setTitle("Manage saved macro","bigFont.fnt",.6f);
            label(files.empty()?"No macro selected":files[selected].stem().string(),192);
            filename=TextInput::create(290,"New name","chatFont.fnt");filename->setPosition({180,153});content->addChild(filename);
            button("Rename",100,108,menu_selector(Manager::renameMacro));button("Duplicate",260,108,menu_selector(Manager::duplicateMacro));
            button("Move to trash",180,67,menu_selector(Manager::deleteMacro),230);
            button("Back",180,25,menu_selector(Manager::library));
        }else{
            setTitle("Tools","bigFont.fnt",.65f);
            label(state.pendingSteps?"One frame queued - close menus and resume":fmt::format("{} inputs  /  speed {}x",state.replay.inputs.size(),state.speed),198);
            button("Edit inputs",100,163,menu_selector(Manager::edit));button("Speed",260,163,menu_selector(Manager::speed));
            button(state.stepping?"Disable stepping":"Enable stepping",100,121,menu_selector(Manager::stepping));
            button("Step once",260,121,menu_selector(Manager::advance));
            button("Save a copy",100,79,menu_selector(Manager::saveMacro));button("Export",260,79,menu_selector(Manager::exportMacro));
            button("Back",100,35,menu_selector(Manager::home));button("Diagnostics",260,35,menu_selector(Manager::diagnostics));
        }
    }
    void home(CCObject*) {page=Page::Home;refresh();}
    void library(CCObject*) {attempt([&]{scan();page=Page::Library;});}
    void manage(CCObject*) {page=Page::File;refresh();}
    void tools(CCObject*) {page=Page::Tools;refresh();}
    void advance(CCObject*) {auto& s=session;s.stepping=true;s.pendingSteps=1;s.protect(PlayLayer::get());refresh();}
    void diagnostics(CCObject*) {
        alert(fmt::format("Timing misses: {}\nPosition mismatches: {}\n{}",session.lateInputs,session.positionMismatches,session.error.empty()?"No reported errors":session.error));
    }
    template<class F> void attempt(F f) { try {f();refresh();} catch(std::exception const& e){alert(e.what());} }
    void record(CCObject*) {attempt([]{controlRecord();});}
    void play(CCObject*) {attempt([]{controlPlay();});}
    void stop(CCObject*) {attempt([]{controlStop();});}
    void saveMacro(CCObject*) { attempt([&]{save();scan();}); }
    void loadMacro(CCObject*) { attempt([&]{if(session.mode!=Mode::Idle)throw std::runtime_error("Stop before loading a different macro");if(files.empty()) throw std::runtime_error("No saved macros");load(files[selected]);page=Page::Home;}); }
    void speed(CCObject*) { auto& s=session;s.speed=s.speed==1.f?.5f:s.speed==.5f?.25f:1.f;if(s.speed!=1.f)s.protect(PlayLayer::get());refresh(); }
    void stepping(CCObject*) { auto& s=session;s.stepping=!s.stepping;s.pendingSteps=0;if(s.stepping)s.protect(PlayLayer::get());refresh(); }
    void edit(CCObject*) { if(session.mode!=Mode::Idle) {alert("Stop recording or playback before editing");return;} if(auto p=Editor::create()) p->show(); }
    std::filesystem::path selectedFile() {if(files.empty())throw std::runtime_error("No macro selected");return files[selected];}
    std::filesystem::path namedPath() {
        auto name=filename->getString();
        if(name.empty() || name.size()>80 || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-")!=std::string::npos)
            throw std::runtime_error("Use 1-80 letters, numbers, spaces, underscores or hyphens");
        auto path=directory()/(name+".shrub");if(std::filesystem::exists(path))throw std::runtime_error("That name already exists");return path;
    }
    void renameMacro(CCObject*) {attempt([&]{auto source=selectedFile();auto dest=namedPath();std::filesystem::rename(source,dest);scan();page=Page::Library;});}
    void duplicateMacro(CCObject*) {attempt([&]{auto source=selectedFile();auto dest=namedPath();std::filesystem::copy_file(source,dest);scan();page=Page::Library;});}
    void deleteMacro(CCObject*) {attempt([&]{
        auto source=selectedFile();auto trash=directory()/"Trash";std::filesystem::create_directories(trash);
        auto dest=trash/source.filename();if(std::filesystem::exists(dest))dest+=std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
        std::filesystem::rename(source,dest);scan();page=Page::Library;
    });}
    void search(CCObject*) {attempt([&]{scan();auto query=filename->getString();std::erase_if(files,[&](auto const&p){return p.stem().string().find(query)==std::string::npos;});});}
    void importMacro(CCObject*) {
        if(session.mode!=Mode::Idle){alert("Stop before importing");return;}
        async::spawn(file::pick(file::PickMode::OpenFile,file::FilePickOptions{
            .filters={{.description="MacroShrub / input-only GDR JSON",.files={"*.shrub","*.json"}}}
        }),[](file::PickResult result){
            if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
            try{
                if(session.mode!=Mode::Idle)throw std::runtime_error("Recording started while the picker was open; import cancelled");
                if(!session.replay.inputs.empty())save();
                auto path=std::filesystem::path(result.unwrap()->string());
                if(path.extension()==".json"){auto replay=importGdr(path);session.stop();session.replay=std::move(replay);}else load(path);
                save();alert("Macro imported. Reopen the manager to refresh the list.");
            }catch(std::exception const&e){alert(e.what());}
        });
    }
    void exportMacro(CCObject*) {attempt([&]{
        auto bytes=precision::encode(session.replay);
        async::spawn(file::pick(file::PickMode::SaveFile,file::FilePickOptions{
            .filters={{.description="MacroShrub replay",.files={"*.shrub"}}}
        }),[bytes=std::move(bytes)](file::PickResult result){
            if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
            try{
                auto path=std::filesystem::path(result.unwrap()->string());
                if(std::filesystem::exists(path))throw std::runtime_error("Export destination exists; choose a new filename");
                std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<char const*>(bytes.data()),std::streamsize(bytes.size()));
                out.close();if(!out)throw std::runtime_error("Export failed; check storage space");
            }catch(std::exception const&e){alert(e.what());}
        });
    });}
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
        if(p->init(360,250,"rounded.png"_spr)) {p->autorelease();p->setup();return p;}
        delete p;return nullptr;
    }
    void setup() {
        m_bgSprite->setColor({27,33,45});
        m_closeBtn->setScale(.55f);
        auto win=CCDirector::sharedDirector()->getWinSize();m_mainLayer->setScale(std::min({1.f,(win.width-20.f)/360.f,(win.height-20.f)/250.f}));
        content=CCNode::create();m_mainLayer->addChild(content);
        attempt([&]{scan();});
    }
};
}
class $modify(ShrubPause,PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto menu=CCMenu::create();menu->setPosition({0,0});
        auto background=NineSlice::create("rounded.png"_spr);background->setContentSize({80,28});background->setColor({42,52,68});
        auto label=CCLabelBMFont::create("Macros","bigFont.fnt");label->setScale(.35f);label->setPosition({40,14});background->addChild(label);
        auto item=CCMenuItemSpriteExtra::create(background,this,menu_selector(ShrubPause::open));
        item->setPosition({55,25});menu->addChild(item);addChild(menu);
    }
    void open(CCObject*) { if(auto popup=shrub::Manager::create()) popup->show(); }
};
class $modify(ShrubGame,GJBaseGameLayer) {
    void update(float dt) {
        auto& s=shrub::session;
        if(static_cast<GJBaseGameLayer*>(PlayLayer::get())==static_cast<GJBaseGameLayer*>(this) && (s.stepping || s.speed!=1.f)) {
            if(!s.protectedAttempt) s.protect(PlayLayer::get());
            if(s.stepping) {if(!s.pendingSteps)return;--s.pendingSteps;dt=1.f/240.f;}
            else dt*=s.speed;
        }
        GJBaseGameLayer::update(dt);
    }
    void handleButton(bool down,int button,bool player1) {
        auto& s=shrub::session;
        if(s.mode==shrub::Mode::Play && !s.injecting && static_cast<GJBaseGameLayer*>(PlayLayer::get())==static_cast<GJBaseGameLayer*>(this)) return;
        if(s.mode==shrub::Mode::Record && !s.injecting && static_cast<GJBaseGameLayer*>(PlayLayer::get())==static_cast<GJBaseGameLayer*>(this) && button>=1 && button<=3) {
            if(s.replay.inputs.size()<65536) {
                precision::Input input{m_gameState.m_currentProgress,uint8_t(!player1),uint8_t(button-1),down};
                s.replay.inputs.push_back(input);s.journalClean=false;
                if(s.journal && !s.journal->append(input))s.error="Recovery journal write failed; stop and save";
            }
            else {s.stop();s.error="Recording capacity reached; inputs preserved in the recovery journal";}
        }
        GJBaseGameLayer::handleButton(down,button,player1);
    }
    void processCommands(float dt,bool half,bool last) {
        GJBaseGameLayer::processCommands(dt,half,last);
        auto& s=shrub::session;
        if(s.mode==shrub::Mode::Idle || static_cast<GJBaseGameLayer*>(PlayLayer::get())!=static_cast<GJBaseGameLayer*>(this)) return;
        auto frame=m_gameState.m_currentProgress;
        if(frame<s.frame){s.stop();s.error="Simulation clock rewound without checkpoint restoration";return;}
        s.frame=frame;
        if(m_player1 && m_player2) {
            if(s.mode==shrub::Mode::Record && s.frame%60==0 && s.replay.probes.size()<8192 && (s.replay.probes.empty() || s.replay.probes.back().tick!=s.frame)) {
                auto a=m_player1->getPosition(),b=m_player2->getPosition();s.replay.probes.push_back({s.frame,a.x,a.y,b.x,b.y});
            }
            if(s.mode==shrub::Mode::Play)while(s.probeCursor<s.replay.probes.size() && s.replay.probes[s.probeCursor].tick<=s.frame) {
                auto const& sample=s.replay.probes[s.probeCursor++];auto a=m_player1->getPosition(),b=m_player2->getPosition();
                if(sample.tick!=s.frame || std::abs(a.x-sample.x1)>.5f || std::abs(a.y-sample.y1)>.5f || std::abs(b.x-sample.x2)>.5f || std::abs(b.y-sample.y2)>.5f)++s.positionMismatches;
            }
        }
        if(s.mode==shrub::Mode::Play) {
            if(!m_player1 || m_player1->m_isDead)return;
            s.injecting=true;
            while(s.cursor<s.replay.inputs.size() && s.replay.inputs[s.cursor].tick<=s.frame) {
                auto const& i=s.replay.inputs[s.cursor++];
                if(i.tick<s.frame)++s.lateInputs;
                GJBaseGameLayer::handleButton(i.down,i.button+1,i.player==0);
            }
            auto end=s.replay.endTick;
            if(!s.replay.inputs.empty())end=std::max(end,s.replay.inputs.back().tick);
            if(!s.endApplied && s.cursor==s.replay.inputs.size() && s.frame>end){
                s.endApplied=true;
                if(shrub::endBehavior!="Hold")for(int b=1;b<=3;++b){GJBaseGameLayer::handleButton(false,b,true);GJBaseGameLayer::handleButton(false,b,false);}
                if(shrub::endBehavior=="Pause"){s.stepping=true;s.pendingSteps=0;s.pausedAtEnd=true;}
            }
            s.injecting=false;
        }
    }
};
class $modify(ShrubPlay,PlayLayer) {
    bool shouldDrawDebugHitboxes() {return shrub::hitboxes || PlayLayer::shouldDrawDebugHitboxes();}
    bool init(GJGameLevel* level,bool noObjects) {
        shrub::session.restoreProgress();shrub::session.stop();shrub::session.protectedAttempt=false;shrub::session.progress.reset();
        if(!PlayLayer::init(level,noObjects))return false;
        return true;
    }
    void loadFromCheckpoint(CheckpointObject* checkpoint) {
        if(shrub::session.mode==shrub::Mode::Record)try{shrub::save();}catch(std::exception const&e){shrub::session.error=e.what();shrub::session.stop();}
        shrub::session.injecting=true;PlayLayer::loadFromCheckpoint(checkpoint);shrub::session.injecting=false;
        auto& s=shrub::session;if(s.mode==shrub::Mode::Idle)return;
        s.frame=m_gameState.m_currentProgress;
        auto it=std::lower_bound(s.replay.inputs.begin(),s.replay.inputs.end(),s.frame,[](auto const& i,uint64_t t){return i.tick<t;});
        s.cursor=static_cast<size_t>(it-s.replay.inputs.begin());
        auto sample=std::lower_bound(s.replay.probes.begin(),s.replay.probes.end(),s.frame,[](auto const&p,uint64_t tick){return p.tick<tick;});
        s.probeCursor=size_t(sample-s.replay.probes.begin());
        if(s.mode==shrub::Mode::Record)s.replay.probes.erase(sample,s.replay.probes.end());
        if(s.mode==shrub::Mode::Record){
            s.replay.inputs.erase(it,s.replay.inputs.end());
            try{shrub::startJournal();}catch(std::exception const&e){s.error=e.what();s.stop();return;}
        }
        // The game's checkpoint restores physics; reconstruct input holds separately.
        std::array<bool,6> held{};
        for(size_t n=0;n<s.cursor;++n){auto const&i=s.replay.inputs[n];held[i.player*3+i.button]=i.down;}
        s.injecting=true;
        for(int p=0;p<2;++p)for(int b=0;b<3;++b)handleButton(held[p*3+b],b+1,p==0);
        s.injecting=false;
        if(s.protectedAttempt)m_isTestMode=true;
    }
    void resetLevel() {
        auto& s=shrub::session;
        s.restoreProgress();
        bool carryProtection=s.protectedAttempt && m_isPracticeMode && getLastCheckpoint();
        if(s.protectedAttempt && !carryProtection) m_isTestMode=s.originalTest;
        if(!carryProtection){s.protectedAttempt=false;if(auto label=getChildByID("shrub-protected"))label->removeFromParent();}
        s.cursor=0;s.probeCursor=0;s.lateInputs=0;s.positionMismatches=0;s.endApplied=false;
        if(s.pausedAtEnd){s.pausedAtEnd=false;s.stepping=false;}
        if(s.mode==shrub::Mode::Record && !s.replay.inputs.empty() && !(m_isPracticeMode && getLastCheckpoint())) {
            try {shrub::save();s.replay.inputs.clear();}
            catch(std::exception const& e) {s.error=e.what();s.stop();}
        }
        if(Mod::get()->getSettingValue<bool>("safe-mode") ||
            ((s.mode!=shrub::Mode::Idle || shrub::hitboxes || s.stepping || s.speed!=1.f) && Mod::get()->getSettingValue<bool>("auto-safe-mode"))) s.protect(this);
        s.injecting=true;PlayLayer::resetLevel();s.injecting=false;s.frame=m_gameState.m_currentProgress;
        if(s.mode==shrub::Mode::Record && !(m_isPracticeMode && getLastCheckpoint()))
            try{shrub::startJournal();}catch(std::exception const&e){s.error=e.what();s.stop();}
        if(s.protectedAttempt) m_isTestMode=true;
    }
    void destroyPlayer(PlayerObject* player,GameObject* object) {
        auto& s=shrub::session;
        if(s.protectedAttempt)m_isTestMode=true;
        PlayLayer::destroyPlayer(player,object);s.restoreProgress();
    }
    void levelComplete() {
        auto& s=shrub::session;
        if(s.protectedAttempt) m_isTestMode=true;
        PlayLayer::levelComplete();s.restoreProgress();
        if(s.mode==shrub::Mode::Record) try {shrub::save();}catch(std::exception const& e){s.error=e.what();}
    }
    void onQuit() {
        auto& s=shrub::session;
        if(s.mode==shrub::Mode::Record) try {shrub::save();}catch(std::exception const& e){s.error=e.what();}
        s.restoreProgress();PlayLayer::onQuit();s.restoreProgress();s.stop();s.protectedAttempt=false;s.progress.reset();
    }
};
class $modify(ShrubLevel,GJGameLevel) {
    void encodeWithCoder(DS_Dictionary* dictionary) {
        auto& s=shrub::session;
        if(s.protectedAttempt && s.progress && s.progress->level.data()==this)s.restoreProgress();
        GJGameLevel::encodeWithCoder(dictionary);
    }
    void savePercentage(int percent,bool practice,int clicks,int attempts,bool valid) {
        if(shrub::session.protectedAttempt && PlayLayer::get() && PlayLayer::get()->m_level==this) return;
        GJGameLevel::savePercentage(percent,practice,clicks,attempts,valid);
    }
};

namespace shrub {
bool protectedGameplay() {return session.protectedAttempt && PlayLayer::get();}
}
class $modify(ShrubStats,GameStatsManager) {
    void completedLevel(GJGameLevel* level) {
        if(shrub::protectedGameplay() && PlayLayer::get()->m_level==level)return;
        GameStatsManager::completedLevel(level);
    }
    void incrementStat(char const* key,int amount) {
        if(shrub::protectedGameplay())return;
        GameStatsManager::incrementStat(key,amount);
    }
    void incrementChallenge(GJChallengeType type,int amount) {
        if(shrub::protectedGameplay())return;
        GameStatsManager::incrementChallenge(type,amount);
    }
    void storeUserCoin(char const* key) {
        if(shrub::protectedGameplay())return;
        GameStatsManager::storeUserCoin(key);
    }
};
$on_mod(Loaded) {
    try {
        std::vector<std::filesystem::path> pending;
        for(auto const& entry:std::filesystem::directory_iterator(shrub::directory()))
            if(entry.is_regular_file() && entry.path().extension()==".shrubjournal")pending.push_back(entry.path());
        for(auto const& path:pending) {
            try {
                auto result=precision::recoverJournal(path);shrub::session.replay=std::move(result.replay);
                shrub::save();std::filesystem::remove(path);
                log::info("Recovered MacroShrub recording; incomplete tail: {}",result.incompleteTail);
            }catch(std::exception const&e){log::warn("MacroShrub recovery: {}",e.what());}
        }
    }catch(std::exception const&e){log::warn("MacroShrub recovery directory: {}",e.what());}
    shrub::endBehavior=Mod::get()->getSettingValue<std::string>("end-behavior");
    listenForSettingChanges<std::string>("end-behavior",[](std::string const& value){shrub::endBehavior=value;});
    shrub::hitboxes=Mod::get()->getSettingValue<bool>("hitboxes");
    listenForSettingChanges<bool>("hitboxes",[](bool enabled){
        shrub::hitboxes=enabled;
        if(auto p=PlayLayer::get()){
            if(enabled && Mod::get()->getSettingValue<bool>("auto-safe-mode"))shrub::session.protect(p);
            p->updateDebugDrawSettings();
        }
    });
    listenForSettingChanges<bool>("safe-mode",[](bool enabled){if(enabled)shrub::session.protect(PlayLayer::get());});
    listenForSettingChanges<bool>("auto-safe-mode",[](bool enabled){
        auto& s=shrub::session;
        if(enabled && (s.mode!=shrub::Mode::Idle || s.stepping || s.speed!=1.f))s.protect(PlayLayer::get());
    });

}

#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_MACOS)
$on_mod(Loaded) {
    for(auto const* name:{"key-menu","key-record","key-play","key-stop","key-step"}) {
        listenForKeybindSettingPresses(name,[key=std::string(name)](Keybind const&,bool down,bool repeat,double){
            auto p=PlayLayer::get();if(!p || !down || repeat)return;
            try {
                if(key=="key-menu"){p->pauseGame(false);if(auto menu=shrub::Manager::create())menu->show();}
                else if(key=="key-record")shrub::controlRecord();
                else if(key=="key-play")shrub::controlPlay();
                else if(key=="key-stop")shrub::controlStop();
                else {auto& s=shrub::session;s.stepping=true;s.pendingSteps=1;s.protect(p);}
            }catch(std::exception const&e){shrub::alert(e.what());}
        });
    }
}
#endif
