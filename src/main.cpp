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
            showStatus("Offline - reopen to retry");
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
    void submit(CCObject*) {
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
    bool setupPanel(int id) {
        if (!Popup::init(334.f, 198.f)) return false;
        levelID = id;
        setTitle("GDCC");
        auto caption = CCLabelBMFont::create(("Level ID: " + std::to_string(id)).c_str(), "bigFont.fnt");
        caption->setScale(.39f);
        caption->setPosition({167.f, 145.f});
        m_mainLayer->addChild(caption, 2);
        status = CCLabelBMFont::create("Checking placement...", "bigFont.fnt");
        status->setPosition({167.f, 118.f});
        status->setScale(.49f);
        status->setColor({117, 240, 203});
        m_mainLayer->addChild(status, 2);
        addAction("Copy ID", 65.f, 75.f, menu_selector(GDCCPanel::copyID));
        addAction("Submit", 167.f, 75.f, menu_selector(GDCCPanel::submit));
        addAction("Level", 269.f, 75.f, menu_selector(GDCCPanel::openLevel));
        addAction("List", 115.f, 33.f, menu_selector(GDCCPanel::openList));
        addAction("Players", 219.f, 33.f, menu_selector(GDCCPanel::openPlayers));
        web::WebRequest request;
#ifdef GDCC_GEODE5
        request.timeout(std::chrono::seconds(10));
#else
        request.timeout(asp::Duration::fromSecs(10));
#endif
        lookup.spawn(request.get(std::string(site) + "/api/v1/levels/" + std::to_string(id)),
            [this](web::WebResponse response) { receive(std::move(response)); });
        return true;
    }
public:
    static void present(int id) {
        auto panel = new GDCCPanel();
        if (!panel->setupPanel(id)) {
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
            GDCCPanel::present(m_level->m_levelID.value());
    }
};
