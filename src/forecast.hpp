#pragma once
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
namespace shrub {
// Read-only short-horizon extrapolation. Does not simulate portals, inputs,
// gravity changes, collisions, or triggers and never modifies player physics.
struct Forecast {
    CCPoint previous{},velocity{};
    CCNode* parent=nullptr;
    uint64_t tick=0;
    bool ready=false,velocityReady=false;
    void clear(){parent=nullptr;ready=false;velocityReady=false;}
    void update(PlayLayer* layer,bool enabled){
        if(!layer)return;
        auto node=static_cast<CCDrawNode*>(layer->getChildByID("macroshrub-forecast"));
        if(!enabled||!layer->m_player1||layer->m_player1->m_isDead){
            if(node)node->removeFromParent();clear();return;
        }
        auto p=layer->m_player1;auto current=p->getPosition();auto space=p->getParent();
        auto now=uint64_t(layer->m_gameState.m_currentProgress);
        if(!space)return;
        if(!ready||space!=parent||now<tick||now-tick>60){
            clear();previous=current;tick=now;parent=space;ready=true;if(node)node->clear();return;
        }
        if(now==tick)return;
        auto step=float(now-tick);auto v=(current-previous)*(1.f/step);
        auto a=velocityReady?(v-velocity)*(1.f/step):CCPoint{0,0};
        previous=current;velocity=v;tick=now;velocityReady=true;
        if(!node){node=CCDrawNode::create();if(!node)return;node->setID("macroshrub-forecast");layer->addChild(node,100);}
        node->clear();
        if(std::abs(v.x)>100||std::abs(v.y)>100||std::abs(a.x)>5||std::abs(a.y)>5)return;
        for(int n=1;n<=12;++n){
            float t=n*3.f;auto point=current+v*t+a*(.5f*t*t);
            auto local=layer->convertToNodeSpace(space->convertToWorldSpace(point));
            node->drawDot(local,1.8f,{.35f,.82f,.95f,1.f-n*.055f});
        }
    }
};
inline Forecast forecast;
}
