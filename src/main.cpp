#include "pins.hpp"
#include "data.hpp"
#include <algorithm>
#include <utility>
#include <Geode/Geode.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/general.hpp>
#include <chrono>
#include <string>

using namespace geode::prelude;

namespace {
constexpr char site[] = "https://gdcc-sigma.vercel.app";

class GDCCPanel final : public geode::Popup {
    int levelID = 0;
    CCLabelBMFont* status = nullptr;
    geode::async::TaskHolder<web::WebResponse> lookup;

    void showStatus(std::string message) {
        status->setString(message.c_str());
        status->limitLabelWidth(298.f, .51f, .26f);
    }

    void receive(web::WebResponse response) {
        if (response.code() == 404) {
            showStatus("Unlisted - submissions welcome");
            return;
        }
        if (response.code() != 200) {
            showStatus("Offline - tap Retry");
            return;
        }
        auto result = response.json();
        if (!result) return showStatus("Unexpected response");
        auto const& row = result.unwrap();
        if (!row.isObject() || row["id"].asInt().unwrapOr(-1) != levelID)
            return showStatus("Could not verify level ID");
        if (row["archived"].asBool().unwrapOr(false))
            return showStatus("Archived");
        auto position = row["position"].asInt().unwrapOr(0);
        if (position <= 0) return showStatus("Currently unranked");
        auto points = row["points"].asString().unwrapOr(std::string{});
        if (row["points"].isNumber()) points = row["points"].dump();
        auto summary = std::string("#") + std::to_string(position);
        if (!points.empty() && points.size() <= 12 &&
            points.find_first_not_of("0123456789.") == std::string::npos)
            summary += "   /   " + points + " points";
        showStatus(summary);
    }

    void openList(CCObject*) { web::openLinkInBrowser(site); }
    void openPlayers(CCObject*) { web::openLinkInBrowser(std::string(site) + "/players"); }
    void openLevel(CCObject*) {
        web::openLinkInBrowser(std::string(site) + "/levels/" + std::to_string(levelID));
    }
    CCLabelBMFont* pinLabel=nullptr;
    void updatePin() {
        pinLabel->setString(gdcc::pinned(levelID)?"Unpin":"Pin");
        pinLabel->limitLabelWidth(70,.47f,.25f);
    }
    void pin(CCObject*) {
        gdcc::togglePin(levelID);
        updatePin();
    }
    void submit(CCObject*) {
        if(!clipboard::write(std::to_string(levelID))) {
            FLAlertLayer::create("Copy failed","Copy the ID manually, then use the GDCC website.","OK")->show();
            return;
        }
        web::openLinkInBrowser(std::string(site) + "/submit");
    }
    void copyID(CCObject*) {
        bool ok = clipboard::write(std::to_string(levelID));
        FLAlertLayer::create("GDCC", ok ? "Level ID copied." : "Could not copy ID.", "OK")->show();
    }
    void addAction(char const* text, float x, float y, SEL_MenuHandler selector) {
        auto sprite = ButtonSprite::create(text);
        sprite->setScale(std::min(.72f, 94.f / sprite->getContentSize().width));
        auto button = CCMenuItemSpriteExtra::create(sprite, this, selector);
        button->setPosition({x, y});
        m_buttonMenu->addChild(button);
    }
    void retry(CCObject*) {
        lookup.cancel();
        showStatus("Checking placement...");
        web::WebRequest request;
#ifdef GDCC_GEODE5
        request.timeout(std::chrono::seconds(10));
#else
        request.timeout(asp::Duration::fromSecs(10));
#endif
        lookup.spawn(request.get(std::string(site) + "/api/v1/levels/" + std::to_string(levelID)),
            [this](web::WebResponse response) { receive(std::move(response)); });
    }
    bool setupPanel(int id,std::string name) {
        if (!Popup::init(344.f,235.f)) return false;
        levelID=id;
        auto panel=CCLayerColor::create(ccc4(11,24,40,247),326,217);
        panel->setPosition({9,9});
        m_mainLayer->addChild(panel,1);
        auto caption=[&](std::string text,float y,float scale) {
            auto line=CCLabelBMFont::create(text.c_str(),"bigFont.fnt");
            line->limitLabelWidth(295,scale,.15f);
            line->setPosition({172.f,y});
            m_mainLayer->addChild(line,2);
            return line;
        };
        caption("GDCC    /    ID "+std::to_string(id),208,.36f)->setColor({144,196,237});
        caption(gdcc::printable(name)?gdcc::shortName(name,32):"Level details",181,.64f);
        status=caption("Checking placement...",154,.5f);
        status->setColor({117,240,203});
        auto bg=CCLayerColor::create(ccc4(38,89,93,255),82,27);
        bg->ignoreAnchorPointForPosition(false);
        pinLabel=CCLabelBMFont::create("Pin","bigFont.fnt");
        pinLabel->setPosition({41.f,13.5f});
        bg->addChild(pinLabel);
        updatePin();
        auto pinButton=CCMenuItemSpriteExtra::create(bg,this,menu_selector(GDCCPanel::pin));
        pinButton->setPosition({67.f,116.f});
        m_buttonMenu->addChild(pinButton);
        addAction("Copy ID",172,116,menu_selector(GDCCPanel::copyID));
        addAction("Retry",277,116,menu_selector(GDCCPanel::retry));
        addAction("Level",67,79,menu_selector(GDCCPanel::openLevel));
        addAction("List",172,79,menu_selector(GDCCPanel::openList));
        addAction("Players",277,79,menu_selector(GDCCPanel::openPlayers));
        addAction("Submit",77,39,menu_selector(GDCCPanel::submit));
        auto hint=caption("Copies ID and opens GDCC",39,.32f);
        hint->setPosition({227,39});
        hint->limitLabelWidth(183,.32f,.17f);
        hint->setColor({166,199,227});
        retry(nullptr);
        return true;
    }
public:
    static void present(int id,std::string name) {
        auto panel = new GDCCPanel();
        if (!panel->setupPanel(id,std::move(name))) {
            delete panel;
            return;
        }
        panel->autorelease();
        panel->show();
    }
};
}

class $modify(GDCCLevelInfo, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        if (!level || level->m_levelID.value() <= 0) return true;
        auto sprite = ButtonSprite::create("GDCC");
        sprite->setScale(.58f);
        auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(GDCCLevelInfo::onGDCC));
        button->setID("open-gdcc"_spr);
        auto menu = CCMenu::create();
        menu->setID("gdcc-menu"_spr);
        menu->setPosition({CCDirector::sharedDirector()->getWinSize().width - 81.f, 22.f});
        button->setPosition({0.f, 0.f});
        menu->addChild(button);
        this->addChild(menu, 20);
        return true;
    }
    void onGDCC(CCObject*) {
        if (m_level && m_level->m_levelID.value() > 0)
            GDCCPanel::present(m_level->m_levelID.value(),m_level->m_levelName.c_str());
    }
};
