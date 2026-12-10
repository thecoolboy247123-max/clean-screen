#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

using namespace geode::prelude;

static bool g_hidden = false;

// is this part of Antic's Counter? (checks node ID and font file)
static bool isCounter(CCNode* node) {
    if (std::string_view(node->getID()).find("antics-counter") != std::string_view::npos) return true;
    if (auto label = typeinfo_cast<CCLabelBMFont*>(node)) {
        auto font = label->getFntFile();
        return font && std::string_view(font).find("antics-counter") != std::string_view::npos;
    }
    return false;
}

static bool hasCounter(CCNode* node) {
    if (isCounter(node)) return true;
    for (auto child : CCArrayExt<CCNode*>(node->getChildren())) {
        if (hasCounter(child)) return true;
    }
    return false;
}

class $modify(CleanPlayLayer, PlayLayer) {
    struct Fields {
        // only the things WE hid, so we don't reveal stuff the game had off
        std::vector<Ref<CCNode>> hidden;
    };

    // run after other mods, so labels they update get hidden too
    static void onModify(auto& self) {
        (void)self.setHookPriorityPost("PlayLayer::postUpdate", Priority::Late);
    }

    void hideNode(CCNode* node) {
        if (!node || !node->isVisible()) return;
        node->setVisible(false);
        m_fields->hidden.push_back(node);
    }

    // hide a node, but keep the counter visible if it's inside
    void hideExceptCounter(CCNode* node) {
        if (!node || isCounter(node)) return;
        if (!hasCounter(node)) return hideNode(node);
        for (auto child : CCArrayExt<CCNode*>(node->getChildren())) {
            hideExceptCounter(child);
        }
    }

    // search the whole screen, but leave the level itself and popups alone
    void hideText(CCNode* node) {
        if (!node || node == m_objectLayer || typeinfo_cast<CCBlockLayer*>(node) || isCounter(node)) return;
        if (typeinfo_cast<CCLabelBMFont*>(node) || typeinfo_cast<CCLabelTTF*>(node) || typeinfo_cast<CCMenu*>(node)) {
            hideExceptCounter(node);
            return;
        }
        for (auto child : CCArrayExt<CCNode*>(node->getChildren())) {
            hideText(child);
        }
    }

    void applyClean() {
        if (!g_hidden) {
            for (auto& node : m_fields->hidden) node->setVisible(true);
            m_fields->hidden.clear();
            return;
        }
        hideExceptCounter(m_uiLayer);
        hideNode(m_progressBar);
        hideNode(m_percentageLabel);
        hideNode(m_attemptLabel);
        // labels from other mods (like Mega Hack) can be nested anywhere
        // stop searching once you beat the level, so the end texts show
        if (!m_hasCompletedLevel) hideText(CCDirector::get()->getRunningScene());
        if (Mod::get()->getSettingValue<bool>("hide-player")) {
            hideNode(m_player1);
            hideNode(m_player2);
        }
    }

    // re-apply every frame, because the game can turn things back on
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        this->applyClean();
    }
};

static void toggleClean() {
    g_hidden = !g_hidden;
    if (auto pl = PlayLayer::get()) {
        static_cast<CleanPlayLayer*>(pl)->applyClean();
    }
}

// fixed width, so ON and OFF are exactly the same size
static CCNode* makeToggleSprite(char const* text) {
    auto sprite = ButtonSprite::create(text, 140, true, "bigFont.fnt", "GJ_button_01.png", 30.f, 0.6f);
    sprite->setScale(0.5f);
    return sprite;
}

// on/off button in the pause menu
class $modify(CleanPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        // a toggler swaps between two sprites without moving
        auto button = CCMenuItemToggler::create(
            makeToggleSprite("Hide UI: OFF"), makeToggleSprite("Hide UI: ON"),
            this, menu_selector(CleanPauseLayer::onClean)
        );
        button->toggle(g_hidden);

        // join the pause menu's button column so we don't overlap other mods
        if (auto menu = this->getChildByID("right-button-menu")) {
            menu->addChild(button);
            menu->updateLayout();
        } else {
            auto fallback = CCMenu::create();
            fallback->addChild(button);
            fallback->setPosition({ 45.f, 20.f });
            this->addChild(fallback, 10);
        }
    }

    void onClean(CCObject*) {
        toggleClean();
    }
};

$execute {
    listenForKeybindSettingPresses("toggle-key", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat) toggleClean();
    });
}
