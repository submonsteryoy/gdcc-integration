#include <algorithm>
#include <utility>
#include <chrono>
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/web.hpp>
#include "data.hpp"
#include "pins.hpp"
#include "theme.hpp"
using namespace gdcc::ui;

using namespace geode::prelude;
namespace {
using gdcc::Row;
using Clock = std::chrono::steady_clock;
using Task = geode::async::TaskHolder<web::WebResponse>;
const std::string root = "https://gdcc-sigma.vercel.app";
struct Cache {
    std::vector<Row> rows;
    Clock::time_point expires{};
};
Cache lists[2];

template<class Callback>
void fetch(Task& task, std::string path, Callback cb) {
    web::WebRequest request;
#ifdef GDCC_GEODE5
    request.timeout(std::chrono::seconds(10));
#else
    request.timeout(asp::Duration::fromSecs(10));
#endif
    task.spawn(request.get(root + path), std::move(cb));
}

// Menus straddling the scissor edge must not capture footer or header taps.
class RowMenu final : public CCMenu {
    ScrollLayer* view=nullptr;
    float start=0;
    bool dragged=false;
public:
    static RowMenu* make(ScrollLayer* v,float y,float h) {
        auto m=new RowMenu();
        m->initWithArray(CCArray::create());
        m->autorelease();
        m->view=v;
        m->setContentSize({v->getContentSize().width,h});
        origin(m,0,y);
        v->m_contentLayer->addChild(m);
        return m;
    }
    bool ccTouchBegan(CCTouch* t,CCEvent* e) override {
        if(!isVisible() || !inside(view,t->getLocation()) || !inside(this,t->getLocation()))return false;
        if(!CCMenu::ccTouchBegan(t,e))return false;
        start=view->m_contentLayer->getPositionY();
        dragged=false;
        return true;
    }
    void ccTouchMoved(CCTouch* t,CCEvent* e) override {
        dragged=dragged || ccpDistance(t->getStartLocation(),t->getLocation())>6;
        CCMenu::ccTouchMoved(t,e);
    }
    void ccTouchEnded(CCTouch* t,CCEvent* e) override {
        if(dragged || !inside(view,t->getLocation()) || !inside(this,t->getLocation()) ||
           std::abs(view->m_contentLayer->getPositionY()-start)>4)
            CCMenu::ccTouchCancelled(t,e);
        else CCMenu::ccTouchEnded(t,e);
    }
};
class GDCCBrowser final : public Panel, public LevelManagerDelegate {
    Task network[2], profileTask;
    gdcc::Snapshot pending[2];
    gdcc::Order ordering=gdcc::Order::Rank;
    std::string previousQuery;
    int previousPage=0;
    float previousY=0;
    bool restoreScroll=false, enteredOnce=false;
    float returnY=0, playerListY=0;
    // 0..2 are rank bands, 3 players, 4 profile, 5 pinned, 6 all levels.
    std::string state[2], query, historyState, lookupKey;
    std::vector<int> completions;
    Row player;
    int tab=6, category=6, page=0, lookupID=0;
    static constexpr int batch=30;
    ScrollLayer* list=nullptr;
    TextInput* input=nullptr;
    CCLabelBMFont *summary=nullptr, *footer=nullptr;
    CCMenuItemSpriteExtra *tabs[7]{}, *previous=nullptr, *next=nullptr;

