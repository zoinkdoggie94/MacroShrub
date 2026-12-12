#pragma once
#include <charconv>
#include "core/edit.hpp"
namespace shrub {
class Editor : public Popup {
    precision::History history{session.replay};
    TextInput *index=nullptr,*tick=nullptr,*player=nullptr,*buttonNumber=nullptr,*down=nullptr;
    CCLabelBMFont* summary=nullptr;
    CCMenu* timeline=nullptr;
    TextInput *rangeEnd=nullptr,*shiftAmount=nullptr;
    static uint64_t number(TextInput* input) {
        auto const& text=input->getString(); uint64_t n=0;
        auto [end,ec]=std::from_chars(text.data(),text.data()+text.size(),n);
        if(ec!=std::errc{} || end!=text.data()+text.size()) throw std::runtime_error("Enter a whole non-negative number");
        return n;
    }
    TextInput* field(char const* caption,float x,float y,char const* initial) {
        auto label=CCLabelBMFont::create(caption,"chatFont.fnt");label->setScale(.55f);
        label->setPosition({x,y+23});m_mainLayer->addChild(label);
        auto input=TextInput::create(58,caption);input->setFilter("0123456789");input->setString(initial);
        input->setPosition({x,y});m_mainLayer->addChild(input);return input;
    }
    void control(char const* name,float x,float y,SEL_MenuHandler fn) {
        auto b=CCMenuItemSpriteExtra::create(ButtonSprite::create(name),this,fn);
        b->setScale(.55f);b->setPosition({x,y});m_buttonMenu->addChild(b);
    }
    void sync() {
        auto const& inputs=history.value().inputs;
        summary->setString(fmt::format("{} inputs | P1 cyan / P2 orange | solid = down",inputs.size()).c_str());
        timeline->removeAllChildren();
        if(inputs.empty())return;
        auto selected=std::min<size_t>(number(index),inputs.size()-1);
        size_t begin=selected>16?selected-16:0,end=std::min(begin+32,inputs.size());
        auto first=inputs[begin].tick,last=inputs[end-1].tick;
        for(size_t n=begin;n<end;++n){
            auto const&i=inputs[n];float x=30.f+320.f*float(i.tick-first)/float(std::max<uint64_t>(1,last-first));
            auto c=i.player?ccColor4B{240,170,90,GLubyte(i.down?255:95)}:ccColor4B{90,210,230,GLubyte(i.down?255:95)};
            auto marker=CCLayerColor::create(c,n==selected?9.f:6.f,16.f);
            auto b=CCMenuItemSpriteExtra::create(marker,this,menu_selector(Editor::selectTimeline));
            b->setTag(int(n));b->setPosition({x,i.player?205.f:230.f});timeline->addChild(b);
        }
    }
    void selectTimeline(CCObject* sender) {
        auto item=static_cast<CCNode*>(sender);index->setString(std::to_string(item->getTag()));select(nullptr);
    }
    template<class F> void attempt(F f) {try{f();sync();}catch(std::exception const& e){alert(e.what());}}
    precision::Input input() {
        auto p=number(player), b=number(buttonNumber), d=number(down);
        if(p<1||p>2||b<1||b>3||d>1) throw std::runtime_error("Player: 1-2, button: 1-3, down: 0 or 1");
        return {number(tick),uint8_t(p-1),uint8_t(b-1),bool(d)};
    }
    void select(CCObject*) {attempt([&]{
        auto n=number(index);auto const& r=history.value();if(n>=r.inputs.size())throw std::runtime_error("Input index is out of range");
        auto const& i=r.inputs[n];tick->setString(std::to_string(i.tick));player->setString(std::to_string(i.player+1));
        buttonNumber->setString(std::to_string(i.button+1));down->setString(i.down?"1":"0");
    });}
    void insert(CCObject*) {attempt([&]{auto r=history.value();auto i=input();auto pos=std::upper_bound(r.inputs.begin(),r.inputs.end(),i.tick,[](uint64_t t,auto const& e){return t<e.tick;});r.inputs.insert(pos,i);history.commit(std::move(r));});}
    void replace(CCObject*) {attempt([&]{auto r=history.value();auto n=number(index);if(n>=r.inputs.size())throw std::runtime_error("Input index is out of range");r.inputs[n]=input();std::stable_sort(r.inputs.begin(),r.inputs.end(),[](auto const&a,auto const&b){return a.tick<b.tick;});history.commit(std::move(r));});}
    void erase(CCObject*) {attempt([&]{auto r=history.value();auto n=number(index);if(n>=r.inputs.size())throw std::runtime_error("Input index is out of range");r.inputs.erase(r.inputs.begin()+n);history.commit(std::move(r));});}
    void deleteRange(CCObject*) {attempt([&]{history.commit(precision::eraseRange(history.value(),number(index),number(rangeEnd)));});}
    void earlier(CCObject*) {attempt([&]{history.commit(precision::shiftRange(history.value(),number(index),number(rangeEnd),number(shiftAmount),true));});}
    void later(CCObject*) {attempt([&]{history.commit(precision::shiftRange(history.value(),number(index),number(rangeEnd),number(shiftAmount),false));});}
    void undo(CCObject*) {history.undo();sync();}
    void redo(CCObject*) {history.redo();sync();}
    void apply(CCObject*) {attempt([&]{session.stop();session.replay=history.value();save();});}
public:
    static Editor* create() {auto p=new Editor;if(p->init(380,310)){p->autorelease();p->setup();return p;}delete p;return nullptr;}
    void setup() {
        setTitle("Input editor");
        auto win=CCDirector::sharedDirector()->getWinSize();m_mainLayer->setScale(std::min({1.f,(win.width-20.f)/380.f,(win.height-20.f)/310.f}));
        timeline=CCMenu::create();timeline->setPosition({0,0});m_mainLayer->addChild(timeline);
        summary=CCLabelBMFont::create("","chatFont.fnt");summary->setScale(.5f);summary->setPosition({190,265});m_mainLayer->addChild(summary);
        index=field("Index (0+)",40,125,"0");tick=field("Frame",115,125,"0");player=field("Player",190,125,"1");buttonNumber=field("Button",265,125,"1");down=field("Down",340,125,"1");
        rangeEnd=field("Range end",65,165,"0");shiftAmount=field("Shift frames",160,165,"1");
        control("-",230,165,menu_selector(Editor::earlier));control("+",275,165,menu_selector(Editor::later));control("Cut range",335,165,menu_selector(Editor::deleteRange));
        control("Read",40,75,menu_selector(Editor::select));control("Insert",135,75,menu_selector(Editor::insert));
        control("Replace",230,75,menu_selector(Editor::replace));control("Delete",330,75,menu_selector(Editor::erase));
        control("Undo",65,35,menu_selector(Editor::undo));control("Redo",165,35,menu_selector(Editor::redo));control("Save copy",290,35,menu_selector(Editor::apply));sync();
    }
};
}
