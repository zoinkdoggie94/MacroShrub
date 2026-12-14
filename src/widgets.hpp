#pragma once
#include <functional>
namespace shrub {
inline CCNode* textAt(CCNode* parent,std::string const& text,float x,float y,float scale=.55f,float width=380,ccColor3B color={220,227,236}) {
    auto label=CCLabelTTF::create(text.c_str(),"Arial",std::max(7.f,scale*19.f));
    if(label && (text.empty()||label->getContentSize().width>0)){label->setColor(color);if(label->getContentSize().width>width)label->setScale(width/label->getContentSize().width);label->setPosition({x,y});parent->addChild(label);return label;}
    auto fallback=CCLabelBMFont::create(text.c_str(),"chatFont.fnt");fallback->limitLabelWidth(width,scale,.3f);fallback->setColor(color);fallback->setPosition({x,y});parent->addChild(fallback);return fallback;
}
class ActionPopup : public Popup {
    std::vector<std::function<void()>> actions;
    void dispatch(CCObject* sender) {
        auto index=static_cast<CCNode*>(sender)->getTag();
        if(index<0 || size_t(index)>=actions.size())return;
        auto keepAlive=Ref(this);auto keepSender=Ref(sender);
        auto action=actions[index]; // The action may rebuild the view.
        try{action();}catch(std::exception const& e){alert(e.what());}
    }
protected:
    void clearActions(){m_buttonMenu->removeAllChildren();actions.clear();}
    CCMenuItemSpriteExtra* action(CCMenu* parent,std::string const& title,float x,float y,float width,std::function<void()> fn,bool active=false,bool enabled=true,float height=26) {
        auto bg=NineSlice::create("rounded.png"_spr);bg->setContentSize({width,height});
        bg->setColor(!enabled?ccColor3B{28,30,35}:active?ccColor3B{174,205,188}:ccColor3B{40,43,49});
        textAt(bg,title,width/2,height/2,.62f,width-12,!enabled?ccColor3B{118,128,143}:active?ccColor3B{24,43,32}:ccColor3B{239,244,250});
        auto item=CCMenuItemSpriteExtra::create(bg,this,menu_selector(ActionPopup::dispatch));
        item->setPosition({x,y});item->setTag(int(actions.size()));item->setEnabled(enabled);parent->addChild(item);actions.push_back(std::move(fn));return item;
    }
    void fit(float width,float height) {
        m_bgSprite->setColor({23,25,30});
        auto close=NineSlice::create("rounded.png"_spr);close->setContentSize({24,24});close->setColor({39,44,53});textAt(close,"X",12,12,.64f,20,{239,244,250});setCloseButtonSpr(close,1.f);
        auto size=CCDirector::sharedDirector()->getWinSize();
        m_mainLayer->setScale(std::min({1.f,(size.width-18)/width,(size.height-18)/height}));
    }
};
class NameDialog : public ActionPopup {
    TextInput* input=nullptr;
    std::function<void(std::string)> accept;
public:
    static void show(std::string const& title,std::string const& initial,std::function<void(std::string)> callback) {
        auto p=new NameDialog;
        if(!p->init(310,160,"rounded.png"_spr)){delete p;return;}
        p->autorelease();p->fit(310,160);p->setTitle(title,"chatFont.fnt",.8f);p->accept=std::move(callback);
        p->input=TextInput::create(270,"Macro name","chatFont.fnt");p->input->setMaxCharCount(80);p->input->setCommonFilter(CommonFilter::Text);
        p->input->setString(initial);p->input->setPosition({155,90});p->m_mainLayer->addChild(p->input);
        textAt(p->m_mainLayer,"Existing recordings are kept",155,60,.45f,270);
        p->action(p->m_buttonMenu,"Cancel",80,27,120,[p]{p->onClose(nullptr);});
        p->action(p->m_buttonMenu,"Continue",225,27,120,[p]{auto name=precision::macroName(p->input->getString());p->accept(name);p->onClose(nullptr);},true);
        p->Popup::show();
    }
};
}
