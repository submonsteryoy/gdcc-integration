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

class GDCCBrowser final : public geode::Popup, public LevelManagerDelegate {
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
    CCLabelBMFont* label(CCNode* parent, std::string text, float x, float y,
                         float width, float scale, bool left=false) {
        auto node=CCLabelBMFont::create(text.c_str(),"bigFont.fnt");
        if(left) node->setAnchorPoint({0.f,.5f});
        node->setPosition({x,y});
        node->limitLabelWidth(width,scale,.08f);
        parent->addChild(node,2);
        return node;
    }
    CCMenuItemSpriteExtra* makeButton(char const* title, float x, float y, float width,
                                      int tag, SEL_MenuHandler action) {
        auto sprite=ButtonSprite::create(title);
        sprite->setScale(std::min(.64f,width/sprite->getContentSize().width));
        auto item=CCMenuItemSpriteExtra::create(sprite,this,action);
        item->setTag(tag);
        item->setPosition({x,y});
        m_buttonMenu->addChild(item);
        return item;
    }
    void message(std::string text) {
        footer->setString(text.c_str());
        footer->limitLabelWidth(250.f,.39f,.16f);
    }
    void deferDraw(float) { redraw(); }
    void pinRow(CCObject* sender) {
        gdcc::togglePin(static_cast<CCNode*>(sender)->getTag());
        previousY=list->m_contentLayer->getPositionY();
        restoreScroll=true;
        scheduleOnce(schedule_selector(GDCCBrowser::deferDraw),0.f);
    }
    void addRow(Row const& row, int i, float y) {
        auto menu=CCMenu::create();
        menu->setContentSize({370.f,36.f});
        menu->setAnchorPoint({0.f,0.f});
        menu->setPosition({0.f,y});
        list->m_contentLayer->addChild(menu);
        bool people=tab==3;
        float width=people?370.f:323.f;
        auto bg=CCLayerColor::create(i%2?ccc4(26,46,66,255):ccc4(20,36,55,255),width,34.f);
        bg->ignoreAnchorPointForPosition(false);
        auto item=CCMenuItemSpriteExtra::create(bg,this,menu_selector(GDCCBrowser::pick));
        item->setPosition({width/2.f,18.f});
        item->setTag(row.id);
        menu->addChild(item);
        auto rank=label(bg,row.rank?"#"+std::to_string(row.rank):"-",24,17,42,.47f);
        rank->setColor(row.rank==1?ccc3(255,212,81):row.rank==2?ccc3(208,229,252):
            row.rank==3?ccc3(255,167,108):ccc3(128,192,236));
        float x=51;
        if(people) {
            int index=gdcc::flagIndex(row.country);
            if(index>=0) {
                if(auto flag=CCSprite::create("flags.png"_spr)) {
                    auto size=flag->getContentSize();
                    float w=size.width/16.f, h=size.height/18.f;
                    flag->setTextureRect(CCRect{w*(index%16),h*(index/16),w,h});
                    flag->setScale(20.f/w);
                    flag->setPosition({61.f,17.f});
                    bg->addChild(flag);
                    x+=26;
                }
            }
        }
        label(bg,gdcc::shortName(row.name),x,23,width-x-88,.44f,true);
        std::string sub;
        if(people) {
            sub=std::to_string(row.wins)+(row.wins==1?" win":" wins");
            if(row.best)sub+="  /  Best #"+std::to_string(row.best);
            if(!row.country.empty())sub+="  /  "+row.country;
        } else {
            if(!row.detail.empty())sub=gdcc::shortName(row.detail,18)+"  /  ";
            sub+="ID "+std::to_string(row.id);
        }
        label(bg,sub,x,9,width-x-88,.29f,true)->setColor({166,199,227});
        label(bg,row.points=="-"?"-":row.points+" pts",width-44,17,80,.4f)->setColor({126,245,196});
        if(!people) {
            bool saved=gdcc::pinned(row.id);
            auto cell=CCLayerColor::create(saved?ccc4(45,107,96,255):ccc4(36,57,81,255),45,34);
            cell->ignoreAnchorPointForPosition(false);
            label(cell,saved?"Unpin":"Pin",22.5f,17,39,.35f);
            auto button=CCMenuItemSpriteExtra::create(cell,this,menu_selector(GDCCBrowser::pinRow));
            button->setPosition({347.5f,18.f});
            button->setTag(row.id);
            menu->addChild(button);
        }
    }
    void redraw() {
        bool browsing=tab<3 || tab==6;
        for(int i=0;i<7;++i) {
            if(!tabs[i])continue;
            tabs[i]->setVisible(i==3 || i==4 || i==5 || browsing);
            bool active=(i==3?browsing:i==4?(tab==3 || tab==4):i==tab);
            static_cast<ButtonSprite*>(tabs[i]->getNormalImage())->setColor(
                active ? ccc3(255,255,255) : ccc3(152,174,197));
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
            summary->setPosition({tab==3?150.f:200.f,227.f});
            summary->setString(text.c_str());
            summary->limitLabelWidth(tab==5?345.f:232.f,.45f,.12f);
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
        float h=std::max(144.f,36.f*n);
        auto content=list->m_contentLayer;
        content->removeAllChildrenWithCleanup(true);
        content->setContentSize({370.f,h});
        for(int i=0;i<n;++i)addRow(rows[page*batch+i],i,h-36.f*(i+1));
        if(!count) {
            std::string empty=tab==5?"Tap Pin beside a level to save it":"No entries yet";
            if(!query.empty())empty="No matches";
            label(content,status.empty()?empty:status,185,72,340,.46f);
        }
        list->scrollToTop();
        if(restoreScroll) {
            content->setPosition({0.f,std::clamp(previousY,144.f-h,0.f)});
            restoreScroll=false;
        }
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
        orderLabel->setString(labels[index]);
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
        if(!Popup::init(400.f,285.f)) return false;
        auto backdrop=CCLayerColor::create(ccc4(9,20,36,246),382,269);
        backdrop->setPosition({9,8});
        m_mainLayer->addChild(backdrop,1);
        label(m_mainLayer,"GDCC",51,259,62,.52f)->setColor({126,245,196});
        auto select=menu_selector(GDCCBrowser::switchTab);
        tabs[3]=makeButton("Levels",134,259,85,3,select);
        tabs[4]=makeButton("Players",230,259,88,4,select);
        tabs[5]=makeButton("Pinned",329,259,87,5,select);
        tabs[6]=makeButton("All",53,227,65,6,select);
        tabs[0]=makeButton("Main",136,227,80,0,select);
        tabs[1]=makeButton("Extended",237,227,102,1,select);
        tabs[2]=makeButton("Legacy",340,227,82,2,select);
        summary=label(m_mainLayer,"GDCC",200,227,350,.47f);
        profileBack=makeButton("Back",50,227,61,4,select);
        website=makeButton("Web",350,227,61,0,menu_selector(GDCCBrowser::onlineProfile));
        auto bg=CCLayerColor::create(ccc4(38,83,93,255),96,24);
        bg->ignoreAnchorPointForPosition(false);
        label(bg,"Sort",22,12,32,.32f)->setColor({151,222,217});
        orderLabel=label(bg,"Rank",65,12,50,.36f);
        orderButton=CCMenuItemSpriteExtra::create(bg,this,menu_selector(GDCCBrowser::cycleOrder));
        orderButton->setPosition({333,227});
        m_buttonMenu->addChild(orderButton);
        input=TextInput::create(350.f,"Level, creator, ID or rank");
        input->setMaxCharCount(48);
        input->setScale(.75f);
        input->setPosition({148.f,195.f});
        m_mainLayer->addChild(input,3);
        input->setCallback([this](std::string const& value){query=value;page=0;redraw();});
        makeButton("Refresh",333,195,94,0,menu_selector(GDCCBrowser::refresh));
        list=ScrollLayer::create(CCSize{370.f,144.f});
        // Geode 6 defaults to a centered viewport. Use popup-local lower-left coordinates on both SDKs.
        list->setAnchorPoint({0.f,0.f});
        list->setPosition({15.f,32.f});
        m_mainLayer->addChild(list,2);
        previous=makeButton("Prev",47,17,57,-1,menu_selector(GDCCBrowser::changePage));
        next=makeButton("Next",353,17,57,1,menu_selector(GDCCBrowser::changePage));
        footer=label(m_mainLayer,"Loading...",200,17,240,.39f);
        load(0);
        redraw();
        return true;
    }
public:
    static void present() {
        auto dialog=new GDCCBrowser();
        if(!dialog->setupBrowser()) {delete dialog;return;}
        dialog->autorelease();
        dialog->show();
    }
};
}

class $modify(GDCCMainMenu,MenuLayer) {
    bool init() {
        if(!MenuLayer::init()) return false;
        auto menu=this->getChildByID("bottom-menu");
        if(!menu) {
            menu=CCMenu::create();
            menu->setPosition({CCDirector::sharedDirector()->getWinSize().width-30.f,32.f});
            this->addChild(menu,20);
        }
        auto icon=CCSprite::create("gdcc.png"_spr);
        if(!icon) icon=ButtonSprite::create("GDCC");
        icon->setScale(40.f/icon->getContentSize().width);
        auto button=CCMenuItemSpriteExtra::create(icon,this,menu_selector(GDCCMainMenu::openGDCC));
        button->setID("browse"_spr);
        menu->addChild(button);
        menu->updateLayout();
        return true;
    }
    void openGDCC(CCObject*) {GDCCBrowser::present();}
};
