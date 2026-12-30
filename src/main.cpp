#include "pins.hpp"
#include "data.hpp"
#include "theme.hpp"
using namespace gdcc::ui;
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

class GDCCPanel final : public Panel {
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
    Face* pinFace=nullptr;
    void cancelRequests() override {lookup.cancel();}
    void updatePin() {
        bool saved=gdcc::pinned(levelID);
        pinFace->select(saved);
        pinFace->title->setString(saved?"Unpin":"Pin");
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
        if (!panel(344,235)) return false;
        levelID=id;
        auto mark=CCSprite::create("gdcc-wordmark.png"_spr);
        mark->setScale(50.f/mark->getContentSize().width);
        mark->setPosition({44,215});
        m_mainLayer->addChild(mark,2);
        label(m_mainLayer,"ID "+std::to_string(id),78,215,246,.47f,true)->setColor(mint);
        label(m_mainLayer,gdcc::printable(name)?gdcc::shortName(name,32):"Level details",
              172,182,306,.84f);
        status=label(m_mainLayer,"Checking placement...",172,157,298,.51f);
        status->setColor(mint);
        pinFace=face(makeButton("Pin",67,121,98,0,menu_selector(GDCCPanel::pin)));
        updatePin();
        makeButton("Copy ID",172,121,98,0,menu_selector(GDCCPanel::copyID));
        makeButton("Retry",277,121,98,0,menu_selector(GDCCPanel::retry));
        makeButton("Level",67,89,98,0,menu_selector(GDCCPanel::openLevel));
        makeButton("List",172,89,98,0,menu_selector(GDCCPanel::openList));
        makeButton("Players",277,89,98,0,menu_selector(GDCCPanel::openPlayers));
        makeButton("Submit record",172,53,308,0,menu_selector(GDCCPanel::submit),true);
        label(m_mainLayer,"Copies the level ID and opens GDCC",172,24,300,.45f)->setColor(muted);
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
        panel->reveal();
    }
};
}

class $modify(GDCCLevelInfo, LevelInfoLayer) {
    bool init(GJGameLevel* level, bool challenge) {
        if (!LevelInfoLayer::init(level, challenge)) return false;
        if (!level || level->m_levelID.value() <= 0) return true;
        auto sprite = Face::make(54,24);
        auto mark=CCSprite::create("gdcc-wordmark.png"_spr);
        mark->setScale(46.f/mark->getContentSize().width);
        mark->setPosition({27,12});
        sprite->addChild(mark,3);
        auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(GDCCLevelInfo::onGDCC));
        button->m_scaleMultiplier=.95f;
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
