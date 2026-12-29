#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <set>
#include <cmath>
#include <functional>

using namespace geode::prelude;

static bool g_top = true;
static bool g_bottom = true;
static int g_spacing = 1;

class DecoPopup : public geode::Popup {
protected:
    std::function<void(bool)> m_place;
    std::function<void()> m_undo;

    void put(CCNode* node, float x, float y) {
        m_buttonMenu->addChildAtPosition(node, Anchor::BottomLeft, {x, y});
    }

    void text(char const* str, float x, float y) {
        auto label = CCLabelBMFont::create(str, "bigFont.fnt");
        label->setScale(0.45f);
        m_mainLayer->addChildAtPosition(label, Anchor::BottomLeft, {x, y});
    }

    void button(char const* str, float x, float y, std::function<void()> action) {
        auto sprite = ButtonSprite::create(str);
        sprite->setScale(0.65f);
        put(CCMenuItemExt::createSpriteExtra(sprite, [action](auto) { action(); }), x, y);
    }

    void toggle(bool& value, float y) {
        auto box = CCMenuItemExt::createTogglerWithStandardSprites(
            0.6f, [&value](CCMenuItemToggler* t) { value = !t->isToggled(); }
        );
        box->toggle(value);
        put(box, 190.f, y);
    }

    bool init(std::function<void(bool)> place, std::function<void()> undo) {
        if (!Popup::init(240.f, 230.f)) return false;
        m_place = place;
        m_undo = undo;
        this->setTitle("Auto-Deco");

        text("Style: Default", 120.f, 180.f);
        text("Top spikes", 90.f, 150.f);
        toggle(g_top, 150.f);
        text("Bottom chains", 90.f, 122.f);
        toggle(g_bottom, 122.f);

        auto count = CCLabelBMFont::create(
            fmt::format("Spacing: {}", g_spacing).c_str(), "bigFont.fnt"
        );
        count->setScale(0.45f);
        m_mainLayer->addChildAtPosition(count, Anchor::BottomLeft, {120.f, 92.f});

        auto change = [count](int amount) {
            g_spacing = std::clamp(g_spacing + amount, 1, 10);
            count->setString(fmt::format("Spacing: {}", g_spacing).c_str());
        };
        button("-", 40.f, 92.f, [change] { change(-1); });
        button("+", 200.f, 92.f, [change] { change(1); });

        button("Preview", 70.f, 58.f, [this] {
            auto place = m_place;
            this->onClose(nullptr);
            place(true);
        });
        button("Undo", 170.f, 58.f, [this] { m_undo(); });
        button("Decorate", 120.f, 24.f, [this] {
            auto place = m_place;
            this->onClose(nullptr);
            place(false);
        });
        return true;
    }

public:
    static DecoPopup* create(std::function<void(bool)> place, std::function<void()> undo) {
        auto ret = new DecoPopup();
        if (ret->init(place, undo)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

class $modify(DecorUI, EditorUI) {
    struct Fields {
        std::vector<Ref<GameObject>> last;
        CCMenu* confirm = nullptr;
    };

    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;

        auto sprite = ButtonSprite::create(
            "Deco", 30, true, "bigFont.fnt", "GJ_button_01.png", 30.f, 0.5f
        );
        sprite->setScale(m_copyBtn->getScaledContentSize().width / sprite->getContentSize().width);

        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(DecorUI::onDeco)
        );
        auto menu = CCMenu::create();
        auto world = m_copyBtn->getParent()->convertToWorldSpace(m_copyBtn->getPosition());
        auto pos = this->convertToNodeSpace(world);
        menu->setPosition({pos.x - 38.f, pos.y});
        menu->addChild(button);
        this->addChild(menu, 10);
        return true;
    }

    void onDeco(CCObject*) {
        if (m_fields->confirm) return;
        DecoPopup::create(
            [this](bool preview) { this->place(preview); },
            [this] { this->undoDeco(); }
        )->show();
    }

    void undoDeco() {
        this->deselectAll();
        for (auto& obj : m_fields->last) {
            if (m_editorLayer->m_objects->containsObject(obj.data())) {
                m_editorLayer->removeObject(obj.data(), true);
            }
        }
        m_fields->last.clear();
    }

    void closeConfirm() {
        if (m_fields->confirm) m_fields->confirm->removeFromParent();
        m_fields->confirm = nullptr;
    }

    void showConfirm() {
        auto menu = CCMenu::create();
        auto size = CCDirector::sharedDirector()->getWinSize();
        menu->setPosition({size.width / 2, size.height - 55.f});

        auto keep = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("Keep"), [this](auto) { this->closeConfirm(); }
        );
        keep->setPosition({-45.f, 0.f});
        auto cancel = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("Cancel"), [this](auto) {
                this->undoDeco();
                this->closeConfirm();
            }
        );
        cancel->setPosition({45.f, 0.f});

        menu->addChild(keep);
        menu->addChild(cancel);
        this->addChild(menu, 20);
        m_fields->confirm = menu;
    }

    void place(bool preview) {
        auto selected = this->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            FLAlertLayer::create("Auto-Deco", "Select some blocks first!", "OK")->show();
            return;
        }

        std::set<std::pair<int, int>> blocks;
        for (auto obj : CCArrayExt<GameObject*>(selected)) {
            if (obj->m_objectType != GameObjectType::Solid) continue;
            // editor positions sit 90 units above level positions
            blocks.insert({
                (int)std::floor(obj->getPositionX() / 30.f),
                (int)std::floor((obj->getPositionY() - 90.f) / 30.f)
            });
        }

        int topID = Mod::get()->getSettingValue<int64_t>("top-id");
        int bottomID = Mod::get()->getSettingValue<int64_t>("bottom-id");

        std::string out;
        auto add = [&](int id, int cx, int cy) {
            out += fmt::format("1,{},2,{},3,{},24,3;", id, cx * 30 + 15, cy * 30 + 15);
        };

        for (auto [x, y] : blocks) {
            if (x % g_spacing != 0) continue;
            if (g_top && !blocks.count({x, y + 1})) add(topID, x, y + 1);
            if (g_bottom && y > 0 && !blocks.count({x, y - 1})) add(bottomID, x, y - 1);
        }

        if (out.empty()) {
            FLAlertLayer::create("Auto-Deco", "Nothing to place with these options.", "OK")->show();
            return;
        }

        auto created = m_editorLayer->createObjectsFromString(out, true, false);
        m_fields->last.clear();
        if (created) {
            for (auto obj : CCArrayExt<GameObject*>(created)) {
                m_fields->last.push_back(obj);
            }
        }
        if (preview) this->showConfirm();
    }
};
