#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/modify/CreatorLayer.hpp>
#include <random>
using namespace geode::prelude;

// rough first level ID of each year, 2013 to 2026
static const int YEARS[] = {128, 200000, 5000000, 17000000, 28000000, 40000000,
    47000000, 57000000, 66000000, 77000000, 87000000, 99000000, 114000000, 127000000};
static int s_rating = 0, s_likes = 0, s_from = 0, s_to = 13, s_max = 0;

static int roll(int a, int b) {
    static std::mt19937 rng{std::random_device{}()};
    return std::uniform_int_distribution<int>(a, b)(rng);
}

class BoredomPopup : public Popup, public LevelManagerDelegate {
    CCDrawNode* m_wheel = nullptr;
    CCLabelBMFont* m_status = nullptr;
    ButtonSprite* m_labels[4] = {};
    Ref<GJGameLevel> m_found;
    int m_tries = 0;
    int m_got = -1;
    bool m_busy = false;

    int lowID() { return YEARS[s_from]; }
    int highID() { return s_to >= 13 ? std::max(s_max, YEARS[13] + 1) : YEARS[s_to + 1] - 1; }

    std::string labelFor(int i) {
        const char* r[] = {"Any rating", "Rated", "Unrated"};
        const char* l[] = {"Any likes", "Liked", "Disliked"};
        if (i == 0) return r[s_rating];
        if (i == 1) return l[s_likes];
        if (i == 2) return fmt::format("From {}", 2013 + s_from);
        return fmt::format("To {}", 2013 + s_to);
    }

    void onFilter(CCObject* sender) {
        if (m_busy) return;
        int i = sender->getTag();
        if (i == 0) s_rating = (s_rating + 1) % 3;
        if (i == 1) s_likes = (s_likes + 1) % 3;
        if (i == 2) { s_from = (s_from + 1) % 14; s_to = std::max(s_to, s_from); }
        if (i == 3) { s_to = (s_to + 1) % 14; s_from = std::min(s_from, s_to); }
        for (int j = 0; j < 4; j++) m_labels[j]->setString(labelFor(j).c_str());
    }

    void request() {
        auto manager = GameLevelManager::get();
        manager->m_levelManagerDelegate = this;
        GJSearchObject* search;
        if (s_max == 0) {
            search = GJSearchObject::create(SearchType::Recent);
        } else if (s_rating == 1) {
            search = GJSearchObject::create(SearchType::Awarded);
            search->m_page = roll(0, 999);
        } else {
            std::string ids = std::to_string(roll(lowID(), highID()));
            for (int i = 1; i < 100; i++) ids += "," + std::to_string(roll(lowID(), highID()));
            search = GJSearchObject::create(SearchType::Type19, ids);
        }
        manager->getOnlineLevels(search);
    }

    void onSpin(CCObject*) {
        if (m_busy) return;
        m_busy = true;
        m_tries = 0;
        m_status->setString("Spinning...");
        m_wheel->runAction(CCRepeatForever::create(CCRotateBy::create(0.6f, 360.f)));
        request();
    }

    void stop(char const* text) {
        m_busy = false;
        m_wheel->stopAllActions();
        m_status->setString(text);
    }

    void retry() {
        if (++m_tries < 5) request();
        else stop(m_got < 0 ? "Server request failed. Wait a bit."
             : fmt::format("Got {} levels, none matched.", m_got).c_str());
    }

    void handle(CCArray* levels) {m_got = levels ? levels->count() : 0;
        if (!m_busy) return;
        std::vector<GJGameLevel*> matches;
        bool gettingMax = s_max == 0;
        for (unsigned int i = 0; levels && i < levels->count(); i++) {
            auto level = static_cast<GJGameLevel*>(levels->objectAtIndex(i));
            int id = level->m_levelID.value();
            if (gettingMax) { s_max = std::max(s_max, id); continue; }
            bool rated = level->m_stars.value() > 0;
            if (s_rating == 2 && rated) continue;
            if (s_likes == 1 && level->m_likes <= 0) continue;
            if (s_likes == 2 && level->m_likes >= 0) continue;
            if (id < lowID() || id > highID()) continue;
            matches.push_back(level);
        }
        if (gettingMax && s_max > 0) return request();
        if (matches.empty()) return retry();
        m_found = matches[roll(0, matches.size() - 1)];
        m_status->setString(m_found->m_levelName.c_str());
        this->runAction(CCSequence::create(CCDelayTime::create(1.5f),
            CCCallFunc::create(this, callfunc_selector(BoredomPopup::openLevel)), nullptr));
    }