    CCMenuItemSpriteExtra *profileBack=nullptr,*website=nullptr,*orderButton=nullptr;
    CCLabelBMFont* orderLabel=nullptr;
    float w=0,h=0,vw=0,vh=0;
    static constexpr float pitch=41;
    void cancelRequests() override {
        for(auto& task:network)task.cancel();
        profileTask.cancel();
        if(lookupID)releaseLookup();
    }
    void hoverRows(CCPoint p) override {
        bool over=inside(list,p);
#ifdef GDCC_GEODE5
        list->enableScrollWheel(over);
#endif
        for(auto row:CCArrayExt<CCNode*>(list->m_contentLayer->getChildren())) {
            if(!row->isVisible() || !row->getChildByID("entry"_spr))continue;
            for(auto b:CCArrayExt<CCMenuItemSpriteExtra*>(row->getChildren()))
                face(b)->hover(over && inside(b,p));
        }
    }
    void message(std::string text) {
        footer->setString(text.c_str());
        footer->limitLabelWidth(w-140,.47f,.01f);
    }
    void deferDraw(float) { redraw(); }
    void pinRow(CCObject* sender) {
        gdcc::togglePin(static_cast<CCNode*>(sender)->getTag());
        previousY=list->m_contentLayer->getPositionY();
        restoreScroll=true;
        scheduleOnce(schedule_selector(GDCCBrowser::deferDraw),0.f);
    }
    void addRow(Row const& row,float y) {
        auto menu=RowMenu::make(list,y,pitch);
        bool people=tab==3;
        float width=people?vw:vw-53;
        auto bg=Face::make(width,37);
        auto entry=item(menu,bg,this,menu_selector(GDCCBrowser::pick),width/2,20.5f,row.id);
        entry->setID("entry"_spr);
        auto rank=label(bg,row.rank?"#"+std::to_string(row.rank):"-",25,18.5f,41,.75f);
        rank->setColor(row.rank==1?ccc3(255,212,81):row.rank==2?ccc3(208,229,252):
            row.rank==3?ccc3(255,167,108):muted);
        float x=52;
        if(people) {
            int index=gdcc::flagIndex(row.country);
            if(index>=0) {
                if(auto flag=CCSprite::create("flags.png"_spr)) {
                    auto size=flag->getContentSize();
                    float fw=size.width/16.f, fh=size.height/18.f;
                    flag->setTextureRect(CCRect{fw*(index%16),fh*(index/16),fw,fh});
                    flag->setScale(20.f/fw);
                    flag->setPosition({62.f,18.5f});
                    bg->addChild(flag,3);
                    x+=28;
                }
            }
        }
        auto room=width-x-100;
        label(bg,gdcc::shortName(row.name,static_cast<size_t>(room/7)),x,25,room,.61f,true);
        std::string sub;
        if(people) {
            sub=std::to_string(row.wins)+(row.wins==1?" completion":" completions");
            if(row.best)sub+="   /   Best #"+std::to_string(row.best);
            if(!row.country.empty())sub+="   /   "+row.country;
        } else {
            if(!row.detail.empty())sub="by "+gdcc::shortName(row.detail,18)+"   /   ";
            sub+="ID "+std::to_string(row.id);
        }
        label(bg,sub,x,11,room,.445f,true)->setColor(muted);
        auto pts=label(bg,row.points=="-"?"-":row.points+" pts",width-11,18.5f,85,.54f);
        pts->setAnchorPoint({1,.5f});
        pts->setColor(mint);
        if(!people) {
            bool saved=gdcc::pinned(row.id);
            item(menu,Face::make(48,37,saved?"Unpin":"Pin",saved),this,
                 menu_selector(GDCCBrowser::pinRow),vw-24,20.5f,row.id);
        }
    }
    void redraw() {
        bool browsing=tab<3 || tab==6;
        for(int i=0;i<7;++i) {
            if(!tabs[i])continue;
            tabs[i]->setVisible(i==3 || i==4 || i==5 || browsing);
            bool active=(i==3?browsing:i==4?(tab==3 || tab==4):i==tab);
            face(tabs[i])->select(active);
        }
        profileBack->setVisible(tab==4);
        website->setVisible(tab==4);
        orderButton->setVisible(tab==3);
        summary->setVisible(!browsing);
        if(!browsing) {
            std::string text="Pinned levels   /   saved on this device";
            if(tab==3) text="Player rankings";
            if(tab==4) {
                text="#"+std::to_string(player.rank)+" "+gdcc::shortName(player.name,17)+"  /  "+
                    player.points+" pts  /  "+std::to_string(player.wins)+" wins";
                if(player.national)text+="  /  "+player.country+" #"+std::to_string(player.national);
            }
            summary->setPosition({tab==4?w/2:14,h-50});
            summary->setAnchorPoint({tab==4?.5f:0.f,.5f});
            summary->setString(text.c_str());
            summary->limitLabelWidth(w-144,.51f,.01f);
        }
        std::vector<Row> rows;
        std::string status=tab==4?historyState:state[tab==3];
        if(tab==4 || tab==5) {
            auto const& all=lists[0].rows;
            auto append=[&](int id) {
                auto it=std::find_if(all.begin(),all.end(),[id](auto const& v){return v.id==id;});
                Row r;
                if(it!=all.end()) r=*it;
                else {r.id=id; r.name="Level "+std::to_string(id); r.points="-";}
                if(gdcc::filter(r,tab,query))rows.push_back(r);
            };
            if(tab==4)for(int id:completions)append(id);
            else for(int id:gdcc::pins())append(id);
            if(tab==5)gdcc::sortRows(rows,gdcc::Order::Rank);
        } else {
            for(auto const& r:lists[tab==3].rows)
                if(gdcc::filter(r,tab,query)) rows.push_back(r);
            if(tab==3)gdcc::sortRows(rows,ordering);
        }
        int count=static_cast<int>(rows.size());
        int pages=std::max(1,(count+batch-1)/batch);
        page=std::clamp(page,0,pages-1);
        previous->setVisible(page>0);
        next->setVisible(page+1<pages);
        int n=std::min(batch,count-page*batch);
        float height=std::max(vh,pitch*n);
        auto content=list->m_contentLayer;
        content->removeAllChildrenWithCleanup(true);
        content->setContentSize({vw,height});
        for(int i=0;i<n;++i)addRow(rows[page*batch+i],height-pitch*(i+1));
        if(!count) {
            std::string empty=tab==5?"Tap Pin beside a level to save it":"No entries yet";
            if(!query.empty())empty="No matches";
            auto notice=label(content,status.empty()?empty:status,vw/2,vh/2,vw-24,.57f);
            if(status.starts_with("Loading")) {
                notice->setColor(mint);
                notice->runAction(CCRepeatForever::create(CCSequence::create(
                    CCFadeTo::create(.55f,155),CCFadeTo::create(.55f,255),nullptr)));
            }
        }
        list->scrollToTop();
        content->setPosition({0,restoreScroll?std::clamp(previousY,vh-height,0.f):vh-height});
        restoreScroll=false;
        if(status.empty()) {
            status=std::to_string(count)+(tab==3?(count==1?" player":" players"):tab==4?
                (count==1?" completion":" completions"):(count==1?" level":" levels"));
            if(pages>1)status+="   "+std::to_string(page+1)+" / "+std::to_string(pages);
            else if(count && tab!=3)status+="   /   Select to open";
        }
        message(lookupID?"Opening level...":status);
        if(isRunning())geode::cocos::handleTouchPriority(this);
    }
    void updateList(int kind,int number) {
        auto path=std::string("/api/v1/")+(kind?"leaderboard":"levels")+"?limit=100&page="+std::to_string(number);
        fetch(network[kind],path,[this,kind,number](web::WebResponse res) {
            auto fail=[&](){
                state[kind]=lists[kind].rows.empty()?"Unavailable - tap Refresh":"Cached data - tap Refresh";
                if((tab==3)==(kind==1)) redraw();
            };
            if(res.code()!=200) return fail();
            auto json=res.json();
            if(!json) return fail();
            auto step=pending[kind].append(json.unwrap(),number,kind==1);
            if(step==gdcc::Snapshot::Step::Failed)return fail();
            if(step==gdcc::Snapshot::Step::More)return updateList(kind,number+1);
            auto& out=lists[kind];
            out.rows=std::move(pending[kind].rows);
            out.expires=Clock::now()+std::chrono::seconds(90);
            state[kind].clear();
            if((tab==3)==(kind==1)) redraw();
        });
    }
    void load(int kind,bool force=false) {
        if(!force && state[kind]=="Loading...")return;
        if(!force && state[kind].empty() && Clock::now()<lists[kind].expires)return;
        network[kind].cancel();
        state[kind]="Loading...";
        pending[kind]=gdcc::Snapshot{};
        updateList(kind,1);
    }
    void showProfile() {
        completions.clear();
        historyState="Loading completions...";
        load(0);
        fetch(profileTask,"/players/"+std::to_string(player.id),[this,id=player.id](web::WebResponse res) {
            if(tab!=4 || player.id!=id) return;
            if(res.code()==200) completions=gdcc::history(res.string().unwrapOrDefault());
            historyState.clear();
            if(res.code()!=200 || (completions.empty() && player.wins)) historyState="History unavailable - tap Refresh";
            else if(completions.size()<static_cast<size_t>(player.wins)) historyState="Showing public completions only";
            redraw();
        });
    }
    void cycleOrder(CCObject*) {
        int index=(static_cast<int>(ordering)+1)%4;
        ordering=static_cast<gdcc::Order>(index);
        char const* labels[]={"Rank","Name","Wins","Best"};
        orderLabel->setString((std::string("Sort: ")+labels[index]).c_str());
        page=0;
        redraw();
    }
    void onlineProfile(CCObject*) {
        if(player.id>0)web::openLinkInBrowser(root+"/players/"+std::to_string(player.id));
    }
    void switchTab(CCObject* sender) {
        int tag=static_cast<CCNode*>(sender)->getTag();
        bool returning=tab==4 && tag==4;
        profileTask.cancel();
        if(lookupID)releaseLookup();
        if(tag<3 || tag==6)category=tag;
        tab=tag==4?3:tag==5?5:category;
        query=returning?previousQuery:"";
        input->setString(query.c_str());
        input->setPlaceholder(tab==3?"Player, country or rank":"Level, creator, ID or rank");
        page=returning?previousPage:0;
        restoreScroll=returning;
        if(returning)previousY=playerListY;
        load(tab==3);
        list->stopAllActions();
        list->setPositionX(16);
        list->runAction(CCEaseSineOut::create(CCMoveTo::create(.12f,{11,32})));
        redraw();
    }
    void changePage(CCObject* sender) {
        page+=static_cast<CCNode*>(sender)->getTag();
        redraw();
    }
    void refresh(CCObject*) {
        if(tab==4) {profileTask.cancel();showProfile();}
        else load(tab==3,true);
        redraw();
    }
    void releaseLookup() {
        auto manager=GameLevelManager::sharedState();
        if(manager->m_levelManagerDelegate==this) manager->m_levelManagerDelegate=nullptr;
        lookupID=0;
        unschedule(schedule_selector(GDCCBrowser::timeoutLookup));
    }
    void timeoutLookup(float) {
        releaseLookup();
        message("Level unavailable - tap row to retry");
    }
    void enter(GJGameLevel* level) {
        releaseLookup();
        message("GDCC");
        auto scene=LevelInfoLayer::scene(level,false);
        if(scene) CCDirector::sharedDirector()->pushScene(CCTransitionFade::create(.25f,scene));
    }
    void loadLevelsFinished(CCArray* levels,char const* key,int) override {
        if(!lookupID || !key || lookupKey!=key) return;
        if(levels) for(auto level:CCArrayExt<GJGameLevel*>(levels))
            if(level && level->m_levelID.value()==lookupID) return enter(level);
        timeoutLookup(0);
    }
    void loadLevelsFinished(CCArray* levels,char const* key) override {loadLevelsFinished(levels,key,0);}
    void loadLevelsFailed(char const* key,int) override {
        if(lookupID && key && lookupKey==key) timeoutLookup(0);
    }
    void loadLevelsFailed(char const* key) override {loadLevelsFailed(key,0);}
    void deferredProfile(float) {
        if(tab==4) {showProfile(); redraw();}
    }
    void pick(CCObject* sender) {
        if(lookupID) return;
        int id=static_cast<CCNode*>(sender)->getTag();
        if(tab==3) {
            for(auto const& r:lists[1].rows) if(r.id==id) {
                previousQuery=query;
                previousPage=page;
                playerListY=list->m_contentLayer->getPositionY();
                input->setPlaceholder("Search completions");
                player=r;
                tab=4;
                query.clear();
                input->setString("");
                page=0;
                // Finish the touch dispatch before replacing its row menu.
                scheduleOnce(schedule_selector(GDCCBrowser::deferredProfile),0.f);
                return;
            }
            return;
        }
        auto manager=GameLevelManager::sharedState();
        if(auto level=manager->getSavedLevel(id)) return enter(level);

        auto search=GJSearchObject::create(static_cast<SearchType>(0),std::to_string(id));
        if(!search || !search->getKey()) return message("Could not start search");
        if(manager->m_levelManagerDelegate) {
            // Leave another mod's delegate intact. Let GD handle the ID search.
            auto scene=LevelBrowserLayer::scene(search);
            if(scene)CCDirector::sharedDirector()->pushScene(CCTransitionFade::create(.25f,scene));
            return;
        }
        lookupID=id;
        lookupKey=search->getKey();
        manager->m_levelManagerDelegate=this;
        message("Opening level...");
        scheduleOnce(schedule_selector(GDCCBrowser::timeoutLookup),12.f);
        manager->getOnlineLevels(search);
    }
    void onEnter() override {
        Popup::onEnter();
        if(enteredOnce && list) {
            // A pin may have changed in the intervening LevelInfoLayer.
            previousY=returnY;
            restoreScroll=true;
            redraw();
        }
        enteredOnce=true;
    }
    void onExit() override {
        if(list)returnY=list->m_contentLayer->getPositionY();
        if(lookupID) releaseLookup();
        Popup::onExit();
    }
    bool setupBrowser() {
        auto win=CCDirector::sharedDirector()->getWinSize();
        w=std::clamp(win.width-24,380.f,464.f);
        h=std::clamp(win.height-18,235.f,302.f);
        if(!panel(w,h)) return false;
        vw=w-22;
        vh=h-130;
        auto logo=CCSprite::create("gdcc-wordmark.png"_spr);
        logo->setScale(36/logo->getContentSize().width);
        logo->setPosition({25,h-20});
        m_mainLayer->addChild(logo,2);
        auto select=menu_selector(GDCCBrowser::switchTab);
        float step=(w-113)/3;
        tabs[3]=makeButton("Levels",46+step*.5f,h-20,step-5,3,select);
        tabs[4]=makeButton("Players",46+step*1.5f,h-20,step-5,4,select);
        tabs[5]=makeButton("Pinned",46+step*2.5f,h-20,step-5,5,select);
        step=(vw+4)/4;
        tabs[6]=makeButton("All levels",9+step*.5f,h-50,step-4,6,select);
        tabs[0]=makeButton("Main",9+step*1.5f,h-50,step-4,0,select);
        tabs[1]=makeButton("Extended",9+step*2.5f,h-50,step-4,1,select);
        tabs[2]=makeButton("Legacy",9+step*3.5f,h-50,step-4,2,select);
        summary=label(m_mainLayer,"GDCC",w/2,h-50,w-144,.51f);
        summary->setColor(mint);
        profileBack=makeButton("Back",38,h-50,54,4,select);
        website=makeButton("Web",w-38,h-50,54,0,menu_selector(GDCCBrowser::onlineProfile));
        orderButton=makeButton("Sort: Rank",w-56,h-50,90,0,menu_selector(GDCCBrowser::cycleOrder));
        orderLabel=face(orderButton)->title;
        float sw=vw-82;
        box(m_mainLayer,11+sw/2,h-80,sw,25,line);
        box(m_mainLayer,11+sw/2,h-80,sw-1.4f,23.6f,card,1);
        input=TextInput::create(sw/.75f,"Level, creator, ID or rank","inter.fnt"_spr);
        input->hideBG();
        input->setMaxCharCount(48);
        input->setScale(.75f);
        input->setPosition({11+sw/2,h-80});
        m_mainLayer->addChild(input,3);
        input->setCallback([this](std::string const& value){query=value;page=0;redraw();});
        makeButton("Refresh",w-49,h-80,76,0,menu_selector(GDCCBrowser::refresh));
        list=ScrollLayer::create(CCSize{vw,vh});
        origin(list,11,32);
        origin(list->m_contentLayer);
        list->m_cutContent=true;
        list->setStealingTouches(true);
        list->setCancelTouchLimit(6);
        m_mainLayer->addChild(list,2);
        previous=makeButton("Prev",38,16,54,-1,menu_selector(GDCCBrowser::changePage));
        next=makeButton("Next",w-38,16,54,1,menu_selector(GDCCBrowser::changePage));
        footer=label(m_mainLayer,"Loading...",w/2,16,w-140,.47f);
        footer->setColor(muted);
        load(0);
        redraw();
        return true;
    }
public:
    static void present() {
        auto dialog=new GDCCBrowser();
        if(!dialog->setupBrowser()) {delete dialog;return;}
        dialog->autorelease();
        dialog->reveal();
    }
};
}

