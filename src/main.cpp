#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/modify/LevelSearchLayer.hpp>
#include <random>
using namespace geode::prelude;
using cocos2d::extension::CCScale9Sprite;

// rough first level ID of each year, 2013 to 2026
static const int YEARS[] = {128, 200000, 5000000, 17000000, 28000000, 40000000,
    47000000, 57000000, 66000000, 77000000, 87000000, 99000000, 114000000, 127000000};
static const ccColor3B COLORS[] = {{150, 50, 110}, {50, 80, 170}, {40, 130, 100}, {110, 60, 160}};
static int s_from = 0, s_to = 13, s_max = 0;

static int roll(int a, int b) {
    static std::mt19937 rng{std::random_device{}()};
    return std::uniform_int_distribution<int>(a, b)(rng);
}

static void sfx(char const* file) {
    FMODAudioEngine::sharedEngine()->playEffect(file);
}

static CCScale9Sprite* panel(float w, float h, ccColor3B color) {
    auto p = CCScale9Sprite::create("square02b_001.png");
    p->setContentSize({w, h});
    p->setColor(color);
    return p;
}
static std::vector<std::string> history() {
    return Mod::get()->getSavedValue<std::vector<std::string>>("history");
}

class HistoryPopup : public Popup {
    bool init() {
        if (!Popup::init(320.f, 270.f)) return false;
        this->setTitle("Tap to copy ID");
        auto list = history();
        for (int i = 0; i < static_cast<int>(list.size()); i++) {
            auto label = CCLabelBMFont::create(list[i].c_str(), "bigFont.fnt");
            label->limitLabelWidth(280.f, 0.45f, 0.1f);
            auto item = CCMenuItemSpriteExtra::create(label, this,
                menu_selector(HistoryPopup::onCopy));
            item->setTag(i);
            item->setPosition({160.f, 220.f - i * 22.f});
            m_buttonMenu->addChild(item);
        }
        return true;
    }
    void onCopy(CCObject* sender) {
        auto entry = history()[sender->getTag()];
        utils::clipboard::write(entry.substr(entry.rfind(' ') + 1));
        Notification::create("ID copied!")->show();
    }
public:
    static HistoryPopup* create() {
        auto ret = new HistoryPopup();
        if (ret->init()) { ret->autorelease(); return ret; }
        delete ret;
        return nullptr;
    }
};
class BoredomPopup : public Popup, public LevelManagerDelegate {
    CCNode* m_strip = nullptr;
    CCLabelBMFont* m_status = nullptr;
    CCMenuItemSpriteExtra* m_play = nullptr;
    ButtonSprite* m_labels[2] = {};
    Ref<GJGameLevel> m_found;
    int m_tries = 0, m_got = -1, m_center = 1;
    bool m_busy = false, m_waiting = false;

    int lowID() { return YEARS[s_from]; }
    int highID() { return s_to >= 13 ? std::max(s_max, YEARS[13] + 1) : YEARS[s_to + 1] - 1; }

    std::string yearText(int i) {
        return i == 0 ? fmt::format("From {}", 2013 + s_from) : fmt::format("To {}", 2013 + s_to);
    }

    void addCard(int index, std::string const& name, std::string const& sub) {
        auto card = panel(118.f, 76.f, COLORS[index % 4]);
        card->setPosition({index * 125.f, 0.f});
        auto title = CCLabelBMFont::create(name.c_str(), "bigFont.fnt");
        title->limitLabelWidth(105.f, 0.5f, 0.1f);
        title->setPosition({59.f, 50.f});
        card->addChild(title);
        auto info = CCLabelBMFont::create(sub.c_str(), "goldFont.fnt");
        info->limitLabelWidth(105.f, 0.45f, 0.1f);
        info->setPosition({59.f, 22.f});
        card->addChild(info);
        m_strip->addChild(card, 0, index);
    }

    // grows the middle card and clicks each time a new one reaches it
    void tick(float) {
        float offset = 200.f - m_strip->getPositionX();
        for (unsigned int i = 0; i < m_strip->getChildrenCount(); i++) {
            auto card = static_cast<CCNode*>(m_strip->getChildren()->objectAtIndex(i));
            float closeness = std::max(0.f, 1.f - std::abs(card->getPositionX() - offset) / 125.f);
            card->setScale(0.85f + 0.25f * closeness);
            card->setZOrder(closeness > 0.5f ? 1 : 0);
        }
        int center = static_cast<int>(offset / 125.f + 0.5f);
        if (center != m_center) {
            m_center = center;
            sfx("counter003.ogg");
        }
    }

    void onFilter(CCObject* sender) {
        if (m_busy) return;
        if (sender->getTag() == 0) { s_from = (s_from + 1) % 14; s_to = std::max(s_to, s_from); }
        else { s_to = (s_to + 1) % 14; s_from = std::min(s_from, s_to); }
        for (int i = 0; i < 2; i++) m_labels[i]->setString(yearText(i).c_str());
    }

