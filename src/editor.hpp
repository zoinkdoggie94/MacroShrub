#pragma once
#include <charconv>
namespace shrub {
class Editor : public Popup {
    precision::History history{session.replay};
    TextInput *index=nullptr,*tick=nullptr,*player=nullptr,*buttonNumber=nullptr,*down=nullptr;
    CCLabelBMFont* summary=nullptr;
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
    void sync() {summary->setString(fmt::format("{} inputs | P1/P2 | buttons 1 jump, 2 left, 3 right",history.value().inputs.size()).c_str());}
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
    void undo(CCObject*) {history.undo();sync();}
    void redo(CCObject*) {history.redo();sync();}
    void apply(CCObject*) {attempt([&]{session.stop();session.replay=history.value();save();});}
public:
    static Editor* create() {auto p=new Editor;if(p->init(380,230)){p->autorelease();p->setup();return p;}delete p;return nullptr;}
    void setup() {
        setTitle("Input editor");
        summary=CCLabelBMFont::create("","chatFont.fnt");summary->setScale(.5f);summary->setPosition({190,178});m_mainLayer->addChild(summary);
        index=field("Index (0+)",40,125,"0");tick=field("Frame",115,125,"0");player=field("Player",190,125,"1");buttonNumber=field("Button",265,125,"1");down=field("Down",340,125,"1");
        control("Read",40,75,menu_selector(Editor::select));control("Insert",135,75,menu_selector(Editor::insert));
        control("Replace",230,75,menu_selector(Editor::replace));control("Delete",330,75,menu_selector(Editor::erase));
        control("Undo",65,35,menu_selector(Editor::undo));control("Redo",165,35,menu_selector(Editor::redo));control("Save copy",290,35,menu_selector(Editor::apply));sync();
    }
};
}
