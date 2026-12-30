#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <algorithm>
#include <cmath>

namespace gdcc::ui {
using namespace geode::prelude;
inline const auto ink=ccc3(11,15,20), card=ccc3(20,27,35), line=ccc3(39,48,57),
    mint=ccc3(113,237,200), white=ccc3(241,245,250), muted=ccc3(164,176,189);

inline bool inside(CCNode* node,CCPoint world) {
    auto p=node->convertToNodeSpace(world);
    auto s=node->getContentSize();
    return p.x>=0 && p.y>=0 && p.x<s.width && p.y<s.height;
}
inline void origin(CCNode* node,float x=0,float y=0) {
    node->ignoreAnchorPointForPosition(false);
    node->setAnchorPoint({0,0});
    node->setPosition({x,y});
}
inline NineSlice* box(CCNode* parent,float x,float y,float w,float h,ccColor3B color,int z=0) {
    auto b=NineSlice::create("surface.png"_spr);
    b->setAnchorPoint({.5f,.5f});
    b->setContentSize({w,h});
    b->setPosition({x,y});
    b->setColor(color);
    parent->addChild(b,z);
    return b;
}
inline CCLabelBMFont* label(CCNode* parent,std::string text,float x,float y,float width,
                            float scale,bool left=false) {
    auto l=CCLabelBMFont::create(text.c_str(),"inter.fnt"_spr);
    l->setAnchorPoint({left?0.f:.5f,.5f});
    l->limitLabelWidth(width,scale,.01f);
    l->setColor(white);
    l->setPosition({x,y});
    parent->addChild(l,2);
    return l;
}

// Keep the hit rectangle fixed while the face animates.
class Face final : public CCNode {
    NineSlice *edge=nullptr,*fill=nullptr;
    bool active=false,hot=false;
    void paint() {
        edge->setColor(hot?mint:active?mint:line);
        fill->setColor(active?(hot?ccc3(150,249,220):mint):hot?ccc3(30,45,53):card);
        if(title)title->setColor(active?ink:white);
    }
public:
    CCLabelBMFont* title=nullptr;
    static Face* make(float w,float h,std::string name="",bool selected=false) {
        auto f=new Face();
        f->init();
        f->autorelease();
        f->setContentSize({w,h});
        f->setAnchorPoint({.5f,.5f});
        f->edge=box(f,w/2,h/2,w,h,line);
        f->fill=box(f,w/2,h/2,w-1.4f,h-1.4f,card,1);
        if(!name.empty()) f->title=label(f,name,w/2,h/2,w-9,.52f);
        f->select(selected);
        return f;
    }
    void select(bool v) {active=v;paint();}
    void hover(bool v) {if(hot!=v){hot=v;paint();}}
};
inline CCMenuItemSpriteExtra* item(CCMenu* menu,Face* f,CCObject* target,SEL_MenuHandler cb,
                                   float x,float y,int tag=0) {
    auto b=CCMenuItemSpriteExtra::create(f,target,cb);
    b->m_scaleMultiplier=f->getContentSize().width>160?.99f:.956f;
    b->setTag(tag);
    b->setPosition({x,y});
    menu->addChild(b);
    return b;
}
inline Face* face(CCMenuItemSpriteExtra* b) {return static_cast<Face*>(b->getNormalImage());}

class Panel : public geode::Popup {
    std::vector<CCMenuItemSpriteExtra*> controls;
    bool closing=false;
    float fit=1;
    void finish(float) {Popup::onClose(nullptr);}
    void closeTap(CCObject*) {onClose(nullptr);}
    void hover(float) {
        auto p=geode::cocos::getMousePos();
        for(auto b:controls)
            if(b->isVisible())
                face(b)->hover(inside(b,p));
        hoverRows(p);
    }
protected:
    virtual void hoverRows(CCPoint) {}
    virtual void cancelRequests() {}
    void onClose(CCObject*) override {
        if(closing)return;
        closing=true;
        cancelRequests();
        m_mainLayer->stopAllActions();
        m_mainLayer->runAction(CCScaleTo::create(.085f,fit*.965f));
        scheduleOnce(schedule_selector(Panel::finish),.09f);
    }
    void reveal() {
        show();
        m_mainLayer->stopAllActions();
        m_mainLayer->setScale(fit*.955f);
        m_mainLayer->runAction(CCEaseSineOut::create(CCScaleTo::create(.14f,fit)));
#ifdef GEODE_IS_WINDOWS
        schedule(schedule_selector(Panel::hover),.05f);
#endif
    }
    CCMenuItemSpriteExtra* makeButton(char const* title,float x,float y,float w,int tag,
                                     SEL_MenuHandler cb,bool selected=false) {
        auto b=item(m_buttonMenu,Face::make(w,24,title,selected),this,cb,x,y,tag);
        controls.push_back(b);
        return b;
    }
    bool panel(float w,float h) {
        if(!Popup::init(w,h))return false;
        m_noElasticity=true;
        auto s=CCDirector::sharedDirector()->getWinSize();
        fit=std::min({1.f,(s.width-12)/w,(s.height-12)/h});
        m_mainLayer->setAnchorPoint({.5f,.5f});
        m_bgSprite->setVisible(false);
        m_closeBtn->setVisible(false);
        origin(m_buttonMenu);
        box(m_mainLayer,w/2,h/2-2,w+2,h+2,ccc3(4,6,9),-3)->setOpacity(120);
        box(m_mainLayer,w/2,h/2,w,h,line,-2);
        box(m_mainLayer,w/2,h/2,w-2,h-2,ink,-1);
        makeButton("Close",w-36,h-20,50,0,menu_selector(Panel::closeTap));
        return true;
    }
};
}

