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
    enum class Page {Recorder,Library,Details,Manage,Tools,Settings,SettingsAdvanced,Preferences,Showcase,Capture,Auto};
    std::string lastVideoStatus;
    bool lastVideoReady=false;
    
    bool lastVideoActive=false;
    void pollCapture(float){if(page==Page::Capture && (lastVideoStatus!=capture.message() || lastVideoReady!=capture.ready() || lastVideoActive!=capture.active()))refresh();}
    Page page=Page::Recorder;
    std::vector<LibraryEntry> entries;
    inline static std::map<std::filesystem::path,LibraryEntry> metadata;
    size_t libraryPage=0;
    static constexpr size_t pageSize=3;
    std::vector<size_t> visible;
    std::filesystem::path selected,trashed;
    std::string query=Mod::get()->getSavedValue<std::string>("library-query",""),notice;
    bool favoritesOnly=Mod::get()->getSavedValue<bool>("library-favorites-only",false);
    static bool favorite(std::filesystem::path const& path){return Mod::get()->getSavedValue<bool>("macro-favorite:"+path.filename().string(),false);}
    static void setFavorite(std::filesystem::path const& path,bool value){Mod::get()->setSavedValue("macro-favorite:"+path.filename().string(),value);}
    bool currentLevel=Mod::get()->getSavedValue<bool>("library-level-filter",false),alphabetical=Mod::get()->getSavedValue<bool>("library-sort-name",false);
    CCNode* content=nullptr;
    TextInput* searchBox=nullptr;

    void onExit() override {managerOpen=false;Popup::onExit();}
    void onClose(CCObject* sender) override {
        unschedule(schedule_selector(Manager::pollCapture));
        managerOpen=false;
        if(searchBox)query=searchBox->getString();
        Mod::get()->setSavedValue("library-selection",selected.filename().string());
        Mod::get()->setSavedValue("library-query",query);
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
        if(!alphabetical){auto av=Mod::get()->getSavedValue<int64_t>("used:"+a.path.filename().string(),0),bv=Mod::get()->getSavedValue<int64_t>("used:"+b.path.filename().string(),0);if(av!=bv)return av>bv;if(a.modified!=b.modified)return a.modified>b.modified;}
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
            if(session.mode==Mode::Play||session.mode==Mode::Auto)throw std::runtime_error("Stop playback before saving");
            auto previousName=session.name,previousRecordingName=session.recordingName;
            session.name=name;if(session.mode==Mode::Record)session.recordingName=name;
            try{save(true);}catch(...){session.name=previousName;session.recordingName=previousRecordingName;throw;}self->notice="Saved: "+session.name;self->selected=session.savedPath;self->scan();self->refresh();
        });
    }
    void startRecording() {
        if(session.mode!=Mode::Idle)throw std::runtime_error("Stop the current recording or playback first");
        auto suggested=defaultName();
        if(option("quick-record")){controlRecord(suggested);notice="Close the menu and resume the level.";refresh();return;}
        NameDialog::show("Name your recording",suggested,[self=Ref(this)](std::string name){
            controlRecord(name);self->notice="Close this menu, then resume to record.";self->refresh();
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
            self->selected=dest;self->notice=duplicate?"Copy saved":"Macro renamed";self->scan();self->page=Page::Details;self->refresh();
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
                setFavorite(e.path,false);self->notice="Moved to Trash. Restore it in Settings.";self->selected.clear();self->scan();self->page=Page::Library;self->refresh();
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
        if(playNow){try{controlPlay();notice="Close this menu, then resume to play.";}catch(...){refresh();throw;}}
        refresh();
    }
    void importMacro() {
        if(session.mode!=Mode::Idle)throw std::runtime_error("Stop recording or playback before importing");
        async::spawn(file::pick(file::PickMode::OpenFile,file::FilePickOptions{.filters={{.description="MacroShrub / GDR / GDR2 / TTR3",.files={"*.shrub","*.json","*.gdr","*.gdr2","*.ttr3"}}}}),[self=Ref(this)](file::PickResult result){
            if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
            try {
                if(session.mode!=Mode::Idle)throw std::runtime_error("Import cancelled because recording or playback started");
                auto path=std::filesystem::path(result.unwrap()->string());auto r=importAny(path);
                if(r.inputs.empty())throw std::runtime_error("This macro contains no inputs");
                auto name=precision::macroName(path.stem().string());
                self->preserveDraft();session.stop();session.replay=std::move(r);session.name=std::move(name);session.savedPath.clear();session.dirty=true;
                save();self->selected=session.savedPath;self->notice="Imported: "+session.name;self->scan();self->page=Page::Details;self->refresh();
            }catch(std::exception const&e){alert(e.what());}
        });
    }
    void exportReplay(precision::Replay replay) {
#ifdef MACROSHRUB_NATIVE_CAPTURE
        auto folder=directory()/"Exports";std::filesystem::create_directories(folder);
        auto path=precision::availablePath(folder,session.name.empty()?"Macro":session.name);precision::writeMacro(path,replay);
        if(!shrub_native_export(path.string().c_str()))throw std::runtime_error("Could not open the iOS export picker");return;
#endif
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
    void rememberLibrary(){if(searchBox)query=searchBox->getString();}
    void openPage(Page next) {
        rememberLibrary();page=next;notice.clear();if(next==Page::Library)scan();refresh();
    }
    void panel(float x,float y,float w,float h,ccColor3B color={28,38,49}){
        auto bg=NineSlice::create("rounded.png"_spr);bg->setContentSize({w,h});bg->setColor(color);bg->setAnchorPoint({0,0});bg->setPosition({x,y});content->addChild(bg);
    }
    void hint(std::string const& text,float x,float y,float width=380){textAt(content,text,x,y,.46f,width,{153,174,192});}
    void section(std::string const& text,float x,float y){textAt(content,text,x,y,.65f,380,{235,242,250});}
    static std::string displayName(LibraryEntry const& e){
        if(!e.name.empty()&&std::all_of(e.name.begin(),e.name.end(),[](unsigned char c){return c>='0'&&c<='9';}))return (e.level.empty()?"Untitled macro":e.level)+" - "+e.name.substr(e.name.size()>4?e.name.size()-4:0);
        return e.name;
    }
    void refresh() {
        if(!content)return;
        searchBox=nullptr;content->removeAllChildren();clearActions();
        setTitle("","chatFont.fnt",.95f,19.f);
        if(page==Page::Recorder){
            leftText(content,"MacroShrub",24,254,.92f,250,{238,241,245});
        }else{
            std::string heading=page==Page::Library?"Macros":page==Page::Details?"Macro":page==Page::Manage?"Manage macro":page==Page::Tools?"Tools":page==Page::Capture?"Video":page==Page::Showcase?"Recorded path":page==Page::SettingsAdvanced?"Advanced settings":page==Page::Preferences?"Preferences":page==Page::Auto?"Auto Macro":"Settings";
            leftText(content,heading,24,254,.92f,230,{238,241,245});
            link("Back",365,254,70,[this]{openPage(page==Page::Preferences||page==Page::SettingsAdvanced?Page::Settings:page==Page::Auto?Page::Tools:Page::Recorder);});
        }
        auto line=CCLayerColor::create({48,52,62,255},372,1);line->setPosition({24,233});content->addChild(line);
        if(page==Page::Recorder)recorder();else if(page==Page::Library)library();else if(page==Page::Details)details();else if(page==Page::Manage)manage();else if(page==Page::Tools)toolPage();else if(page==Page::Showcase)showcase();else if(page==Page::Capture)videoPage();else if(page==Page::SettingsAdvanced)advancedSettings();else if(page==Page::Preferences)preferences();else if(page==Page::Auto)autoPage();else settings();
        auto footer=!notice.empty()?notice:!session.error.empty()?session.error:"";
        if(!footer.empty())textAt(content,footer,210,10,.44f,386,notice.empty()&&!session.error.empty()?ccColor3B{244,156,141}:ccColor3B{153,174,192});
    }
    void leftText(CCNode* parent,std::string const& s,float x,float y,float scale,float width,ccColor3B color){
        auto label=textAt(parent,s,x,y,scale,width,color);label->setAnchorPoint({0,.5f});
    }
    void link(std::string const& s,float x,float y,float w,std::function<void()> fn){
        auto item=action(m_buttonMenu,"",x,y,w,std::move(fn),false,true,24);
        auto bg=typeinfo_cast<NineSlice*>(item->getNormalImage());if(bg)bg->setColor({23,25,30});
        textAt(item,s,w/2,12,.59f,w-6,{159,169,184});
    }
    void recorder() {
        auto const& r=session.replay;
        bool idle=session.mode==Mode::Idle,has=!r.inputs.empty();
        bool modified=session.stepping||session.speed!=1.f;
        auto status=session.mode==Mode::Auto?"Searching":session.mode==Mode::Record?"Recording":session.mode==Mode::Play?"Playing":modified?"Assisted":"Ready";
        leftText(content,idle?"Selected macro":session.mode==Mode::Record?"Recording":session.mode==Mode::Auto?"Experimental search":"Now playing",24,214,.54f,220,{157,166,181});
        auto choose=action(m_buttonMenu,"",210,178,372,[this]{openPage(Page::Library);},false,idle,48);
        auto badge=NineSlice::create("rounded.png"_spr);badge->setContentSize({32,32});badge->setColor({49,53,60});badge->setPosition({25,24});choose->addChild(badge);
        auto doc=CCDrawNode::create();CCPoint verts[]={{10,6},{22,6},{22,20},{17,25},{10,25}};doc->drawPolygon(verts,5,{0,0,0,0},1,{.72f,.76f,.82f,1});doc->drawSegment({17,25},{17,20},.5f,{.72f,.76f,.82f,1});doc->drawSegment({17,20},{22,20},.5f,{.72f,.76f,.82f,1});badge->addChild(doc);
        leftText(choose,session.name.empty()?"Choose a macro":session.name,51,31,.78f,286,{238,241,245});
        leftText(choose,has?fmt::format("{}  /  {} inputs",duration(session.mode==Mode::Record?session.frame:precision::durationTicks(r),r.ticksPerSecond),r.inputs.size()):"Select a saved recording",51,16,.49f,280,{150,160,175});
        textAt(choose,">",350,24,.8f,20,{150,160,175});
        if(idle&&!modified){
            action(m_buttonMenu,"Record new",114,118,180,[this]{startRecording();},false,true,36);
            action(m_buttonMenu,"Play macro",306,118,180,[this]{controlPlay();notice="Close the menu and resume the level.";refresh();},true,has,36);
        }else action(m_buttonMenu,session.mode==Mode::Record?"Save & stop":session.mode==Mode::Auto?"Stop Auto Macro":session.mode==Mode::Play?"Stop playback":"Reset tools",210,118,372,[this]{controlStop();notice="Stopped";refresh();},true,true,36);
        leftText(content,"Safe Mode: "+safetyMode(),24,87,.53f,185,{156,166,181});
        textAt(content,status,340,87,.53f,112,session.protectedAttempt?ccColor3B{147,191,166}:ccColor3B{156,166,181});
        if(session.mode==Mode::Auto)hint(fmt::format("Attempt {} / {}  |  Best frame {}",session.search.attempts(),precision::AutoSearch::limit,session.search.furthest()),210,66);
        else if(session.mode==Mode::Play)hint(fmt::format("{} / {} inputs",session.cursor,r.inputs.size()),210,66);
        else if(session.mode==Mode::Record)hint("Resume the level to record. Pause to save.",210,66);
        else if(auto recovered=Mod::get()->getSavedValue<int>("recovery-count",0);recovered>0)link(fmt::format("{} recovered recording(s) - view macros",recovered),210,66,360,[this]{Mod::get()->setSavedValue("recovery-count",0);openPage(Page::Library);});
        auto line=CCLayerColor::create({48,52,62,255},372,1);line->setPosition({24,48});content->addChild(line);
        action(m_buttonMenu,"Edit",70,30,88,[this]{if(auto editor=Editor::create([self=Ref(this)]{self->scan();self->refresh();}))editor->show();},false,idle&&has,26);
        link("Video",163,30,88,[this]{openPage(Page::Capture);});
        link("Tools",256,30,88,[this]{openPage(Page::Tools);});
        link("Settings",349,30,88,[this]{openPage(Page::Settings);});
    }
    void library() {
        searchBox=TextInput::create(CCSize{276,26},"Search macros","chatFont.fnt");searchBox->setString(query);searchBox->setPosition({152,200});content->addChild(searchBox);
        btn("Search",353,200,100,[this]{rememberLibrary();libraryPage=0;refresh();});
        btn(currentLevel?"This level":"All levels",78,169,124,[this]{rememberLibrary();currentLevel=!currentLevel;libraryPage=0;refresh();},currentLevel);
        btn(alphabetical?"A-Z":"Recent",210,169,124,[this]{rememberLibrary();alphabetical=!alphabetical;sort();libraryPage=0;refresh();});
        btn(favoritesOnly?"Starred":"All macros",342,169,124,[this]{rememberLibrary();favoritesOnly=!favoritesOnly;libraryPage=0;refresh();},favoritesOnly);
        filterRows();auto bounds=precision::paginate(visible.size(),libraryPage,pageSize);libraryPage=bounds.index;
        auto pages=bounds.pages,begin=bounds.begin,end=bounds.end;
        for(size_t n=begin;n<end;++n){
            auto const&e=entries[visible[n]];float y=136.f-38.f*float(n-begin);
            auto item=action(m_buttonMenu,"",184,y,320,[this,path=e.path]{rememberLibrary();selected=path;if(session.mode==Mode::Idle&&chosen().error.empty())openSelected(false);else {page=Page::Details;notice.clear();refresh();}},false,true,34);
            action(m_buttonMenu,"...",370,y,50,[this,path=e.path]{rememberLibrary();selected=path;page=Page::Details;notice.clear();refresh();},false,true,34);
            auto title=(favorite(e.path)?"* ":"")+displayName(e);
            leftText(item,title,12,23,.68f,296,{239,244,250});
            leftText(item,e.error.empty()?fmt::format("{}  /  {}  /  {} inputs",e.level.empty()?"Unknown level":e.level,duration(e.ticks,e.tps),e.inputs):"Unreadable macro",12,9,.43f,296,{153,174,192});
        }
        if(visible.empty())hint(query.empty()&&!currentLevel&&!favoritesOnly?"No saved macros. Record one or import a file.":"No matching macros.",210,98);
        action(m_buttonMenu,"<",36,25,42,[this]{rememberLibrary();if(libraryPage)--libraryPage;refresh();},false,libraryPage>0,22);
        action(m_buttonMenu,">",90,25,42,[this]{rememberLibrary();++libraryPage;refresh();},false,libraryPage+1<pages,22);
        hint(fmt::format("{} / {}   |   {} macros",libraryPage+1,pages,visible.size()),210,25,180);
        action(m_buttonMenu,"Import",357,25,96,[this]{importMacro();},false,session.mode==Mode::Idle,22);
    }
    void hintRow(CCNode* item,std::string const& text,float x,float y,float width){textAt(item,text,x,y,.43f,width,{153,174,192});}
    void details(){
        auto e=chosen();bool valid=e.error.empty(),idle=session.mode==Mode::Idle;
        panel(14,151,392,64);
        section(displayName(e),210,198);
        hint(valid?fmt::format("{}  /  {}  /  {} inputs",e.level.empty()?"Unknown level":e.level,duration(e.ticks,e.tps),e.inputs):e.error,210,178);
        hint(date(e.created),210,162);
        action(m_buttonMenu,"Play macro",210,124,384,[this]{openSelected(true);},true,valid&&idle,34);
        btn("Load",112,85,188,[this]{openSelected(false);},false,valid&&idle);
        btn("Edit",308,85,188,[this]{openSelected(false);if(auto editor=Editor::create([self=Ref(this)]{self->scan();self->refresh();}))editor->show();},false,valid&&idle);
        btn("Back to macros",112,47,188,[this]{openPage(Page::Library);});
        btn("Manage file",308,47,188,[this]{openPage(Page::Manage);});
    }
    void manage(){
        auto e=chosen();bool valid=e.error.empty();
        section(displayName(e),210,203);hint("Manage this saved macro.",210,183);
        btn("Rename",112,151,188,[this]{rename(false);});
        btn("Duplicate",308,151,188,[this]{rename(true);},false,valid);
        btn("Export",112,113,188,[this]{
#ifdef MACROSHRUB_NATIVE_CAPTURE
            auto path=chosen().path;if(!shrub_native_export(path.string().c_str()))throw std::runtime_error("Could not open iOS export picker");
#else
            exportReplay(precision::readMacro(chosen().path));
#endif
        },false,valid);
        btn(favorite(e.path)?"Remove star":"Star macro",308,113,188,[this]{setFavorite(selected,!favorite(selected));refresh();},favorite(e.path));
        btn("Move to Trash",112,75,188,[this]{remove();});
        btn("Back",308,75,188,[this]{openPage(Page::Details);});
    }
    void toolPage(){
        section("Playback tools",210,203);
        for(int i=0;i<3;++i){float v=i==0?.25f:i==1?.5f:1.f;
            btn(fmt::format("{}x",v),77+i*133,172,122,[this,v]{session.speed=v;if(v!=1.f)protectIfRequested(PlayLayer::get());refresh();},session.speed==v);
        }
        btn(session.stepping?"Unfreeze":"Freeze",112,138,188,[this]{session.stepping=!session.stepping;session.pendingSteps=0;if(session.stepping)protectIfRequested(PlayLayer::get());refresh();},session.stepping);
        btn("Step one frame",308,138,188,[this]{session.pendingSteps=1;notice="Resume to advance one frame.";refresh();},false,session.stepping);
        btn("Quick retry",112,100,188,[this]{auto p=PlayLayer::get();if(!p)throw std::runtime_error("Open a level first");p->resetLevelFromStart();notice="Restarted";refresh();},false,session.mode!=Mode::Auto);
        btn("Branch playback",308,100,188,[this]{NameDialog::show("Name branched take",session.name.substr(0,65)+" branch",[self=Ref(this)](std::string name){controlBranch(name);self->notice="Resume to record new inputs.";self->refresh();});},false,session.mode==Mode::Play&&!capture.active()&&!session.endApplied);
        btn("Auto Macro (experimental)",112,62,188,[this]{openPage(Page::Auto);});
        btn("Recorded path",308,62,188,[this]{openPage(Page::Showcase);});
        hint("Tools are optional. Auto Macro runs protected test attempts.",210,30);
    }
    void autoPage(){
        section("Auto Macro",210,203);
        hint("Experimental: search for a successful input sequence.",210,180);
        hint("Classic levels only. Always protected. Not guaranteed.",210,160);
        if(session.mode==Mode::Auto){
            label(fmt::format("Attempt {} / {}",session.search.attempts(),precision::AutoSearch::limit),210,127,.7f);
            hint(fmt::format("Furthest frame: {}",session.search.furthest()),210,106);
            action(m_buttonMenu,"Stop search",210,72,250,[this]{controlStop();notice="Search stopped";refresh();},true,true,34);
        }else{
            hint("Tries up to 100 attempts and keeps the best prefix.",210,127);
            action(m_buttonMenu,"Start Auto Macro",210,88,250,[this]{controlAuto();notice="Close the menu and resume to search.";refresh();},true,session.mode==Mode::Idle,34);
        }
        btn("Back to tools",210,32,178,[this]{openPage(Page::Tools);});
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
#ifdef MACROSHRUB_NATIVE_CAPTURE
            if(!shrub_native_export(source.string().c_str()))throw std::runtime_error("Could not open iOS video export");return;
#endif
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
#ifdef MACROSHRUB_NATIVE_CAPTURE
            auto folder=directory()/"Exports";std::filesystem::create_directories(folder);auto path=folder/"Recorded path.gif";for(unsigned i=2;std::filesystem::exists(path);++i)path=folder/("Recorded path ("+std::to_string(i)+").gif");
            precision::writeTraceGif(path,replay);if(!shrub_native_export(path.string().c_str()))throw std::runtime_error("Could not open iOS GIF export");return;
#endif
            async::spawn(file::pick(file::PickMode::SaveFile,file::FilePickOptions{.filters={{.description="Animated trajectory GIF",.files={"*.gif"}}}}),[replay=std::move(replay)](file::PickResult result){
                if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
                try{auto path=std::filesystem::path(result.unwrap()->string());if(path.extension()!=".gif")path+=".gif";precision::writeTraceGif(path,replay);alert("Animated trajectory exported (not gameplay footage)");}
                catch(std::exception const&e){alert(e.what());}
            });
        },true);
    }
    void settings() {
        section("Safe Mode",210,203);
        auto mode=safetyMode();
        btn("Auto",77,173,122,[this]{setSafetyMode("Auto");refresh();},mode=="Auto");
        btn("On",210,173,122,[this]{setSafetyMode("On");refresh();},mode=="On");
        btn("Off",343,173,122,[this]{
            createQuickPopup("Turn off Safe Mode?","Applies after a full level restart. Assisted runs may save progress. Use Auto to prevent this.","Cancel","Turn off",[self=Ref(this)](FLAlertLayer*,bool yes){if(yes){setSafetyMode("Off");self->refresh();}});
        },mode=="Off");
        hint(mode=="Auto"?"Protects assisted attempts automatically.":mode=="On"?"Protects every attempt.":"MacroShrub protection disabled for new attempts.",210,148);
        hint(session.protectedAttempt?"This attempt stays protected until a full restart.":"No active MacroShrub protection.",210,132);
        btn(secretMode()?"Secret Mode: On":"Secret Mode: Off",210,100,384,[this]{Mod::get()->setSettingValue<bool>("secret-mode",!secretMode());refresh();},secretMode());
        hint("When enabled, tap the right quarter of the pause screen 5 times.",210,78);
        btn("Preferences",80,45,122,[this]{openPage(Page::Preferences);});
        btn("Restore Trash",210,45,122,[this]{restoreTrash();});
        btn("Advanced",340,45,122,[this]{openPage(Page::SettingsAdvanced);});
    }
    void preferences(){
        section("Everyday preferences",210,203);
        auto pref=[this](char const* key,std::string title,float x,float y){auto value=option(key);btn(title+(value?": On":": Off"),x,y,188,[this,key,value]{Mod::get()->setSettingValue<bool>(key,!value);refresh();},value);};
        pref("quick-record","Quick record",112,166);
        pref("ignore-inputs","Ignore manual inputs",308,166);
        pref("auto-replay","Auto replay",112,130);
        pref("remember-macro","Remember macro",308,130);
        pref("smart-autosave","Smart autosave",112,94);
        pref("gameplay-indicator","Gameplay indicator",308,94);
        pref("timing-compatibility","Timing compatibility",112,58);
        pref("mobile-shortcuts","Pause shortcuts",308,58);
    }
    void advancedSettings(){
        section("Advanced settings",210,203);
        btn("End: "+endBehavior,112,169,188,[this]{endBehavior=endBehavior=="Release"?"Hold":endBehavior=="Hold"?"Pause":"Release";Mod::get()->setSettingValue<std::string>("end-behavior",endBehavior);refresh();});
        btn(hitboxes?"Hitboxes: on":"Hitboxes: off",308,169,188,[this]{Mod::get()->setSettingValue<bool>("hitboxes",!hitboxes);refresh();},hitboxes);
        btn(stopOnDesync?"Stop on desync: on":"Stop on desync: off",112,132,188,[this]{Mod::get()->setSettingValue<bool>("stop-on-desync",!stopOnDesync);refresh();},stopOnDesync);
        btn("Replay diagnostics",308,132,188,[this]{auto message=fmt::format("Timing misses: {}\\nPosition mismatches: {}\\n{}\\n{}",session.lateInputs,session.positionMismatches,session.firstMismatch.empty()?"No divergence detected":session.firstMismatch,session.error.empty()?"No reported errors":session.error);if(session.hasMismatch&&session.mode==Mode::Idle&&!session.replay.inputs.empty()){createQuickPopup("Replay diagnostics",message,"Close","Inspect input",[self=Ref(this)](FLAlertLayer*,bool yes){if(yes)if(auto editor=Editor::create([self]{self->refresh();},session.firstMismatchTick))editor->show();});}else alert(message);});
        btn("Compatibility",112,95,188,[]{auto cbf=Loader::get()->getLoadedMod("syzzi.click_between_frames");alert(std::string(cbf?"Standalone CBF is installed. ":"Standalone CBF is not installed. ")+"Timing compatibility temporarily disables CBS and CBF for whole-frame sessions. Native substep replay is not supported. Other timing mods may conflict.");});
        btn("Export current macro",308,95,188,[this]{exportReplay(session.replay);},false,!session.replay.inputs.empty());
        btn("Back",210,52,188,[this]{openPage(Page::Settings);});
    }
public:
    static Manager* create(){if(managerOpen)return nullptr;auto p=new Manager;if(p->init(420,280,"rounded.png"_spr)){p->autorelease();p->fit(420,280);p->content=CCNode::create();p->m_mainLayer->addChild(p->content);auto remembered=std::filesystem::path(Mod::get()->getSavedValue<std::string>("library-selection","")).filename();p->selected=remembered.empty()?session.savedPath:directory()/remembered;try{p->refresh();}catch(std::exception const&e){p->notice=e.what();p->refresh();}p->schedule(schedule_selector(Manager::pollCapture),.25f);managerOpen=true;return p;}delete p;return nullptr;}
};
}
