#pragma once
#include <charconv>
#include "core/edit.hpp"
namespace shrub {
class TimelineTouch : public CCLayer {
    std::function<bool(CCPoint)> begin;
    std::function<void(CCPoint,bool)> finish;
    CCNode* ghost=nullptr;
    CCPoint start{};
    bool tracking=false;
public:
    static TimelineTouch* create(std::function<bool(CCPoint)> b,std::function<void(CCPoint,bool)> e) {
        auto p=new TimelineTouch;
        if(!p->init()){delete p;return nullptr;}
        p->begin=std::move(b);p->finish=std::move(e);p->autorelease();p->setTouchEnabled(true);return p;
    }
    void registerWithTouchDispatcher() override {
        CCDirector::sharedDirector()->getTouchDispatcher()->addTargetedDelegate(this,-128,true);
    }
    bool ccTouchBegan(CCTouch* touch,CCEvent*) override {
        if(tracking)return false;
        auto p=convertToNodeSpace(touch->getLocation());
        if(p.x<66 || p.x>398 || p.y<149 || p.y>225 || !begin(p))return false;
        tracking=true;start=p;ghost=CCLayerColor::create({245,220,146,190},2,13);ghost->setPosition({p.x,p.y-6});addChild(ghost);return true;
    }
    void ccTouchMoved(CCTouch* touch,CCEvent*) override {
        if(!tracking || !ghost)return;auto p=convertToNodeSpace(touch->getLocation());ghost->setPositionX(std::clamp(p.x,66.f,398.f));
    }
    void ccTouchEnded(CCTouch* touch,CCEvent*) override {
        if(!tracking)return;auto keep=Ref(this);auto p=convertToNodeSpace(touch->getLocation());tracking=false;
        if(ghost){ghost->removeFromParent();ghost=nullptr;}auto callback=finish;callback(p,std::abs(p.x-start.x)>3);
    }
    void ccTouchCancelled(CCTouch*,CCEvent*) override {
        tracking=false;if(ghost){ghost->removeFromParent();ghost=nullptr;}
    }
};
class Editor : public ActionPopup {
    precision::History history{session.replay};
    precision::Replay original=session.replay;
    std::vector<precision::Input> clipboard;
    size_t selected=0,rangeLast=0,dragIndex=0;
    bool dragMode=false,advanced=false;
    uint64_t windowStart=0,windowSize=uint64_t(std::clamp(Mod::get()->getSavedValue<int>("editor-zoom",240),8,1048576));
    uint8_t player=0,button=0;bool down=true,rangeMode=false;
    TextInput *frame=nullptr,*range=nullptr,*shift=nullptr;
    CCNode* content=nullptr;
    std::string message;
    std::function<void()> onSaved;
    static uint64_t number(TextInput* input){
        auto text=input->getString();uint64_t n=0;auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),n);
        if(ec!=std::errc{} || end!=text.data()+text.size())throw std::runtime_error("Enter a whole non-negative number");return n;
    }
    void btn(std::string const& s,float x,float y,float w,std::function<void()> fn,bool active=false,bool enabled=true){action(m_buttonMenu,s,x,y,w,std::move(fn),active,enabled);}
    TextInput* field(float x,float y,float width,std::string const& hint,std::string const& initial){
        auto f=TextInput::create(CCSize{width,25},hint,"chatFont.fnt");f->setCommonFilter(CommonFilter::Uint);f->setNumericMode(true);f->setString(initial);f->setPosition({x,y});content->addChild(f);return f;
    }
    void select(size_t index){
        if(index>=history.value().inputs.size())return;
        if(rangeMode){rangeLast=index;}else selected=rangeLast=index;
        auto const&i=history.value().inputs[selected];player=i.player;button=i.button;down=i.down;
        if(i.tick<windowStart || i.tick-windowStart>windowSize)windowStart=i.tick>windowSize/2?i.tick-windowSize/2:0;
        refresh(i.tick);
    }
    std::pair<size_t,size_t> bounds(){auto last=number(range);if(!last)throw std::runtime_error("Input numbers start at 1");rangeLast=size_t(last-1);precision::checkRange(history.value(),std::min(selected,rangeLast),std::max(selected,rangeLast));return std::minmax(selected,rangeLast);}
    void commit(precision::Replay r,uint64_t at){history.commit(std::move(r));message="Draft changed - save a copy when ready";refresh(at);}
    void saveCopy(){
        auto value=history.value();if(value.inputs.empty())throw std::runtime_error("There are no inputs to save");
        if(session.mode!=Mode::Idle)throw std::runtime_error("Stop recording or playback before saving edits");
        NameDialog::show("Save edited macro",session.name.empty()?defaultName():session.name.substr(0,65)+" edit",[self=Ref(this),value](std::string name){
            if(session.mode!=Mode::Idle)throw std::runtime_error("Stop recording or playback before saving edits");
            if(session.dirty && !session.replay.inputs.empty())save();
            auto path=precision::availablePath(directory(),name);precision::writeMacro(path,value);
            session.stop();session.replay=value;session.name=path.stem().string();session.savedPath=path;session.dirty=false;session.error.clear();session.firstMismatch.clear();session.lateInputs=0;session.positionMismatches=0;session.hasMismatch=false;rememberMacro();
            self->original=value;if(self->onSaved)self->onSaved();self->message="Saved: "+session.name;self->refresh();
        });
    }
    void splice(){
        auto [a,b]=bounds();auto first=history.value().inputs[a].tick,last=history.value().inputs[b].tick;
        async::spawn(file::pick(file::PickMode::OpenFile,file::FilePickOptions{.filters={{.description="Matching MacroShrub take",.files={"*.shrub"}}}}),[self=Ref(this),first,last](file::PickResult result){
            if(!result){alert(result.unwrapErr());return;}if(!result.unwrap())return;
            try{auto take=precision::readMacro(std::filesystem::path(result.unwrap()->string()));self->commit(precision::replaceSegment(self->history.value(),take,first,last),first);}
            catch(std::exception const&e){alert(e.what());}
        });
    }
    void drawTimeline(uint64_t at){
        windowStart=std::min(windowStart,UINT64_MAX-windowSize);
        // Six stable lanes: player and button never share the same hit target.
        char const* names[]={"P1 Jump","P1 Left","P1 Right","P2 Jump","P2 Left","P2 Right"};
        auto const& inputs=history.value().inputs;
        auto until=windowStart+windowSize;
        // The ruler and playhead refer to recorded input frames, not live physics.
        for(int n=0;n<=4;++n){float x=66+332.f*n/4;auto tick=windowStart+windowSize*n/4;
            auto grid=CCLayerColor::create({58,69,84,170},1,68);grid->setPosition({x,153});content->addChild(grid);
            textAt(content,std::to_string(tick),x,229,.33f,65,{165,184,201});
        }
        if(at>=windowStart && at<=until){auto playhead=CCLayerColor::create({245,220,146,220},1,73);playhead->setPosition({66+332.f*float(at-windowStart)/windowSize,151});content->addChild(playhead);}
        for(int lane=0;lane<6;++lane){float y=220-lane*13;
            textAt(content,names[lane],36,y,.35f,58);
            auto line=CCLayerColor::create({65,76,91,255},332,1);line->setPosition({66,y});content->addChild(line);
        }
        std::array<bool,6> held{};std::array<uint64_t,6> since{};
        auto drawHold=[&](int lane,uint64_t from,uint64_t to){
            from=std::max(from,windowStart);to=std::min(to,until);if(to<=from)return;
            auto color=lane<3?ccColor4B{66,164,192,100}:ccColor4B{225,165,90,100};
            auto bar=CCLayerColor::create(color,332.f*float(to-from)/windowSize,5);
            bar->setPosition({66+332.f*float(from-windowStart)/windowSize,217.f-lane*13});content->addChild(bar);
        };
        size_t markers=0;
        for(size_t n=0;n<inputs.size();++n){auto const&i=inputs[n];if(i.tick>until)break;int lane=i.player*3+i.button;
            if(i.down){if(!held[lane])since[lane]=i.tick;held[lane]=true;}
            else if(held[lane]){drawHold(lane,since[lane],i.tick);held[lane]=false;}
            if(i.tick<windowStart)continue;
            if(++markers>160)continue; // Zoom in to inspect dense sections; holds remain visible.
            float x=66+332.f*float(i.tick-windowStart)/windowSize;
            bool inRange=n>=std::min(selected,rangeLast) && n<=std::max(selected,rangeLast);
            auto mark=CCLayerColor::create(inRange?ccColor4B{250,245,211,255}:i.player?ccColor4B{225,165,90,255}:ccColor4B{90,207,232,255},4,i.down?10:5);
            if(dragMode){mark->setPosition({x-2.f,216.f-lane*13.f});content->addChild(mark);}
            else {auto item=action(m_buttonMenu,"",x,220-lane*13,10,[this,n]{select(n);},false,true,12);
            static_cast<NineSlice*>(item->getNormalImage())->setOpacity(0);mark->setPosition({3,i.down?1.f:3.f});item->addChild(mark);}
        }
        for(int lane=0;lane<6;++lane)if(held[lane])drawHold(lane,since[lane],until);
        if(dragMode){
            auto touch=TimelineTouch::create([this](CCPoint p){
                auto lane=int(std::lround((220-p.y)/13));if(lane<0 || lane>=6)return false;
                auto const& inputs=history.value().inputs;float best=10;bool found=false;size_t markers=0;
                for(size_t n=0;n<inputs.size();++n){auto const&i=inputs[n];if(i.tick<windowStart)continue;if(i.tick>windowStart+windowSize || ++markers>160)break;
                    if(i.player*3+i.button!=lane)continue;float distance=std::abs(66+332.f*float(i.tick-windowStart)/windowSize-p.x);
                    if(distance<best){best=distance;dragIndex=n;found=true;}}
                return found;
            },[this](CCPoint p,bool moved){
                auto keep=Ref(this);
                try{if(!moved){select(dragIndex);return;}
                    auto target=windowStart+uint64_t(std::lround(std::clamp((p.x-66)/332.f,0.f,1.f)*windowSize));
                    auto value=precision::moveInput(history.value(),dragIndex,target,selected);rangeLast=selected;auto const&i=value.inputs[selected];player=i.player;button=i.button;down=i.down;commit(std::move(value),target);
                }catch(std::exception const&e){alert(e.what());}
            });if(touch){touch->setAnchorPoint({0,0});touch->setPosition({0,0});content->addChild(touch,10);}
        }
        textAt(content,fmt::format("Frames {} - {}{}",windowStart,until,markers>160?" (zoom in for all inputs)":""),232,143,.4f,332);
    }
    void refresh(uint64_t at=UINT64_MAX){
        if(at==UINT64_MAX){at=0;if(frame)try{at=number(frame);}catch(std::exception const&){if(!history.value().inputs.empty())at=history.value().inputs[std::min(selected,history.value().inputs.size()-1)].tick;}}
        content->removeAllChildren();clearActions();frame=range=shift=nullptr;
        auto const& r=history.value();if(!r.inputs.empty()){selected=std::min(selected,r.inputs.size()-1);rangeLast=std::min(rangeLast,r.inputs.size()-1);}else selected=rangeLast=0;
        setTitle("Input editor","chatFont.fnt",.8f);
        drawTimeline(at);
        btn("<",24,245,28,[this]{windowStart=windowStart>windowSize?windowStart-windowSize:0;refresh();});
        btn(">",58,245,28,[this]{if(windowStart>UINT64_MAX-windowSize*2)throw std::runtime_error("End of timeline");windowStart+=windowSize;refresh();});
        btn("Zoom +",115,245,72,[this]{auto center=windowStart+windowSize/2;windowSize=std::max<uint64_t>(8,windowSize/2);windowStart=center>=windowSize/2?center-windowSize/2:0;refresh();});
        btn("Zoom -",194,245,72,[this]{auto center=windowStart+windowSize/2;windowSize=std::min<uint64_t>(1048576,windowSize*2);windowStart=center>=windowSize/2?center-windowSize/2:0;refresh();});
        btn(advanced?"Basic":"More",283,245,94,[this]{advanced=!advanced;if(!advanced){rangeMode=false;dragMode=false;}refresh();},advanced);
        btn(dragMode?"Drag: on":"Drag: off",373,245,68,[this]{dragMode=!dragMode;refresh();},dragMode);
        textAt(content,fmt::format("Input {} of {}",r.inputs.empty()?0:selected+1,r.inputs.size()),66,125,.45f,120);
        btn("Prev",28,103,44,[this]{if(selected)select(selected-1);},false,selected>0);
        btn("Next",80,103,48,[this]{select(selected+1);},false,selected+1<r.inputs.size());
        textAt(content,"Frame",149,125,.43f,70);frame=field(149,103,78,"Frame",std::to_string(at));
        btn(player?"Player 2":"Player 1",232,103,78,[this]{auto t=number(frame);player=!player;refresh(t);});
        static char const* buttons[]={"Jump","Left","Right"};
        btn(buttons[button],310,103,68,[this]{auto t=number(frame);button=(button+1)%3;refresh(t);});
        btn(down?"Press":"Release",379,103,64,[this]{auto t=number(frame);down=!down;refresh(t);});
        if(!advanced){
            btn("Earlier -1",76,72,126,[this]{auto t=number(frame);if(!t||history.value().inputs.empty())return;auto value=precision::moveInput(history.value(),selected,t-1,selected);rangeLast=selected;commit(std::move(value),t-1);},false,!r.inputs.empty());
            btn("Later +1",210,72,126,[this]{auto t=number(frame);if(t==UINT64_MAX||history.value().inputs.empty())return;auto value=precision::moveInput(history.value(),selected,t+1,selected);rangeLast=selected;commit(std::move(value),t+1);},false,!r.inputs.empty());
            btn("Apply input",344,72,126,[this]{auto value=history.value();auto t=number(frame);if(value.inputs.empty())return;value.inputs.erase(value.inputs.begin()+selected);auto pos=std::upper_bound(value.inputs.begin(),value.inputs.end(),t,[](auto tick,auto const&i){return tick<i.tick;});selected=rangeLast=pos-value.inputs.begin();value.inputs.insert(pos,{t,player,button,down});commit(std::move(value),t);},false,!r.inputs.empty());
            btn("Undo",76,36,126,[this]{history.undo();if(!history.value().inputs.empty())select(std::min(selected,history.value().inputs.size()-1));else refresh(0);},false,history.canUndo());
            btn("Redo",210,36,126,[this]{history.redo();if(!history.value().inputs.empty())select(std::min(selected,history.value().inputs.size()-1));else refresh(0);},false,history.canRedo());
            btn("Save edited copy",344,36,126,[this]{saveCopy();},true,!r.inputs.empty());
            action(m_buttonMenu,"Go to frame",61,11,102,[this]{auto target=number(frame);windowStart=std::min(target,UINT64_MAX-windowSize);refresh(target);},false,true,18);
            textAt(content,message.empty()?"Tap an input to select it":message,263,11,.36f,270);return;
        }
        btn("Insert",45,72,72,[this]{auto r=history.value();auto at=number(frame);precision::Input i{at,player,button,down};auto pos=std::upper_bound(r.inputs.begin(),r.inputs.end(),at,[](auto t,auto const&i){return t<i.tick;});selected=rangeLast=pos-r.inputs.begin();r.inputs.insert(pos,i);commit(std::move(r),at);});
        btn("Replace",126,72,80,[this]{auto r=history.value();auto at=number(frame);r.inputs.erase(r.inputs.begin()+selected);auto pos=std::upper_bound(r.inputs.begin(),r.inputs.end(),at,[](auto t,auto const&i){return t<i.tick;});selected=rangeLast=pos-r.inputs.begin();r.inputs.insert(pos,{at,player,button,down});commit(std::move(r),at);},false,!r.inputs.empty());
        textAt(content,"Through input",218,86,.35f,84);range=field(218,66,80,"Last input",std::to_string(rangeLast+1));
        textAt(content,"Shift frames",304,86,.35f,78);shift=field(304,66,78,"Frames","1");
        btn("-",367,72,28,[this]{auto [a,b]=bounds();commit(precision::shiftRange(history.value(),a,b,number(shift),true),number(frame));},false,!r.inputs.empty());
        btn("+",400,72,28,[this]{auto [a,b]=bounds();commit(precision::shiftRange(history.value(),a,b,number(shift),false),number(frame));},false,!r.inputs.empty());
        btn("Copy",37,36,58,[this]{auto [a,b]=bounds();clipboard=precision::copyRange(history.value(),a,b);message=fmt::format("Copied {} inputs. Set a frame, then Paste.",clipboard.size());refresh();},false,!r.inputs.empty());
        btn("Paste",102,36,58,[this]{commit(precision::pasteRange(history.value(),clipboard,number(frame)),number(frame));},false,!clipboard.empty());
        btn("Delete",168,36,62,[this]{auto [a,b]=bounds();commit(precision::eraseRange(history.value(),a,b),number(frame));},false,!r.inputs.empty());
        btn("Undo",232,36,56,[this]{history.undo();if(!history.value().inputs.empty()){rangeMode=false;select(std::min(selected,history.value().inputs.size()-1));}else refresh(0);},false,history.canUndo());
        btn("Redo",294,36,56,[this]{history.redo();if(!history.value().inputs.empty()){rangeMode=false;select(std::min(selected,history.value().inputs.size()-1));}else refresh(0);},false,history.canRedo());
        btn("Save as",371,36,86,[this]{saveCopy();},true,!r.inputs.empty());
        action(m_buttonMenu,rangeMode?"Range: on":"Range: off",61,11,102,[this]{rangeMode=!rangeMode;refresh();},rangeMode,true,18);
        action(m_buttonMenu,"Splice take",359,11,104,[this]{splice();},false,!r.inputs.empty(),18);
        textAt(content,message.empty()?(dragMode?"Drag an input horizontally":"Select a range to splice"):message,210,11,.36f,185);
    }
    void onClose(CCObject* sender) override {
        Mod::get()->setSavedValue("editor-zoom",int(windowSize));
        if(history.value()==original){Popup::onClose(sender);return;}
        createQuickPopup("Unsaved edits","Save a copy before closing, or discard these editor changes.","Keep editing","Discard",[self=Ref(this)](FLAlertLayer*,bool discard){if(discard)self->Popup::onClose(nullptr);});
    }
public:
    static Editor* create(std::function<void()> saved={},uint64_t at=0){auto p=new Editor;p->onSaved=std::move(saved);if(p->init(420,290,"rounded.png"_spr)){p->autorelease();p->fit(420,290);p->content=CCNode::create();p->m_mainLayer->addChild(p->content);if(!p->history.value().inputs.empty()){auto const& inputs=p->history.value().inputs;auto it=std::lower_bound(inputs.begin(),inputs.end(),at,[](auto const&i,uint64_t frame){return i.tick<frame;});p->select(std::min<size_t>(inputs.size()-1,it-inputs.begin()));}else p->refresh(0);return p;}delete p;return nullptr;}
};
}