    void request() {
        auto manager = GameLevelManager::get();
        manager->m_levelManagerDelegate = this;
        m_waiting = true;
        if (s_max == 0) {
            manager->getOnlineLevels(GJSearchObject::create(SearchType::Recent));
            return;
        }
        std::string ids = std::to_string(roll(lowID(), highID()));
        for (int i = 1; i < 100; i++) ids += "," + std::to_string(roll(lowID(), highID()));
        manager->getOnlineLevels(GJSearchObject::create(SearchType::Type19, ids));
    }

    void onSpin(CCObject*) {
        if (m_busy) return;
        m_busy = true;
        m_tries = 0;
        m_play->setVisible(false);
        m_status->setColor({255, 255, 255});
        m_status->setScale(0.5f);
        m_status->setString("Loading...");
        sfx("playSound_01.ogg");
        request();
    }

    void retry() {
        if (++m_tries < 5) return request();
        m_busy = false;
        m_status->setString(m_got < 0 ? "Server request failed. Wait a bit."
            : "No levels found. Spin again!");
    }

    void handle(CCArray* levels) {
        if (!m_waiting) return;
        m_waiting = false;
        m_got = levels ? levels->count() : 0;
        std::vector<GJGameLevel*> matches;
        bool gettingMax = s_max == 0;
        for (int i = 0; i < m_got; i++) {
            auto level = static_cast<GJGameLevel*>(levels->objectAtIndex(i));
            int id = level->m_levelID.value();
            if (gettingMax) s_max = std::max(s_max, id);
            else if (id >= lowID() && id <= highID()) matches.push_back(level);
        }
        if (gettingMax && s_max > 0) return request();
        if (matches.empty()) return retry();
        spinReel(matches);
    }

    void spinReel(std::vector<GJGameLevel*> const& matches) {
        int last = matches.size() - 1;
        m_found = matches[roll(0, last)];
        m_strip->removeAllChildren();
        for (int i = 0; i < 28; i++) {
            GJGameLevel* level = i == 24 ? m_found.data() : matches[roll(0, last)];
            addCard(i, std::string(level->m_levelName),
                fmt::format("ID {}", level->m_levelID.value()));
        }
        m_status->setString("Spinning...");
        m_center = 1;
        m_strip->setPosition({75.f, 145.f});
        m_strip->runAction(CCSequence::create(
            CCEaseOut::create(CCMoveTo::create(5.f, {200.f - 24 * 125.f, 145.f}), 3.f),
            CCCallFunc::create(this, callfunc_selector(BoredomPopup::landed)), nullptr));
    }

    void landed() {
        m_busy = false;
        sfx("highscoreGet02.ogg");
                auto list = history();
        list.insert(list.begin(), fmt::format("{} - ID {}",
            std::string(m_found->m_levelName), m_found->m_levelID.value()));
        if (list.size() > 10) list.pop_back();
        Mod::get()->setSavedValue("history", list);
        auto card = static_cast<CCScale9Sprite*>(m_strip->getChildByTag(24));
        card->setColor({220, 160, 20});
        auto wave = CCCircleWave::create(10.f, 140.f, 0.6f, false);
        wave->m_color = {255, 220, 80};
        wave->setPosition({200.f, 145.f});
        m_mainLayer->addChild(wave, 6);
        m_status->setString(fmt::format("You got: {}", std::string(m_found->m_levelName)).c_str());
        m_status->setColor({255, 220, 80});
        m_status->limitLabelWidth(360.f, 0.6f, 0.1f);
        m_play->setVisible(true);
    }
    void onHistory(CCObject*) { HistoryPopup::create()->show(); }
    void onPlay(CCObject*) {
        Ref<GJGameLevel> level = m_found;
        clearDelegate();
        CCDirector::get()->pushScene(
            CCTransitionFade::create(0.5f, LevelInfoLayer::scene(level, false)));
        Popup::onClose(nullptr);
    }

    void loadLevelsFinished(CCArray* levels, char const*) override { handle(levels); }
    void loadLevelsFinished(CCArray* levels, char const*, int) override { handle(levels); }
    void loadLevelsFailed(char const*) override { fail(); }
    void loadLevelsFailed(char const*, int) override { fail(); }
    void fail() {
        if (!m_waiting) return;
        m_waiting = false;
        m_got = -1;
        retry();
    }

    void clearDelegate() {
        auto manager = GameLevelManager::get();
        if (manager->m_levelManagerDelegate == this) manager->m_levelManagerDelegate = nullptr;
    }

    void onClose(CCObject* sender) override {
        clearDelegate();
        Popup::onClose(sender);
    }