    void openLevel() {
        Ref<GJGameLevel> level = m_found;
        stop("");
        GameLevelManager::get()->m_levelManagerDelegate = nullptr;
        CCDirector::get()->pushScene(
            CCTransitionFade::create(0.5f, LevelInfoLayer::scene(level, false)));
        Popup::onClose(nullptr);
    }

    void loadLevelsFinished(CCArray* levels, char const*) override { handle(levels); }
    void loadLevelsFinished(CCArray* levels, char const*, int) override { handle(levels); }
    void loadLevelsFailed(char const*) override { if (m_busy) retry(); }
    void loadLevelsFailed(char const*, int) override { if (m_busy) retry(); }

    void onClose(CCObject* sender) override {
        auto manager = GameLevelManager::get();
        if (manager->m_levelManagerDelegate == this) manager->m_levelManagerDelegate = nullptr;
        Popup::onClose(sender);
    }

    bool init() {
        if (!Popup::init(400.f, 260.f)) return false;
        this->setTitle("Boredom Tab");

        m_wheel = CCDrawNode::create();
        const ccColor4F colors[] = {{1, .3f, .3f, 1}, {1, .8f, .2f, 1}, {.3f, .9f, .4f, 1}, {.3f, .6f, 1, 1}};
        for (int i = 0; i < 8; i++) {
            float a = i * 0.785398f, b = a + 0.785398f;
            CCPoint points[] = {{0, 0}, {60 * cosf(a), 60 * sinf(a)}, {60 * cosf(b), 60 * sinf(b)}};
            m_wheel->drawPolygon(points, 3, colors[i % 4], 1.f, {0, 0, 0, 1});
        }
        m_wheel->setPosition({120.f, 140.f});
        m_mainLayer->addChild(m_wheel);

        for (int i = 0; i < 4; i++) {
            m_labels[i] = ButtonSprite::create(labelFor(i).c_str());
            m_labels[i]->setScale(0.65f);
            auto item = CCMenuItemSpriteExtra::create(m_labels[i], this,
                menu_selector(BoredomPopup::onFilter));
            item->setTag(i);
            item->setPosition({290.f, 195.f - i * 35.f});
            m_buttonMenu->addChild(item);
        }

        auto spin = CCMenuItemSpriteExtra::create(ButtonSprite::create("SPIN"),
            this, menu_selector(BoredomPopup::onSpin));
        spin->setPosition({120.f, 50.f});
        m_buttonMenu->addChild(spin);

        m_status = CCLabelBMFont::create("", "bigFont.fnt");
        m_status->setScale(0.4f);
        m_status->setPosition({200.f, 20.f});
        m_mainLayer->addChild(m_status);
        return true;
    }
public:
    static BoredomPopup* create() {
        auto ret = new BoredomPopup();
        if (ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};

class $modify(BoredomCreatorLayer, CreatorLayer) {
    bool init() {
        if (!CreatorLayer::init()) return false;
        auto button = CCMenuItemSpriteExtra::create(ButtonSprite::create("Boredom"),
            this, menu_selector(BoredomCreatorLayer::onBoredom));
        auto menu = CCMenu::createWithItem(button);
        auto size = CCDirector::get()->getWinSize();
        menu->setPosition({size.width / 2, size.height - 20.f});
        this->addChild(menu, 10);
        return true;
    }
    void onBoredom(CCObject*) { BoredomPopup::create()->show(); }
};
