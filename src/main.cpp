#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <set>
#include <vector>
#include <cmath>
#include <algorithm>
#include <functional>

using namespace geode::prelude;
using Cell = std::pair<int, int>;

static bool g_rods = true;
static bool g_chains = true;

// sides with a white line: top 1, right 2, bottom 4, left 8
static std::pair<int, int> pickTile(int mask) {
    int const tiles[6][2] = {{1, 15}, {2, 1}, {3, 9}, {5, 0}, {6, 11}, {7, 10}};
    for (auto& tile : tiles) {
        int sides = tile[1];
        for (int rot = 0; rot < 360; rot += 90) {
            if (sides == mask) return {tile[0], rot};
            sides = ((sides << 1) | (sides >> 3)) & 15;
        }
    }
    return {1, 0};
}

class DecoPopup : public geode::Popup {
protected:
    std::function<void(bool)> m_place;
    std::function<void()> m_undo;

    void text(char const* str, float x, float y) {
        auto label = CCLabelBMFont::create(str, "bigFont.fnt");
        label->setScale(0.45f);
        m_mainLayer->addChildAtPosition(label, Anchor::BottomLeft, {x, y});
    }

    void button(char const* str, float x, float y, std::function<void()> action) {
        auto sprite = ButtonSprite::create(str);
        sprite->setScale(0.65f);
        auto item = CCMenuItemExt::createSpriteExtra(sprite, [action](auto) { action(); });
        m_buttonMenu->addChildAtPosition(item, Anchor::BottomLeft, {x, y});
    }

    void toggle(bool& value, float y) {
        auto box = CCMenuItemExt::createTogglerWithStandardSprites(
            0.6f, [&value](CCMenuItemToggler* t) { value = !t->isToggled(); }
        );
        box->toggle(value);
        m_buttonMenu->addChildAtPosition(box, Anchor::BottomLeft, {190.f, y});
    }

