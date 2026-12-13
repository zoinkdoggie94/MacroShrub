#pragma once
#include "core/trace.hpp"
#include <map>
namespace shrub {
struct LibraryEntry {
    std::filesystem::path path;
    std::string name,level,error;
    uint64_t levelID=0,hash=0,created=0,inputs=0,ticks=0;
    uint32_t tps=240;
    std::filesystem::file_time_type modified;
    uintmax_t bytes=0;
};
class Manager : public ActionPopup {
    enum class Page {Recorder,Library,Settings,Showcase,Capture};
    bool advanced=false;
    std::string lastVideoStatus;
    bool lastVideoReady=false;
    bool lastVideoActive=false;
    void pollCapture(float){if(page==Page::Capture && (lastVideoStatus!=capture.message() || lastVideoReady!=capture.ready() || lastVideoActive!=capture.active()))refresh();}
    Page page=Page::Recorder;
    std::vector<LibraryEntry> entries;
    inline static std::map<std::filesystem::path,LibraryEntry> metadata;
    size_t libraryLimit=60;
    std::vector<size_t> visible;
    std::filesystem::path selected,trashed;
    std::string query=Mod::get()->getSavedValue<std::string>("library-query",""),notice;
    bool favoritesOnly=Mod::get()->getSavedValue<bool>("library-favorites-only",false);
    static bool favorite(std::filesystem::path const& path){return Mod::get()->getSavedValue<bool>("macro-favorite:"+path.filename().string(),false);}
    static void setFavorite(std::filesystem::path const& path,bool value){Mod::get()->setSavedValue("macro-favorite:"+path.filename().string(),value);}
    bool currentLevel=Mod::get()->getSavedValue<bool>("library-level-filter",false),alphabetical=Mod::get()->getSavedValue<bool>("library-sort-name",false);
    CCNode* content=nullptr;
    ScrollLayer* list=nullptr;
    TextInput* searchBox=nullptr;
    float scroll=Mod::get()->getSavedValue<float>("library-scroll",0.f);
    void onClose(CCObject* sender) override {
        unschedule(schedule_selector(Manager::pollCapture));
        if(list)scroll=list->getScrollFromTop();
        if(searchBox)query=searchBox->getString();
        Mod::get()->setSavedValue("library-selection",selected.filename().string());
        Mod::get()->setSavedValue("library-query",query);
        Mod::get()->setSavedValue("library-scroll",scroll);
        Mod::get()->setSavedValue("library-favorites-only",favoritesOnly);
        Mod::get()->setSavedValue("library-level-filter",currentLevel);
        Mod::get()->setSavedValue("library-sort-name",alphabetical);
        Popup::onClose(sender);
    }
    static std::string date(uint64_t stamp) {
        if(!stamp)return "Date unavailable";
        auto t=static_cast<std::time_t>(stamp);auto tm=std::localtime(&t);char buffer[32]{};
        if(tm)std::strftime(buffer,sizeof(buffer),"%Y-%m-%d",tm);return buffer;
    }
    static std::string duration(uint64_t ticks,uint32_t tps) {
        auto sec=ticks/std::max(1u,tps);return fmt::format("{}:{:02}",sec/60,sec%60);
    }
    void label(std::string const& s,float x,float y,float scale=.55f,float width=380){textAt(content,s,x,y,scale,width);}
    void btn(std::string const& s,float x,float y,float width,std::function<void()> fn,bool active=false,bool enabled=true){action(m_buttonMenu,s,x,y,width,std::move(fn),active,enabled);}
    void scan() {
        entries.clear();std::map<std::filesystem::path,LibraryEntry> next;
        for(auto const& f:std::filesystem::directory_iterator(directory())){
            std::error_code ec;if(!f.is_regular_file(ec)||ec||f.path().extension()!=".shrub")continue;
            LibraryEntry e;e.path=f.path();e.name=f.path().stem().string();e.modified=f.last_write_time(ec);if(ec)continue;
            e.bytes=f.file_size(ec);if(ec)continue;
            auto cached=metadata.find(e.path);
            if(cached!=metadata.end()&&cached->second.modified==e.modified&&cached->second.bytes==e.bytes)e=cached->second;
            else try{auto r=precision::readMacro(e.path);e.level=r.levelName;e.levelID=r.level;e.hash=r.levelHash;e.created=r.createdUnix;e.inputs=r.inputs.size();e.ticks=precision::durationTicks(r);e.tps=r.ticksPerSecond;}
            catch(std::exception const& error){e.error=error.what();}
            next.emplace(e.path,e);entries.push_back(std::move(e));
        }
        metadata.swap(next);
        sort();
    }
    void sort(){std::stable_sort(entries.begin(),entries.end(),[&](auto const&a,auto const&b){
        if(!alphabetical && a.modified!=b.modified)return a.modified>b.modified;
        return precision::folded(a.name)<precision::folded(b.name);
    });}
    LibraryEntry chosen() {
        for(auto const& e:entries)if(e.path==selected)return e;
        throw std::runtime_error("Select a macro from the list first");
    }
    void preserveDraft(){if(session.dirty && !session.replay.inputs.empty())save();}
    void namedSave() {
        if(session.replay.inputs.empty())throw std::runtime_error("Record some inputs before saving");
        NameDialog::show("Save recording",session.name.empty()?defaultName():session.name,[self=Ref(this)](std::string name){
            if(session.mode==Mode::Play)throw std::runtime_error("Stop playback before saving");
            auto previousName=session.name,previousRecordingName=session.recordingName;
            session.name=name;if(session.mode==Mode::Record)session.recordingName=name;
            try{save(true);}catch(...){session.name=previousName;session.recordingName=previousRecordingName;throw;}self->notice="Saved: "+session.name;self->selected=session.savedPath;self->scan();self->refresh();
        });
    }
    void startRecording() {
        if(session.mode!=Mode::Idle)throw std::runtime_error("Stop the current recording or playback first");
        auto suggested=defaultName();
        NameDialog::show("Name your recording",suggested,[self=Ref(this)](std::string name){
            controlRecord(name);self->notice="Recording from the beginning. Resume the level.";self->refresh();
        });
    }
    void rename(bool duplicate) {
        auto e=chosen();
        if(!duplicate && session.mode!=Mode::Idle && session.savedPath==e.path)throw std::runtime_error("Stop before renaming the active recording");
        NameDialog::show(duplicate?"Duplicate macro":"Rename macro",duplicate?e.name.substr(0,70)+" copy":e.name,[self=Ref(this),e,duplicate](std::string name){
            if(!duplicate && name==e.name)return;
            if(precision::nameExists(directory(),name))throw std::runtime_error("That name already exists; choose another");
            auto dest=directory()/(name+".shrub");
            if(duplicate)std::filesystem::copy_file(e.path,dest);else {std::filesystem::rename(e.path,dest);if(favorite(e.path)){setFavorite(dest,true);setFavorite(e.path,false);}}
            if(!duplicate && session.savedPath==e.path){session.savedPath=dest;session.name=name;}
            self->selected=dest;self->notice=duplicate?"Copy saved":"Macro renamed";self->scan();self->refresh();
        });
    }
    void remove() {
        auto e=chosen();
        if(session.mode!=Mode::Idle && session.savedPath==e.path)throw std::runtime_error("Stop before removing the active recording");
        createQuickPopup("Move to Trash?","This recording can be restored from Trash.","Cancel","Move",[self=Ref(this),e](FLAlertLayer*,bool yes){
            if(!yes)return;
            try {
                auto trash=directory()/"Trash";std::filesystem::create_directories(trash);
                auto dest=precision::availablePath(trash,e.name);std::filesystem::rename(e.path,dest);self->trashed=dest;
                if(session.savedPath==e.path){session.savedPath.clear();if(!session.dirty){session.replay={};session.name.clear();}}
                setFavorite(e.path,false);self->notice="Moved to Trash. Restore it in Settings.";self->selected.clear();self->scan();self->refresh();
            }catch(std::exception const& ex){alert(ex.what());}
        });
    }
    void restoreTrash() {
        auto dir=directory()/"Trash";size_t count=0;
        if(std::filesystem::exists(dir))for(auto const&e:std::filesystem::directory_iterator(dir))if(e.is_regular_file() && e.path().extension()==".shrub"){
            auto dest=precision::availablePath(directory(),e.path().stem().string());std::filesystem::rename(e.path(),dest);++count;
        }
        notice=fmt::format("Restored {} recordings",count);scan();refresh();
    }
    void openSelected(bool playNow) {
        if(session.mode!=Mode::Idle)throw std::runtime_error("Stop recording or playback before loading another macro");
        auto e=chosen();rememberLibrary();load(e.path);notice="Loaded: "+session.name;
        page=Page::Recorder;
        if(playNow){try{controlPlay();notice="Playback ready. Resume the level.";}catch(...){refresh();throw;}}
        refresh();
    }
    void importMacro() {
        if(session.mode!=Mode::Idle)throw std::runtime_error("Stop recording or playback before importing");
        async::spawn(file::pick(file::PickMode::OpenFile,file::FilePickOptions{.filters={{.description="MacroShrub / input-only GDR JSON",.files={"*.shrub","*.json"}}}}),[self=Ref(this)](file::PickResult result){
            if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
            try {
                if(session.mode!=Mode::Idle)throw std::runtime_error("Import cancelled because recording or playback started");
                auto path=std::filesystem::path(result.unwrap()->string());auto r=path.extension()==".json"?importGdr(path):precision::readMacro(path);
                if(r.inputs.empty())throw std::runtime_error("This macro contains no inputs");
                auto name=precision::macroName(path.stem().string());
                self->preserveDraft();session.stop();session.replay=std::move(r);session.name=std::move(name);session.savedPath.clear();session.dirty=true;
                save();self->selected=session.savedPath;self->notice="Imported: "+session.name;self->scan();self->refresh();
            }catch(std::exception const&e){alert(e.what());}
        });
    }
    void exportReplay(precision::Replay replay) {
        async::spawn(file::pick(file::PickMode::SaveFile,file::FilePickOptions{.filters={{.description="MacroShrub replay",.files={"*.shrub"}}}}),[replay=std::move(replay)](file::PickResult result){
            if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
            try{auto path=std::filesystem::path(result.unwrap()->string());if(path.extension()!=".shrub")path+=".shrub";precision::writeMacro(path,replay);alert("Macro exported");}
            catch(std::exception const&e){alert(e.what());}
        });
    }
    void filterRows() {
        visible.clear();auto search=precision::folded(query);auto p=PlayLayer::get();
        uint64_t hash=p && p->m_level?precision::levelFingerprint(p->m_level->m_levelString):0;
        for(size_t i=0;i<entries.size();++i){auto const&e=entries[i];
            if(favoritesOnly && !favorite(e.path))continue;
            if(currentLevel && (!p || !p->m_level || (e.hash?e.hash!=hash:e.levelID!=static_cast<uint64_t>(p->m_level->m_levelID.value()))))continue;
            if(!search.empty() && precision::folded(e.name+" "+e.level).find(search)==std::string::npos)continue;
            visible.push_back(i);
        }
    }
    void rememberLibrary(){if(list)scroll=list->getScrollFromTop();if(searchBox)query=searchBox->getString();}
    void refresh() {
        if(!content)return;
        list=nullptr;searchBox=nullptr;content->removeAllChildren();clearActions();
        setTitle("MacroShrub","bigFont.fnt",.55f);
        btn("Recorder",53,234,78,[this]{rememberLibrary();page=Page::Recorder;notice.clear();refresh();},page==Page::Recorder);
        btn("Library",132,234,72,[this]{rememberLibrary();page=Page::Library;notice.clear();scan();refresh();},page==Page::Library);
        btn("Editor",207,234,70,[this]{if(session.mode!=Mode::Idle)throw std::runtime_error("Stop before editing");if(auto e=Editor::create([self=Ref(this)]{self->scan();self->refresh();}))e->show();});
        btn("Showcase",290,234,86,[this]{rememberLibrary();page=Page::Capture;notice.clear();refresh();},page==Page::Showcase||page==Page::Capture);
        btn("Settings",371,234,70,[this]{rememberLibrary();page=Page::Settings;notice.clear();refresh();},page==Page::Settings);
        if(page==Page::Recorder)recorder();else if(page==Page::Library)library();else if(page==Page::Showcase)showcase();else if(page==Page::Capture)videoPage();else settings();
        auto footer=!notice.empty()?notice:!session.error.empty()?session.error:session.protectedAttempt?"Safe mode: progress is not saved":"Record or play macros from the pause menu";
        textAt(content,footer,210,9,.43f,386,notice.empty()&&!session.error.empty()?ccColor3B{244,156,141}:ccColor3B{165,184,201});
    }
    void recorder() {
        auto panel=NineSlice::create("rounded.png"_spr);panel->setContentSize({392,64});panel->setColor({30,41,54});panel->setAnchorPoint({0,0});panel->setPosition({14,151});content->addChild(panel);
        label(session.name.empty()?"Ready to record":session.name,210,201,.86f,378);
        auto const&r=session.replay;
        label(fmt::format("{}  |  {}  |  {} inputs",r.levelName.empty()?"Open a level to record":r.levelName,duration(session.mode==Mode::Record?session.frame:precision::durationTicks(r),r.ticksPerSecond),r.inputs.size()),210,179,.48f);
        auto status=capture.active()?"VIDEO CAPTURE":session.mode==Mode::Record?"RECORDING":session.mode==Mode::Play?"PLAYBACK":session.dirty?"UNSAVED DRAFT":session.savedPath.empty()?"READY":"SAVED";
        textAt(content,fmt::format("{}  |  {}x{}",status,session.speed,session.stepping?"  |  Frozen":""),210,161,.48f,376,session.mode==Mode::Record?ccColor3B{244,156,141}:session.mode==Mode::Play?ccColor3B{110,217,225}:ccColor3B{176,192,210});
        bool idle=session.mode==Mode::Idle,has=!r.inputs.empty();
        if(idle && !session.stepping && session.speed==1.f){
            btn("Record new",112,128,184,[this]{startRecording();},true);
            btn("Play macro",308,128,184,[this]{controlPlay();notice="Playback ready. Resume the level.";refresh();},false,has);
        }else{
            btn(session.mode==Mode::Record?"Save & stop":session.mode==Mode::Play?"Stop playback":"Reset speed / stepping",210,128,380,[this]{controlStop();notice="Stopped. Your recording is preserved.";refresh();},true);
        }
        btn("Save as...",106,93,176,[this]{namedSave();},false,has && session.mode!=Mode::Play);
        btn("My macros",306,93,192,[this]{page=Page::Library;scan();refresh();});
        if(!advanced && !session.stepping && session.speed==1.f){
            btn("Advanced controls",108,61,180,[this]{advanced=true;refresh();});
            auto protectedNow=session.protectedAttempt;label(protectedNow?"Safe mode active":"Normal gameplay",305,61,.49f,180);
        }else{
        btn("Basic",43,61,58,[this]{advanced=false;refresh();});
        label("Speed",96,61,.42f,48);
        for(int i=0;i<3;++i){float v=i==0?.25f:i==1?.5f:1.f;
            btn(fmt::format("{}x",v),167+i*62,61,56,[this,v]{session.speed=v;if(v!=1.f)session.protect(PlayLayer::get());refresh();},session.speed==v);
        }
        btn(session.stepping?"Unfreeze":"Freeze",366,61,76,[this]{session.stepping=!session.stepping;session.pendingSteps=0;if(session.stepping)session.protect(PlayLayer::get());refresh();});
        }
        if(session.stepping)btn("Queue one frame",210,34,168,[this]{session.pendingSteps=1;notice="One frame queued. Resume the level to advance.";refresh();});
        else if(session.mode==Mode::Play)btn("Branch recording here",210,34,198,[this]{
            NameDialog::show("Name branched take",session.name.substr(0,65)+" branch",[self=Ref(this)](std::string name){controlBranch(name);self->notice="Branched take. Resume to record new inputs.";self->refresh();});
        },true,!capture.active()&&!session.endApplied);
        else if(!has)label("Tap Record new to create your first macro.",210,35,.47f);
        else label("Your original recording is always preserved.",210,35,.45f);
    }
    void library() {
        auto detailPanel=CCLayerColor::create({30,41,54,255},150,184);detailPanel->setPosition({256,19});content->addChild(detailPanel);
        searchBox=TextInput::create(CCSize{174,26},"Search name or level","chatFont.fnt");searchBox->setString(query);searchBox->setPosition({105,200});content->addChild(searchBox);
        btn("Find",221,200,52,[this]{query=searchBox->getString();scroll=0;refresh();});
        btn(currentLevel?"This level":"All levels",68,168,100,[this]{query=searchBox->getString();currentLevel=!currentLevel;scroll=0;refresh();},currentLevel);
        btn(alphabetical?"A-Z":"Newest",156,168,70,[this]{query=searchBox->getString();alphabetical=!alphabetical;sort();scroll=0;refresh();});
        btn(favoritesOnly?"Starred":"All",227,168,58,[this]{query=searchBox->getString();favoritesOnly=!favoritesOnly;scroll=0;refresh();},favoritesOnly);
        filterRows();
        list=ScrollLayer::create(CCSize{232,117});list->setPosition({16,36});content->addChild(list);
        auto shown=std::min(visible.size(),libraryLimit);bool more=shown<visible.size();
        auto height=std::max(117.f,float(shown+(more?1:0))*42);list->m_contentLayer->setContentSize({232,height});
        auto menu=CCMenu::create();menu->setPosition({0,0});list->m_contentLayer->addChild(menu);
        for(size_t n=0;n<shown;++n){auto e=entries[visible[n]];float y=height-21-42*n;
            action(menu,"",116,y,228,[this,path=e.path]{query=searchBox->getString();scroll=list->getScrollFromTop();selected=path;refresh();},selected==e.path,true,39);
            // Labels belong to the row, and therefore follow its press animation and clipping.
            auto item=static_cast<CCNode*>(menu->getChildren()->lastObject());
            textAt(item,(favorite(e.path)?"* ":"")+e.name,114,26.5f,.62f,214);
            auto info=e.error.empty()?fmt::format("{} / {} / {} inputs",e.level.empty()?"Unknown level":e.level,duration(e.ticks,e.tps),e.inputs):"Unreadable file - select for details";
            textAt(item,info,114,10.5f,.4f,214,{165,184,201});
        }
        if(more)action(menu,fmt::format("Show more ({} of {})",shown,visible.size()),116,height-21-42*shown,228,[this]{rememberLibrary();libraryLimit+=60;refresh();},false,true,39);
        list->scrollToTop();list->scrollToFromTop(scroll);
        if(visible.empty())textAt(list->m_contentLayer,query.empty() && !favoritesOnly && !currentLevel?"No recordings here yet":"No matching recordings",116,62,.5f,220);
        auto it=std::find_if(entries.begin(),entries.end(),[this](auto const&e){return e.path==selected;});
        bool has=it!=entries.end() && std::any_of(visible.begin(),visible.begin()+shown,[&](size_t n){return entries[n].path==selected;}),valid=has&&it->error.empty();
        bool idle=session.mode==Mode::Idle;
        btn(has && favorite(selected)?"Unstar":"Star",294,32,62,[this]{rememberLibrary();setFavorite(selected,!favorite(selected));refresh();},has && favorite(selected),has);
        label(has?it->name:"Select a recording",332,202,.58f,142);
        label(has?date(it->created):"Then load or play it",332,182,.42f,142);
        if(has && !valid)btn("File error",332,156,136,[this]{alert(chosen().error);});
        else btn("Play macro",332,156,136,[this]{openSelected(true);},true,valid&&idle);
        btn("Edit macro",332,125,136,[this]{openSelected(false);if(auto e=Editor::create([self=Ref(this)]{self->scan();self->refresh();}))e->show();},false,valid&&idle);
        btn("Rename",294,94,62,[this]{rename(false);},false,has);
        btn("Copy",368,94,66,[this]{rename(true);},false,valid);
        btn("Export",294,63,62,[this]{exportReplay(precision::readMacro(chosen().path));},false,valid);
        btn("Trash",368,63,66,[this]{remove();},false,has);
        btn("Import",368,32,66,[this]{importMacro();},false,idle);
    }
    void videoPage(){
        auto panel=CCLayerColor::create({29,39,52,255},392,111);panel->setPosition({14,102});content->addChild(panel);
        label("Gameplay video",210,201,.78f);
        label(capture.native?"MP4 | game audio | system capture":"AVI | 30 FPS | silent capture",210,178,.52f);
        auto videoStatus=capture.message();lastVideoStatus=videoStatus;lastVideoReady=capture.ready();lastVideoActive=capture.active();label(videoStatus.empty()?"Choose a macro and record a video.":videoStatus,210,151,.47f,380);
        btn(capture.saving()?"Saving video...":capture.active()?"Finish video":"Record video",210,116,220,[this]{
            if(capture.active()){capture.finish();refresh();return;}
            if(session.mode!=Mode::Idle)throw std::runtime_error("Stop current recording or playback first");
            auto folder=directory()/"Videos";std::filesystem::create_directories(folder);
            auto name=precision::macroName(session.name.empty()?"Gameplay":session.name);auto ext=capture.extension();auto path=folder/(name+ext);
            for(unsigned n=2;std::filesystem::exists(path)||std::filesystem::exists(path.string()+".partial")||std::filesystem::exists(path.string()+".capture.mov");++n)path=folder/(name.substr(0,64)+" ("+std::to_string(n)+")"+ext);
            controlPlay();try{capture.start(path);}catch(...){controlStop();throw;}notice=capture.native?"Allow recording, then close the menu and resume.":"Capture ready. Resume the level.";refresh();
        },true,!capture.saving()&&(capture.active()||(session.mode==Mode::Idle&&!session.replay.inputs.empty())));
        btn(showForecast?"Live preview: on":"Live preview: off",210,80,220, [this]{Mod::get()->setSettingValue<bool>("live-forecast",!showForecast);refresh();},showForecast);
        label("Motion forecast is approximate; no collision simulation.",210,56,.4f);
        btn("Recorded path",109,30,178,[this]{page=Page::Showcase;refresh();});
        btn("Export last video",311,30,178,[this]{
            auto source=capture.path;if(!capture.ready()||source.empty()||!std::filesystem::exists(source))throw std::runtime_error("No completed video in this session");
            async::spawn(file::pick(file::PickMode::SaveFile,file::FilePickOptions{.filters={{.description="Gameplay video",.files={"*"+capture.extension()}}}}),[source](file::PickResult result){
                if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
                try{auto dest=std::filesystem::path(result.unwrap()->string());if(dest.extension()!=source.extension())dest+=source.extension().string();if(std::filesystem::exists(dest))throw std::runtime_error("Choose a new filename");std::filesystem::copy_file(source,dest);alert("Video exported");}
                catch(std::exception const&e){alert(e.what());}
            });
        },false,capture.ready());
    }
    void showcase() {
        auto const& r=session.replay;
        label("Recorded trajectory",210,203,.7f);
        label("Position samples, not a live physics prediction",210,184,.44f);
        action(m_buttonMenu,"Video / live preview",306,28,180,[this]{page=Page::Capture;refresh();});
        if(r.probes.empty()){label("Record a take to collect position samples.",210,114,.55f);return;}
        auto bounds=precision::traceBounds(r);
        auto panel=CCLayerColor::create({17,24,35,255},360,100);panel->setPosition({30,65});content->addChild(panel);
        auto stride=std::max<size_t>(1,(r.probes.size()+599)/600);
        for(size_t n=0;n<r.probes.size();n+=stride){auto const&p=r.probes[n];
            for(int player=0;player<2;++player){auto point=precision::tracePoint(bounds,player?p.x2:p.x1,player?p.y2:p.y1,352,92);
                auto dot=CCLayerColor::create(player?ccColor4B{240,177,102,210}:ccColor4B{90,207,232,230},2,2);
                dot->setPosition({4+point.first,4+point.second});panel->addChild(dot);}
        }
        label(fmt::format("{} samples  |  Cyan P1  /  Amber P2",r.probes.size()),210,51,.43f);
        action(m_buttonMenu,"Export GIF",100,28,110,[this]{
            auto replay=session.replay;
            async::spawn(file::pick(file::PickMode::SaveFile,file::FilePickOptions{.filters={{.description="Animated trajectory GIF",.files={"*.gif"}}}}),[replay=std::move(replay)](file::PickResult result){
                if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
                try{auto path=std::filesystem::path(result.unwrap()->string());if(path.extension()!=".gif")path+=".gif";precision::writeTraceGif(path,replay);alert("Animated trajectory exported (not gameplay footage)");}
                catch(std::exception const&e){alert(e.what());}
            });
        },true);
    }
    void settings() {
        auto panel=CCLayerColor::create({29,39,52,255},394,178);panel->setPosition({13,20});content->addChild(panel);
        label("Recording and playback",210,202,.65f);
        btn("End: "+endBehavior,113,169,186,[this]{endBehavior=endBehavior=="Release"?"Hold":endBehavior=="Hold"?"Pause":"Release";Mod::get()->setSettingValue<std::string>("end-behavior",endBehavior);refresh();});
        btn(hitboxes?"Hitboxes: on":"Hitboxes: off",309,169,186,[this]{Mod::get()->setSettingValue<bool>("hitboxes",!hitboxes);refresh();},hitboxes);
        auto automatic=Mod::get()->getSettingValue<bool>("auto-safe-mode"),manual=Mod::get()->getSettingValue<bool>("safe-mode");
        btn(automatic?"Auto protection: on":"Auto protection: off",113,133,186,[this,automatic]{Mod::get()->setSettingValue<bool>("auto-safe-mode",!automatic);refresh();},automatic);
        btn(manual?"Always protect: on":"Always protect: off",309,133,186,[this,manual]{Mod::get()->setSettingValue<bool>("safe-mode",!manual);refresh();},manual);
        btn("Replay diagnostics",113,97,186,[]{alert(fmt::format("Timing misses: {}\nPosition mismatches: {}\n{}\n{}",session.lateInputs,session.positionMismatches,session.firstMismatch.empty()?"No divergence detected":session.firstMismatch,session.error.empty()?"No reported errors":session.error));});
        btn("Restore Trash",309,97,186,[this]{restoreTrash();});
        btn("Export current macro",113,61,186,[this]{exportReplay(session.replay);},false,!session.replay.inputs.empty());
        btn("Help",309,61,186,[]{alert("Recorder: record, play, or branch a take.\nLibrary: browse, rename, and export macros.\nEditor: edit and splice inputs.\nShowcase: capture actual gameplay or preview recorded paths.");});
        action(m_buttonMenu,stopOnDesync?"Stop on desync: on":"Stop on desync: off",113,33,186,[this]{Mod::get()->setSettingValue<bool>("stop-on-desync",!stopOnDesync);refresh();},stopOnDesync,true,22);
        action(m_buttonMenu,"Compatibility",309,33,186,[]{auto cbf=Loader::get()->getLoadedMod("syzzi.click_between_frames");alert(cbf?"Standalone CBF is loaded. Disable its input processing before recording or playback. Other timing-changing mods may also conflict.":"Standalone CBF is not loaded. MacroShrub uses fixed physics ticks; other timing-changing mods may conflict.");},false,true,22);
    }
public:
    static Manager* create(){auto p=new Manager;if(p->init(420,280,"rounded.png"_spr)){p->autorelease();p->fit(420,280);p->content=CCNode::create();p->m_mainLayer->addChild(p->content);auto remembered=std::filesystem::path(Mod::get()->getSavedValue<std::string>("library-selection","")).filename();p->selected=remembered.empty()?session.savedPath:directory()/remembered;try{p->refresh();}catch(std::exception const&e){p->notice=e.what();p->refresh();}p->schedule(schedule_selector(Manager::pollCapture),.25f);return p;}delete p;return nullptr;}
};
}