    CCMenuItemSpriteExtra* button(CCSprite* sprite, float x, float y, SEL_MenuHandler handler) {
        auto item = CCMenuItemSpriteExtra::create(sprite, this, handler);
        item->setPosition({x, y});
        m_buttonMenu->addChild(item);
        return item;
    }

    bool init() {
        if (!Popup::init(400.f, 270.f)) return false;
        this->setTitle("Boredom Roulette");

        auto border = panel(386.f, 106.f, {255, 200, 50});
        border->setPosition({200.f, 145.f});
        m_mainLayer->addChild(border);
        auto back = panel(380.f, 100.f, {15, 20, 45});
        back->setPosition({200.f, 145.f});
        m_mainLayer->addChild(back);

        auto stencil = CCDrawNode::create();
        CCPoint box[] = {{14, 98}, {386, 98}, {386, 192}, {14, 192}};
        stencil->drawPolygon(box, 4, {1, 1, 1, 1}, 0.f, {0, 0, 0, 0});
        auto clip = CCClippingNode::create(stencil);
        m_mainLayer->addChild(clip);
        m_strip = CCNode::create();
        m_strip->setPosition({75.f, 145.f});
        clip->addChild(m_strip);
        for (int i = 0; i < 3; i++) addCard(i, "???", "Ready");

        auto arrows = CCDrawNode::create();
        CCPoint top[] = {{188, 202}, {212, 202}, {200, 187}};
        CCPoint bottom[] = {{188, 88}, {212, 88}, {200, 103}};
        arrows->drawPolygon(top, 3, {1, .8f, .2f, 1}, 1.f, {0, 0, 0, 1});
        arrows->drawPolygon(bottom, 3, {1, .8f, .2f, 1}, 1.f, {0, 0, 0, 1});
        m_mainLayer->addChild(arrows, 5);

        m_status = CCLabelBMFont::create("Press SPIN!", "bigFont.fnt");
        m_status->setScale(0.5f);
        m_status->setPosition({200.f, 70.f});
        m_mainLayer->addChild(m_status);

        for (int i = 0; i < 2; i++) {
            m_labels[i] = ButtonSprite::create(yearText(i).c_str());
            m_labels[i]->setScale(0.6f);
            button(m_labels[i], 140.f + i * 120.f, 220.f,
                menu_selector(BoredomPopup::onFilter))->setTag(i);
        }
        button(ButtonSprite::create("SPIN", "goldFont.fnt", "GJ_button_01.png", 1.f),
            120.f, 35.f, menu_selector(BoredomPopup::onSpin));
        m_play = button(ButtonSprite::create("Play Level", "goldFont.fnt", "GJ_button_02.png", 1.f),
            280.f, 35.f, menu_selector(BoredomPopup::onPlay));
        m_play->setVisible(false);
        auto historySprite = ButtonSprite::create("History");
        historySprite->setScale(0.45f);
        button(historySprite, 350.f, 220.f, menu_selector(BoredomPopup::onHistory));
        this->schedule(schedule_selector(BoredomPopup::tick));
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

class $modify(BoredomSearchLayer, LevelSearchLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriorityAfterPost("LevelSearchLayer::init", "geode.node-ids");
    }
    bool init(int type) {
        if (!LevelSearchLayer::init(type)) return false;
        auto quick = this->getChildByID("quick-search-menu");
        auto back = this->getChildByID("quick-search-bg");
        if (!quick || !back) return true;

        auto boredom = CCMenuItemSpriteExtra::create(ButtonSprite::create("Boredom Roulette"),
            this, menu_selector(BoredomSearchLayer::onBoredom));
        auto page = CCMenu::createWithItem(boredom);
        page->setPosition(back->getPosition());
        page->setVisible(false);
        page->setID("boredom-page"_spr);
        this->addChild(page, 5);

        auto arrow = CCSprite::createWithSpriteFrameName("GJ_arrow_03_001.png");
        arrow->setFlipX(true);
        arrow->setScale(0.55f);
        auto next = CCMenuItemSpriteExtra::create(arrow, this,
            menu_selector(BoredomSearchLayer::onPage));
        auto arrows = CCMenu::createWithItem(next);
        float half = back->getContentSize().width * back->getScaleX() / 2;
        arrows->setPosition({back->getPositionX() + half + 16.f, back->getPositionY()});
        this->addChild(arrows, 5);
        return true;
    }
    void onPage(CCObject*) {
        auto quick = this->getChildByID("quick-search-menu");
        auto page = this->getChildByID("boredom-page"_spr);
        bool showMine = !page->isVisible();
        page->setVisible(showMine);
        quick->setVisible(!showMine);
    }
    void onBoredom(CCObject*) { BoredomPopup::create()->show(); }
};
