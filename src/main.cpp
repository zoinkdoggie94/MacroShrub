#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/binding/FMODAudioEngine.hpp>
#include <Geode/fmod/fmod.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include "core/replay.hpp"
#include "core/journal.hpp"
#include "core/storage.hpp"
#include "core/edit.hpp"
#include "core/ui_policy.hpp"
#include "core/auto_search.hpp"
#include <Geode/ui/ScrollLayer.hpp>
#include <ctime>
#include <fstream>
#include <chrono>

using namespace geode::prelude;
#include "progress.hpp"
#include "capture.hpp"
#include "forecast.hpp"
namespace shrub {
enum class Mode { Idle, Record, Play, Auto };
struct Session {
    Mode mode=Mode::Idle;
    precision::Replay replay;
    size_t cursor=0,probeCursor=0;
    uint64_t lateInputs=0,positionMismatches=0,firstMismatchTick=0;
    bool hasMismatch=false,replayArmed=false;
    bool endApplied=false,pausedAtEnd=false;
    bool injecting=false, protectedAttempt=false, originalTest=false;
    uint64_t frame=0;
    bool stepping=false; unsigned pendingSteps=0; float speed=1.f;
    std::string error,firstMismatch;
    std::string name,recordingName;
    std::filesystem::path savedPath;
    bool dirty=false;
    std::unique_ptr<precision::Journal> journal;
    std::filesystem::path journalPath;
    bool journalClean=false;
    bool timingScoped=false,originalCBS=false,restoreCBF=false;
    PlayLayer* timingLayer=nullptr;
    void restoreTiming(){if(timingScoped&&timingLayer==PlayLayer::get()&&timingLayer)timingLayer->m_clickBetweenSteps=originalCBS;if(restoreCBF)if(auto cbf=Loader::get()->getLoadedMod("syzzi.click_between_frames"))cbf->setSettingValue<bool>("soft-toggle",false);timingScoped=restoreCBF=false;timingLayer=nullptr;}
    precision::AutoSearch search;
    bool autoResetPending=false,autoRestarting=false;
    std::chrono::steady_clock::time_point autoRetryAt{};
    std::chrono::steady_clock::time_point trialStarted{};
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
    void stop() {
        if(mode==Mode::Play||mode==Mode::Auto)if(auto p=PlayLayer::get()){
            injecting=true;for(int b=1;b<=3;++b){p->handleButton(false,b,true);p->handleButton(false,b,false);}injecting=false;
        }
        closeJournal();restoreTiming();search.stop();autoResetPending=false;autoRestarting=false;replayArmed=false;endApplied=false;pausedAtEnd=false;mode=Mode::Idle; cursor=0; stepping=false; pendingSteps=0; speed=1.f; }
};
Session session;
bool hitboxes=false,stopOnDesync=false,showForecast=false,managerOpen=false;
// Visual tools are explicit, current-level opt-ins; never leak into the next level.
void clearVisualTools(PlayLayer* p){
    if(showForecast||Mod::get()->getSettingValue<bool>("live-forecast"))Mod::get()->setSettingValue<bool>("live-forecast",false);
    if(hitboxes||Mod::get()->getSettingValue<bool>("hitboxes"))Mod::get()->setSettingValue<bool>("hitboxes",false);
    showForecast=false;hitboxes=false;
    if(p)forecast.update(p,false);else forecast.clear(); // The hitbox setting listener refreshes debug drawing when needed.
}
bool option(char const* key){return Mod::get()->getSettingValue<bool>(key);}
bool secretMode(){return Mod::get()->getSettingValue<bool>("secret-mode");}
bool safeRequested(bool assisted){return precision::wantsProtection(Mod::get()->getSettingValue<bool>("safe-mode"),Mod::get()->getSettingValue<bool>("auto-safe-mode"),assisted);}
void protectIfRequested(PlayLayer* p,bool assisted=true){if(safeRequested(assisted))session.protect(p);}
std::string safetyMode(){return Mod::get()->getSettingValue<bool>("safe-mode")?"On":Mod::get()->getSettingValue<bool>("auto-safe-mode")?"Auto":"Off";}
void setSafetyMode(std::string const& mode){Mod::get()->setSettingValue<bool>("auto-safe-mode",mode=="Auto");Mod::get()->setSettingValue<bool>("safe-mode",mode=="On");}
std::string endBehavior="Release";
void alert(std::string const& message) { FLAlertLayer::create("MacroShrub",message,"OK")->show(); }
// Never overwrite a saved macro. Each save receives a fresh unique filename.
std::filesystem::path directory() {
    auto path=std::filesystem::path(Mod::get()->getSaveDir().string())/"macros";
    std::filesystem::create_directories(path); return path;
}
void startJournal() {
    auto oldPath=session.journalPath;
    auto stamp=std::chrono::system_clock::now().time_since_epoch().count();
    auto path=directory()/(std::to_string(stamp)+".shrubjournal");
    while(std::filesystem::exists(path))path=directory()/(std::to_string(++stamp)+".shrubjournal");
    auto replacement=std::make_unique<precision::Journal>(path,session.replay);
    session.journal=std::move(replacement);
    if(!oldPath.empty()){std::error_code ec;std::filesystem::remove(oldPath,ec);}
    session.journalPath=path;session.journalClean=session.replay.inputs.empty();
}
std::string levelKey(precision::Replay const& replay){return "last-macro:"+std::to_string(replay.level)+":"+std::to_string(replay.levelHash);}
void rememberMacro(){if(!session.savedPath.empty()){auto file=session.savedPath.filename().string();Mod::get()->setSavedValue(levelKey(session.replay),file);Mod::get()->setSavedValue("used:"+file,int64_t(std::time(nullptr)));}}
std::string defaultName() {
    auto p=PlayLayer::get();auto name=p?std::string(p->m_level->m_levelName.c_str()):session.replay.levelName.empty()?"Recording":session.replay.levelName;
    for(auto& c:name)if(static_cast<unsigned char>(c)<32 || std::string_view("/\\:*?\"<>|").find(c)!=std::string_view::npos)c='-';
    name=name.substr(0,45);
    try{auto base=precision::macroName(name)+" - Take ";for(unsigned n=1;n<100000;++n)if(!precision::nameExists(directory(),base+std::to_string(n)))return base+std::to_string(n);return base+std::to_string(std::time(nullptr));}catch(...){return "Recording - Take";}
}
void save(bool copy=false) {
    if(session.mode==Mode::Record){session.dirty|=session.replay.endTick!=session.frame;session.replay.endTick=session.frame;}
    if(!copy && !session.dirty && !session.savedPath.empty() && std::filesystem::exists(session.savedPath))return;
    if(session.replay.inputs.empty()){session.journalClean=true;return;}
    auto path=precision::availablePath(directory(),session.mode==Mode::Record && !session.recordingName.empty()?session.recordingName:session.name.empty()?defaultName():session.name);
    precision::writeMacro(path,session.replay);
    session.name=path.stem().string();session.savedPath=path;session.dirty=false;session.journalClean=true;rememberMacro();
}
void load(std::filesystem::path const& path) {
    auto replay=precision::readMacro(path);
    if(session.dirty && !session.replay.inputs.empty())save();
    session.stop();session.replay=std::move(replay);session.name=path.stem().string();session.savedPath=path;session.dirty=false;
    session.error.clear();session.firstMismatch.clear();session.lateInputs=0;session.positionMismatches=0;session.hasMismatch=false;rememberMacro();
}
void prepareTiming(PlayLayer* p){
    if(!p)return;
    auto cbf=Loader::get()->getLoadedMod("syzzi.click_between_frames");
    bool cbfActive=cbf&&!cbf->getSettingValue<bool>("soft-toggle");
    bool cbsActive=p->m_clickBetweenSteps;
    if((cbfActive||cbsActive)&&!option("timing-compatibility"))throw std::runtime_error("Disable Click Between Steps / CBF or enable automatic compatibility in Preferences");
    if(!session.timingScoped){session.timingLayer=p;session.originalCBS=cbsActive;session.timingScoped=true;}
    if(cbfActive){cbf->setSettingValue<bool>("soft-toggle",true);session.restoreCBF=true;}
    p->m_clickBetweenSteps=false;
}
void controlRecord(std::string name="") {
        auto p=PlayLayer::get(); if(!p) throw std::runtime_error("Open a level first");
        if(session.mode==Mode::Record) {save();session.stop();return;}
        if(session.mode!=Mode::Idle)throw std::runtime_error("Stop playback or Auto Macro before recording");
        if(session.dirty && !session.replay.inputs.empty()) save();
        prepareTiming(p);
        session.replay={240,static_cast<uint64_t>(p->m_level->m_levelID.value()),{}};
        session.replay.levelHash=precision::levelFingerprint(p->m_level->m_levelString);
        session.replay.levelName=p->m_level->m_levelName.c_str();
        session.replay.createdUnix=std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        session.name=name.empty()?defaultName():precision::macroName(name);session.recordingName=session.name;session.savedPath.clear();session.dirty=true;
        session.error.clear();session.firstMismatch.clear();session.lateInputs=0;session.positionMismatches=0;session.hasMismatch=false;
        session.speed=1.f;session.stepping=false;session.pendingSteps=0;session.replay.inputs.reserve(4096);session.replay.probes.reserve(256); session.mode=Mode::Record;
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
        if(session.mode!=Mode::Idle)throw std::runtime_error("Stop recording or playback first");
        if(session.dirty)save();
        prepareTiming(p);
        session.closeJournal();session.error.clear();session.firstMismatch.clear();session.lateInputs=0;session.positionMismatches=0;
        session.speed=1.f;session.stepping=false;session.pendingSteps=0;session.mode=Mode::Play;session.replayArmed=true;session.hasMismatch=false; p->resetLevelFromStart(); protectIfRequested(p);
}
void controlBranch(std::string name) {
    auto p=PlayLayer::get();
    if(!p || session.mode!=Mode::Play)throw std::runtime_error("Pause an active playback at the point you want to branch");
    if(capture.active())throw std::runtime_error("Finish the video before branching");
    if(session.endApplied)throw std::runtime_error("Branch before the recorded inputs finish");
    if(session.lateInputs || session.positionMismatches)throw std::runtime_error("Cannot branch a desynchronized playback");
    auto tick=uint64_t(p->m_gameState.m_currentProgress);
    if(tick!=session.frame)throw std::runtime_error("Playback clock is not aligned");
    auto prefix=precision::branchPrefix(session.replay,session.cursor,tick);
    if(session.dirty && !session.replay.inputs.empty())save();
    protectIfRequested(p);
    session.replay=std::move(prefix);session.name=precision::macroName(name);session.recordingName=session.name;session.savedPath.clear();
    session.dirty=true;session.mode=Mode::Record;session.endApplied=false;session.pausedAtEnd=false;session.stepping=false;session.pendingSteps=0;session.speed=1.f;
    try{startJournal();}catch(...){session.stop();throw;}
}
void controlAuto(){
    auto p=PlayLayer::get();if(!p||!p->m_level)throw std::runtime_error("Open a level first");
    if(session.mode!=Mode::Idle||capture.active())throw std::runtime_error("Stop the current session first");
    if(p->m_level->isPlatformer()||p->m_isPracticeMode)throw std::runtime_error("Auto Macro currently supports normal classic levels only");
    if(session.dirty&&!session.replay.inputs.empty())save();
    prepareTiming(p);
    session.search.start(uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()));session.mode=Mode::Auto;session.error.clear();session.speed=1.f;session.stepping=false;session.replayArmed=false;
    session.autoRestarting=true;p->resetLevelFromStart();session.autoRestarting=false;
    if(session.mode==Mode::Auto&&session.search.attempts()==0&&session.search.active){session.search.next();session.trialStarted=std::chrono::steady_clock::now();}
    if(session.mode==Mode::Auto)session.protect(p);
}
void controlStop() {
        capture.finish();
        bool releaseInputs=session.stepping || session.speed!=1.f;
        if(session.mode==Mode::Record) save();
        session.stop();clearVisualTools(PlayLayer::get()); if(auto p=PlayLayer::get();p && releaseInputs) {
            session.injecting=true;
            for(int b=1;b<=3;++b) {p->handleButton(false,b,true);p->handleButton(false,b,false);}
            session.injecting=false;
        }
}
}
#include "widgets.hpp"
#include "editor.hpp"
#include "gdr.hpp"
#include "manager.hpp"
namespace shrub {
inline bool audioAdjusted=false;
inline float originalPitch=1.f;
void syncAudio(float speed){
    if(speed==1.f&&!audioAdjusted)return;
    auto engine=FMODAudioEngine::sharedEngine();if(!engine||!engine->m_system)return;
    FMOD::ChannelGroup* group=nullptr;if(engine->m_system->getMasterChannelGroup(&group)!=FMOD_OK||!group)return;
    if(speed==1.f){group->setPitch(originalPitch);audioAdjusted=false;return;}
    if(!audioAdjusted){if(group->getPitch(&originalPitch)!=FMOD_OK)return;audioAdjusted=true;}
    group->setPitch(originalPitch*speed);
}
void indicator(PlayLayer* p){
    if(!p)return;auto& s=session;auto node=typeinfo_cast<CCLabelBMFont*>(p->getChildByID("macroshrub-indicator"));
    if(!option("gameplay-indicator")||secretMode()||s.mode==Mode::Idle||capture.active()){if(node)node->removeFromParent();return;}
    if(!node){node=CCLabelBMFont::create(" ","chatFont.fnt");node->setID("macroshrub-indicator");node->setAnchorPoint({0,1});node->setScale(.5f);auto size=CCDirector::sharedDirector()->getWinSize();node->setPosition({8,size.height-8});p->addChild(node,100);}
    auto message=s.mode==Mode::Auto?fmt::format("Auto Macro  {} / {}  |  Best {}",s.search.attempts(),precision::AutoSearch::limit,s.search.furthest()):s.mode==Mode::Record?fmt::format("REC  {} inputs",s.replay.inputs.size()):fmt::format("PLAY  {}%",s.replay.inputs.empty()?0:std::min<size_t>(100,s.cursor*100/s.replay.inputs.size()));
    if(message!=node->getString())node->setString(message.c_str());node->setColor(s.mode==Mode::Record?ccColor3B{235,133,133}:ccColor3B{170,211,190});
}
class PauseAccess : public CCLayer {
    precision::TapSequence taps;
    bool tracking=false;
    CCPoint origin{};
    bool inRightQuarter(CCPoint p) const {
        auto size=CCDirector::sharedDirector()->getWinSize();
        return p.x>=size.width*.75f && p.x<=size.width && p.y>=0 && p.y<=size.height;
    }
    void sync(float) {
        if(auto p=getParent())if(auto menu=typeinfo_cast<CCMenu*>(p->getChildByID("macroshrub-pause-menu"))){
            menu->setVisible(!secretMode());menu->setEnabled(!secretMode());
            if(auto quick=menu->getChildByID("macroshrub-shortcuts"))quick->setVisible(option("mobile-shortcuts")&&!secretMode());
        }
    }
public:
    static PauseAccess* create(){
        auto p=new PauseAccess;
        if(!p->init()){delete p;return nullptr;}
        p->autorelease();p->setTouchEnabled(true);p->schedule(schedule_selector(PauseAccess::sync),.15f);return p;
    }
    void registerWithTouchDispatcher() override {
        CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this,-500,false);
    }
    bool ccTouchBegan(CCTouch* touch,CCEvent*) override {
        if(!secretMode() || managerOpen || !getParent() || !getParent()->isVisible()){taps.reset();return false;}
        if(tracking){taps.reset();return false;}
        origin=touch->getLocation();
        if(!inRightQuarter(origin)){taps.reset();return false;}
        tracking=true;return true;
    }
    void ccTouchEnded(CCTouch* touch,CCEvent*) override {
        if(!tracking)return;tracking=false;
        auto point=touch->getLocation();
        if(!secretMode() || managerOpen || !inRightQuarter(point) || std::abs(point.x-origin.x)>12 || std::abs(point.y-origin.y)>12){taps.reset();return;}
        auto now=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if(taps.tap(now)){if(auto popup=Manager::create())popup->show();}
    }
    void ccTouchCancelled(CCTouch*,CCEvent*) override {tracking=false;taps.reset();}
};
}
class $modify(ShrubPause,PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if(getChildByID("macroshrub-pause-menu"))return;
        auto menu=CCMenu::create();menu->setID("macroshrub-pause-menu");menu->setPosition({0,0});
        auto background=NineSlice::create("rounded.png"_spr);background->setContentSize({76,26});background->setColor({35,48,61});
        shrub::textAt(background,"Macros",38,13,.64f,68,{239,244,250});
        auto item=CCMenuItemSpriteExtra::create(background,this,menu_selector(ShrubPause::open));
        item->setPosition({55,25});menu->addChild(item);addChild(menu);
        auto quick=CCMenu::create();quick->setID("macroshrub-shortcuts");quick->setPosition({0,0});menu->addChild(quick);quick->setVisible(shrub::option("mobile-shortcuts")&&!shrub::secretMode());
        auto make=[&](char const* title,float x,SEL_MenuHandler callback){auto bg=NineSlice::create("rounded.png"_spr);bg->setContentSize({76,24});bg->setColor({40,43,49});shrub::textAt(bg,title,38,12,.55f,70);auto button=CCMenuItemSpriteExtra::create(bg,this,callback);button->setPosition({x,25});quick->addChild(button);};
        make("Rec / Stop",136,menu_selector(ShrubPause::quickRecord));make("Step",217,menu_selector(ShrubPause::quickStep));
        menu->setVisible(!shrub::secretMode());menu->setEnabled(!shrub::secretMode());
        if(auto gesture=shrub::PauseAccess::create()){gesture->setID("macroshrub-pause-access");addChild(gesture);}
    }
    void quickRecord(CCObject*){if(shrub::secretMode()||!shrub::option("mobile-shortcuts"))return;try{if(shrub::session.mode==shrub::Mode::Idle)shrub::controlRecord();else shrub::controlStop();}catch(std::exception const&e){shrub::alert(e.what());}}
    void quickStep(CCObject*){if(shrub::secretMode()||!shrub::option("mobile-shortcuts"))return;auto& s=shrub::session;if(s.mode==shrub::Mode::Auto)return;s.stepping=true;s.pendingSteps=1;shrub::protectIfRequested(PlayLayer::get());}
    void open(CCObject*) { if(!shrub::secretMode()&&!shrub::managerOpen)if(auto popup=shrub::Manager::create()) popup->show(); }
};
class $modify(ShrubGame,GJBaseGameLayer) {
    void update(float dt) {
        auto& s=shrub::session;
        if(static_cast<GJBaseGameLayer*>(PlayLayer::get())==this){
            shrub::syncAudio(s.stepping?1.f:s.speed);
            if(shrub::capture.starting())return;
            if(shrub::capture.failed()){if(s.mode==shrub::Mode::Play){s.error=shrub::capture.message();s.stop();}shrub::capture.acknowledgeFailure();}
        }
        if(static_cast<GJBaseGameLayer*>(PlayLayer::get())==static_cast<GJBaseGameLayer*>(this) && (s.stepping || s.speed!=1.f)) {
            if(!s.protectedAttempt) shrub::protectIfRequested(PlayLayer::get());
            if(s.stepping) {if(!s.pendingSteps)return;--s.pendingSteps;dt=1.f/240.f;}
            else dt*=s.speed;
        }
        GJBaseGameLayer::update(dt);
        if(auto p=PlayLayer::get();p && static_cast<GJBaseGameLayer*>(p)==this){
            if(precision::retryAutoAttempt(s.mode==shrub::Mode::Auto,s.autoResetPending,s.search.failed,std::chrono::steady_clock::now()>=s.autoRetryAt)){s.autoResetPending=false;s.autoRestarting=true;p->resetLevelFromStart();s.autoRestarting=false;return;}
            if(shrub::showForecast && !s.protectedAttempt)shrub::protectIfRequested(p);
            shrub::forecast.update(p,shrub::showForecast && !shrub::capture.active());
            static auto lastUpdate=std::chrono::steady_clock::time_point{};auto now=std::chrono::steady_clock::now();if(now-lastUpdate>std::chrono::milliseconds(200)){lastUpdate=now;shrub::indicator(p);}
            if(shrub::capture.active()){
                shrub::capture.update(p,uint64_t(p->m_gameState.m_currentProgress));
                if(s.mode!=shrub::Mode::Play)shrub::capture.finish();
            }
        }
    }
    void handleButton(bool down,int button,bool player1) {
        auto& s=shrub::session;
        if((s.mode==shrub::Mode::Auto || (s.mode==shrub::Mode::Play && shrub::option("ignore-inputs"))) && !s.injecting && static_cast<GJBaseGameLayer*>(PlayLayer::get())==static_cast<GJBaseGameLayer*>(this)) return;
        if(s.mode==shrub::Mode::Record && !s.injecting && static_cast<GJBaseGameLayer*>(PlayLayer::get())==static_cast<GJBaseGameLayer*>(this) && button>=1 && button<=3) {
            if(s.replay.inputs.size()<65536) {
                precision::Input input{m_gameState.m_currentProgress,uint8_t(!player1),uint8_t(button-1),down};
                s.replay.inputs.push_back(input);s.journalClean=false;s.dirty=true;
                if(s.journal && !s.journal->append(input))s.error="Recovery journal write failed; stop and save";
            }
            else {
                try{shrub::save();s.error="Recording capacity reached; recording saved";}
                catch(std::exception const& e){s.error=std::string("Recording capacity reached: ")+e.what();}
                s.stop();
            }
        }
        GJBaseGameLayer::handleButton(down,button,player1);
    }
    void processCommands(float dt,bool half,bool last) {
        GJBaseGameLayer::processCommands(dt,half,last);
        auto& s=shrub::session;
        if(s.mode==shrub::Mode::Idle || static_cast<GJBaseGameLayer*>(PlayLayer::get())!=static_cast<GJBaseGameLayer*>(this)) return;
        auto frame=m_gameState.m_currentProgress;
        if(s.mode==shrub::Mode::Auto){
            if(s.autoRestarting||s.injecting||s.search.failed||!m_player1||m_player1->m_isDead)return;
            if(frame>=precision::AutoSearch::maxTick || std::chrono::steady_clock::now()-s.trialStarted>std::chrono::minutes(4)){s.search.observeFailure(frame);s.autoResetPending=true;s.autoRetryAt=std::chrono::steady_clock::now();return;}
            s.frame=frame;s.injecting=true;s.search.advance(frame,[this](precision::Input const&i){GJBaseGameLayer::handleButton(i.down,i.button+1,i.player==0);});s.injecting=false;return;
        }
        if(frame<s.frame){s.stop();s.error="Simulation clock rewound without checkpoint restoration";return;}
        s.frame=frame;
        if(m_player1) {
            if(s.mode==shrub::Mode::Record && s.frame%60==0 && s.replay.probes.size()<8192 && (s.replay.probes.empty() || s.replay.probes.back().tick!=s.frame)) {
                auto a=m_player1->getPosition(),b=m_player2?m_player2->getPosition():a;
                if(std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(b.x)&&std::isfinite(b.y)){s.replay.probes.push_back({s.frame,a.x,a.y,b.x,b.y});s.dirty=true;}
            }
            if(s.mode==shrub::Mode::Play)while(s.probeCursor<s.replay.probes.size() && s.replay.probes[s.probeCursor].tick<=s.frame) {
                auto const& sample=s.replay.probes[s.probeCursor++];auto a=m_player1->getPosition(),b=m_player2?m_player2->getPosition():a;
                bool p1=std::abs(a.x-sample.x1)>.5f || std::abs(a.y-sample.y1)>.5f;
                bool p2=std::abs(b.x-sample.x2)>.5f || std::abs(b.y-sample.y2)>.5f;
                if(sample.tick!=s.frame || p1 || p2){
                    ++s.positionMismatches;
                    if(!s.hasMismatch){s.hasMismatch=true;s.firstMismatchTick=sample.tick;}
                    if(s.firstMismatch.empty())s.firstMismatch=fmt::format("First position mismatch at frame {} ({})",sample.tick,sample.tick!=s.frame?"sample skipped":p1&&p2?"P1 and P2":p1?"P1":"P2");
                }
            }
        }
        if(s.mode==shrub::Mode::Play) {
            if(shrub::stopOnDesync && s.positionMismatches){s.error=s.firstMismatch;s.stop();return;}
            if(!m_player1 || m_player1->m_isDead)return;
            s.injecting=true;
            while(s.cursor<s.replay.inputs.size() && s.replay.inputs[s.cursor].tick<=s.frame) {
                auto const& i=s.replay.inputs[s.cursor++];
                if(i.tick<s.frame){++s.lateInputs;if(!s.hasMismatch){s.hasMismatch=true;s.firstMismatchTick=i.tick;}if(s.firstMismatch.empty())s.firstMismatch=fmt::format("First late input: frame {} played at {} (P{})",i.tick,s.frame,int(i.player)+1);}
                GJBaseGameLayer::handleButton(i.down,i.button+1,i.player==0);
            }
            auto end=s.replay.endTick;
            if(!s.replay.inputs.empty())end=std::max(end,s.replay.inputs.back().tick);
            if(!s.endApplied && s.cursor==s.replay.inputs.size() && s.frame>end){
                s.endApplied=true;
                if(shrub::endBehavior!="Hold")for(int b=1;b<=3;++b){GJBaseGameLayer::handleButton(false,b,true);GJBaseGameLayer::handleButton(false,b,false);}
                if(shrub::endBehavior=="Pause"){s.stepping=true;s.pendingSteps=0;s.pausedAtEnd=true;}
                else if(shrub::endBehavior=="Release"){s.mode=shrub::Mode::Idle;if(!shrub::option("auto-replay")){s.replayArmed=false;s.restoreTiming();}}
            }
            s.injecting=false;
            if(shrub::stopOnDesync && s.lateInputs){s.error=s.firstMismatch;s.stop();}
        }
    }
};
class $modify(ShrubPlay,PlayLayer) {
    bool shouldDrawDebugHitboxes() {return shrub::hitboxes || PlayLayer::shouldDrawDebugHitboxes();}
    bool init(GJGameLevel* level,bool noObjects) {
        shrub::capture.finish();shrub::clearVisualTools(PlayLayer::get());shrub::syncAudio(1.f);
        if(shrub::session.mode==shrub::Mode::Record)try{shrub::save();}catch(std::exception const& e){shrub::session.error=e.what();}
        shrub::session.restoreProgress();shrub::session.stop();shrub::session.protectedAttempt=false;shrub::session.progress.reset();shrub::session.error.clear();
        if(!PlayLayer::init(level,noObjects))return false;
        if(shrub::option("remember-macro"))try{precision::Replay key;key.level=uint64_t(level->m_levelID.value());key.levelHash=precision::levelFingerprint(level->m_levelString);auto filename=std::filesystem::path(Mod::get()->getSavedValue<std::string>(shrub::levelKey(key),"")).filename();if(!filename.empty()&&std::filesystem::exists(shrub::directory()/filename))shrub::load(shrub::directory()/filename);}catch(std::exception const& e){shrub::session.error=e.what();}
        return true;
    }
    void loadFromCheckpoint(CheckpointObject* checkpoint) {
        auto& s=shrub::session;bool wasInjecting=s.injecting;s.injecting=true;PlayLayer::loadFromCheckpoint(checkpoint);s.injecting=wasInjecting;
        if(s.mode==shrub::Mode::Auto){
            // resetLevelFromStart can call this even during ordinary normal-mode resets.
            if(precision::cancelAutoForCheckpoint(m_isPracticeMode,checkpoint!=nullptr,s.autoRestarting)){s.stop();s.error="Auto Macro stopped: practice checkpoint loaded";}
            return;
        }
        if(s.mode==shrub::Mode::Idle)return;
        s.endApplied=false;s.pausedAtEnd=false;
        s.frame=m_gameState.m_currentProgress;
        auto it=std::lower_bound(s.replay.inputs.begin(),s.replay.inputs.end(),s.frame,[](auto const& i,uint64_t t){return i.tick<t;});
        s.cursor=static_cast<size_t>(it-s.replay.inputs.begin());
        auto sample=std::lower_bound(s.replay.probes.begin(),s.replay.probes.end(),s.frame,[](auto const&p,uint64_t tick){return p.tick<tick;});
        s.probeCursor=size_t(sample-s.replay.probes.begin());
        if(s.mode==shrub::Mode::Record)s.replay.probes.erase(sample,s.replay.probes.end());
        if(s.mode==shrub::Mode::Record){
            s.replay.inputs.erase(it,s.replay.inputs.end());s.dirty=true;s.replay.endTick=s.frame;s.endApplied=false;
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
        shrub::capture.finish();shrub::forecast.clear();
        auto& s=shrub::session;
        s.restoreProgress();
        bool carryProtection=s.protectedAttempt && m_isPracticeMode && getLastCheckpoint();
        if(s.protectedAttempt && !carryProtection) m_isTestMode=s.originalTest;
        if(!carryProtection){s.protectedAttempt=false;if(auto label=getChildByID("shrub-protected"))label->removeFromParent();}
        s.cursor=0;s.probeCursor=0;s.lateInputs=0;s.positionMismatches=0;s.firstMismatch.clear();s.hasMismatch=false;s.endApplied=false;
        if(s.mode==shrub::Mode::Idle&&s.replayArmed&&shrub::option("auto-replay"))s.mode=shrub::Mode::Play;
        if(s.mode==shrub::Mode::Auto){s.autoResetPending=false;if(m_isPracticeMode||!s.search.next()){s.stop();s.error="Auto Macro stopped: search limit reached or practice mode enabled";}else{s.trialStarted=std::chrono::steady_clock::now();}}
        if(s.pausedAtEnd){s.pausedAtEnd=false;s.stepping=false;}
        if(s.mode==shrub::Mode::Record && !(m_isPracticeMode && getLastCheckpoint())) {
            try {if(!shrub::option("smart-autosave"))shrub::save();s.replay.inputs.clear();s.replay.probes.clear();s.replay.endTick=0;s.savedPath.clear();s.dirty=true;}
            catch(std::exception const& e) {s.error=e.what();s.stop();}
        }
        if(s.mode==shrub::Mode::Auto)s.protect(this);else shrub::protectIfRequested(this,s.mode!=shrub::Mode::Idle || shrub::showForecast || shrub::hitboxes || s.stepping || s.speed!=1.f);
        bool wasRestarting=s.autoRestarting,wasInjecting=s.injecting;
        if(s.mode==shrub::Mode::Auto)s.autoRestarting=true;
        s.injecting=true;PlayLayer::resetLevel();s.injecting=wasInjecting;s.autoRestarting=wasRestarting;s.frame=m_gameState.m_currentProgress;if(s.timingScoped)m_clickBetweenSteps=false;
        if(s.mode==shrub::Mode::Record && !(m_isPracticeMode && getLastCheckpoint()))
            try{shrub::startJournal();}catch(std::exception const&e){s.error=e.what();s.stop();}
        if(s.protectedAttempt) m_isTestMode=true;
    }
    void destroyPlayer(PlayerObject* player,GameObject* object) {
        auto& s=shrub::session;
        auto attempt=s.search.attempts();auto deathFrame=uint64_t(m_gameState.m_currentProgress);
        if(s.protectedAttempt)m_isTestMode=true;
        PlayLayer::destroyPlayer(player,object);s.restoreProgress();
        if(s.mode==shrub::Mode::Auto&&!s.autoRestarting&&attempt==s.search.attempts()&&!s.search.failed&&((m_player1&&m_player1->m_isDead)||(m_player2&&m_player2->m_isDead))){
            s.search.observeFailure(deathFrame);s.autoResetPending=true;s.autoRetryAt=std::chrono::steady_clock::now()+std::chrono::milliseconds(900);
        }
    }
    void levelComplete() {
        shrub::capture.finish();
        auto& s=shrub::session;
        if(s.protectedAttempt) m_isTestMode=true;
        PlayLayer::levelComplete();s.restoreProgress();
        if(s.mode==shrub::Mode::Auto){try{precision::Replay result;result.level=uint64_t(m_level->m_levelID.value());result.levelHash=precision::levelFingerprint(m_level->m_levelString);result.levelName=m_level->m_levelName.c_str();result.endTick=uint64_t(m_gameState.m_currentProgress);result.inputs=s.search.solution(result.endTick);if(result.inputs.empty())throw std::runtime_error("Level completed with no inputs; no macro to save");s.stop();s.replay=std::move(result);s.name=shrub::defaultName()+" Auto";s.savedPath.clear();s.dirty=true;shrub::save();s.error="Auto Macro found a completion. Saved "+s.name;}catch(std::exception const&e){s.stop();s.error=e.what();}return;}
        if(s.mode==shrub::Mode::Record) try {shrub::save();s.stop();}catch(std::exception const& e){s.error=e.what();}
    }
    void onQuit() {
        shrub::capture.finish();shrub::clearVisualTools(this);shrub::syncAudio(1.f);
        auto& s=shrub::session;
        if(s.mode==shrub::Mode::Record) try {shrub::save();}catch(std::exception const& e){s.error=e.what();}
        s.restoreProgress();s.stop();PlayLayer::onQuit();s.restoreProgress();s.protectedAttempt=false;s.progress.reset();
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
                auto result=precision::recoverJournal(path);if(!result.replay.inputs.empty()){
                    auto dest=precision::availablePath(shrub::directory(),"Recovered recording");precision::writeMacro(dest,result.replay);auto count=Mod::get()->getSavedValue<int>("recovery-count",0);Mod::get()->setSavedValue("recovery-count",count+1);
                }
                std::filesystem::remove(path);
                log::info("Recovered MacroShrub recording; incomplete tail: {}",result.incompleteTail);
            }catch(std::exception const&e){log::warn("MacroShrub recovery: {}",e.what());}
        }
    }catch(std::exception const&e){log::warn("MacroShrub recovery directory: {}",e.what());}
    shrub::endBehavior=Mod::get()->getSettingValue<std::string>("end-behavior");
    listenForSettingChanges<std::string>("end-behavior",[](std::string const& value){shrub::endBehavior=value;});
    // Discard stale visual settings from older versions at startup.
    Mod::get()->setSettingValue<bool>("live-forecast",false);Mod::get()->setSettingValue<bool>("hitboxes",false);
    shrub::showForecast=false;
    listenForSettingChanges<bool>("live-forecast",[](bool enabled){shrub::showForecast=enabled;if(auto p=PlayLayer::get()){if(enabled)shrub::protectIfRequested(p);else shrub::forecast.update(p,false);}});
    shrub::stopOnDesync=Mod::get()->getSettingValue<bool>("stop-on-desync");
    listenForSettingChanges<bool>("stop-on-desync",[](bool enabled){shrub::stopOnDesync=enabled;});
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
        if(enabled && (s.mode!=shrub::Mode::Idle || shrub::hitboxes || shrub::showForecast || s.stepping || s.speed!=1.f))s.protect(PlayLayer::get());
    });

}

#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_MACOS)
$on_mod(Loaded) {
    for(auto const* name:{"key-menu","key-record","key-play","key-stop","key-step"}) {
        listenForKeybindSettingPresses(name,[key=std::string(name)](Keybind const&,bool down,bool repeat,double){
            auto p=PlayLayer::get();if(!p || !down || repeat)return;
            try {
                if(key=="key-menu"){if(shrub::secretMode())return;p->pauseGame(false);if(auto menu=shrub::Manager::create())menu->show();}
                else if(key=="key-record")shrub::controlRecord();
                else if(key=="key-play")shrub::controlPlay();
                else if(key=="key-stop")shrub::controlStop();
                else {auto& s=shrub::session;s.stepping=true;s.pendingSteps=1;shrub::protectIfRequested(p);}
            }catch(std::exception const&e){shrub::alert(e.what());}
        });
    }
}
#endif