// UHD bottom-menu buttons measure 187–188 opaque pixels at 4x. Our PNG is edge-to-edge.
static constexpr float menuDiameter = 47.f;
#ifdef GEODE_IS_WINDOWS
class IconHover final : public CCNode {
    bool over=false;
    void check(float) {
        auto button=getParent();
        bool hot=inside(button,geode::cocos::getMousePos());
        if(hot==over)return;
        over=hot;
        auto icon=static_cast<CCMenuItemSpriteExtra*>(button)->getNormalImage();
        icon->stopActionByTag(4281);
        auto anim=CCScaleTo::create(.09f,(hot?menuDiameter+1.f:menuDiameter)/icon->getContentSize().width);
        anim->setTag(4281);
        icon->runAction(anim);
    }
public:
    void attach(CCNode* b) {
        init();
        autorelease();
        b->addChild(this);
        schedule(schedule_selector(IconHover::check),.06f);
    }
};
#endif

class $modify(GDCCMainMenu,MenuLayer) {
    bool init() {
        if(!MenuLayer::init()) return false;
        auto menu=this->getChildByID("bottom-menu");
        if(!menu) {
            menu=CCMenu::create();
            menu->setPosition({CCDirector::sharedDirector()->getWinSize().width-30.f,32.f});
            this->addChild(menu,20);
        }
        auto icon=CCSprite::create("gdcc-button.png"_spr);
        if(!icon) icon=ButtonSprite::create("GDCC");
        icon->setScale(menuDiameter/icon->getContentSize().width);
        auto button=CCMenuItemSpriteExtra::create(icon,this,menu_selector(GDCCMainMenu::openGDCC));
        button->m_scaleMultiplier=.94f;
        button->setID("browse"_spr);
        menu->addChild(button);
        menu->updateLayout();
#ifdef GEODE_IS_WINDOWS
        (new IconHover())->attach(button);
#endif
        return true;
    }
    void openGDCC(CCObject*) {GDCCBrowser::present();}
};