    bool init(std::function<void(bool)> place, std::function<void()> undo) {
        if (!Popup::init(240.f, 200.f)) return false;
        m_place = place;
        m_undo = undo;
        this->setTitle("Auto-Deco");

        text("Style: Default", 120.f, 150.f);
        text("Rods", 90.f, 120.f);
        toggle(g_rods, 120.f);
        text("Chains", 90.f, 92.f);
        toggle(g_chains, 92.f);

        button("Preview", 70.f, 58.f, [this] {
            auto action = m_place;
            this->onClose(nullptr);
            action(true);
        });
        button("Undo", 170.f, 58.f, [this] { m_undo(); });
        button("Decorate", 120.f, 24.f, [this] {
            auto action = m_place;
            this->onClose(nullptr);
            action(false);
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
        std::vector<Ref<GameObject>> added;
        std::string originals;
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
        for (auto& obj : m_fields->added) {
            if (m_editorLayer->m_objects->containsObject(obj.data())) {
                m_editorLayer->removeObject(obj.data(), true);
            }
        }
        if (!m_fields->originals.empty()) {
            m_editorLayer->createObjectsFromString(m_fields->originals, true, false);
        }
        m_fields->added.clear();
        m_fields->originals.clear();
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
        std::set<Cell> blocks;
        std::set<Cell> solid;
        std::vector<Ref<GameObject>> old;
        std::string originals;
        std::string out;
        int layer = 0;

        if (selected) {
            for (auto obj : CCArrayExt<GameObject*>(selected)) {
                int id = obj->m_objectID;
                if (id != 467 && id != 1338 && id != 1339) continue;

                old.push_back(obj);
                originals += std::string(obj->getSaveString(m_editorLayer)) + ";";
                layer = obj->m_editorLayer;

                // editor positions sit 90 units above level positions
                float x = obj->getPositionX();
                float y = obj->getPositionY() - 90.f;

                if (id == 467) {
                    Cell cell = {(int)std::floor(x / 30.f), (int)std::floor(y / 30.f)};
                    blocks.insert(cell);
                    solid.insert(cell);
                    continue;
                }

                int w = id == 1339 ? 2 : 1;
                int h = 1;
                if (std::abs((int)std::round(obj->getRotation())) % 180 == 90) std::swap(w, h);
                int left = (int)std::floor((x - w * 15.f + 1.f) / 30.f);
                int bottom = (int)std::floor((y - h * 15.f + 1.f) / 30.f);
                for (int i = 0; i < w; i++) {
                    for (int j = 0; j < h; j++) solid.insert({left + i, bottom + j});
                }

                out += fmt::format(
                    "1,{},2,{},3,{},4,{},5,{},6,{},20,{};",
                    id == 1338 ? 1743 : 1744, x, y,
                    obj->m_isFlipX ? 1 : 0, obj->m_isFlipY ? 1 : 0,
                    obj->getRotation(), layer
                );
            }
        }

        if (old.empty()) {
            FLAlertLayer::create(
                "Auto-Deco", "Select plain outline blocks or slopes first!", "OK"
            )->show();
            return;
        }

        auto add = [&](int id, int x, int y, int rot, bool noTouch) {
            out += fmt::format(
                "1,{},2,{},3,{},6,{},20,{},121,{};",
                id, x * 30 + 15, y * 30 + 15, rot, layer, noTouch ? 1 : 0
            );
        };

        for (auto& cell : blocks) {
            int x = cell.first;
            int y = cell.second;
            int mask = 0;
            if (!solid.count({x, y + 1})) mask |= 1;
            if (!solid.count({x + 1, y})) mask |= 2;
            if (!solid.count({x, y - 1})) mask |= 4;
            if (!solid.count({x - 1, y})) mask |= 8;
            auto tile = pickTile(mask);
            add(tile.first, x, y, tile.second, false);

            if (g_chains && mask == 15 && y > 0) {
                out += fmt::format("1,41,2,{},3,{},20,{};", x * 30 + 15, y * 30 + 59, layer);
            }

            // rods on both ends of a flat top
            if (g_rods && (mask & 1)) {
                auto top = [&](int nx) {
                    return blocks.count({nx, y}) && !solid.count({nx, y + 1});
                };
                if (top(x - 1) != top(x + 1)) {
                    out += fmt::format("1,15,2,{},3,{},20,{};", x * 30 + 15, y * 30 + 51, layer);
                }
            }
        }

        // fill holes: flood from outside, whatever it can't reach is inside
        int minX = solid.begin()->first;
        int maxX = minX;
        int minY = solid.begin()->second;
        int maxY = minY;
        for (auto& cell : solid) {
            minX = std::min(minX, cell.first);
            maxX = std::max(maxX, cell.first);
            minY = std::min(minY, cell.second);
            maxY = std::max(maxY, cell.second);
        }
        int lowX = minX - 1;
        int highX = maxX + 1;
        int lowY = minY <= 0 ? 0 : minY - 1; // the ground counts as a wall
        int highY = maxY + 1;

        std::set<Cell> outside;
        std::vector<Cell> todo = {{highX, highY}};
        while (!todo.empty()) {
            Cell cell = todo.back();
            todo.pop_back();
            int x = cell.first;
            int y = cell.second;
            if (x < lowX || x > highX || y < lowY || y > highY) continue;
            if (solid.count(cell) || !outside.insert(cell).second) continue;
            todo.push_back({x + 1, y});
            todo.push_back({x - 1, y});
            todo.push_back({x, y + 1});
            todo.push_back({x, y - 1});
        }
        for (int x = minX; x <= maxX; x++) {
            for (int y = lowY; y <= maxY; y++) {
                if (!solid.count({x, y}) && !outside.count({x, y})) add(5, x, y, 0, true);
            }
        }

        this->deselectAll();
        for (auto& obj : old) m_editorLayer->removeObject(obj.data(), true);

        auto created = m_editorLayer->createObjectsFromString(out, true, false);
        m_fields->added.clear();
        m_fields->originals = originals;
        if (created) {
            for (auto obj : CCArrayExt<GameObject*>(created)) {
                m_fields->added.push_back(obj);
            }
        }
        if (preview) this->showConfirm();
    }
};
