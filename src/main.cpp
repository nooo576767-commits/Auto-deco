#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <set>
#include <vector>
#include <cmath>
#include <algorithm>
#include <functional>

using namespace geode::prelude;
using Cell = std::pair<int, int>;

static bool const NINE_LOCKED = true;

static int g_style = 0;
static int g_color = 0;
static bool g_rods = true;
static bool g_chains = true;
static bool g_inner = true;
static bool g_glow = true;

struct Color {
    char const* name;
    int r, g, b;
};

static Color const colors[] = {
    {"Red", 255, 30, 30},
    {"Blue", 40, 90, 255},
    {"Green", 40, 255, 80},
    {"Purple", 180, 50, 255},
    {"Cyan", 0, 230, 255},
    {"Orange", 255, 140, 0}
};

static std::pair<int, int> pickTile(int mask, bool nine) {
    int const tiles[6][3] = {
        {1, 467, 15}, {2, 468, 1}, {3, 469, 9},
        {5, 0, 0}, {6, 470, 11}, {7, 471, 10}
    };

    for (auto& tile : tiles) {
        int sides = tile[2];

        for (int rot = 0; rot < 360; rot += 90) {
            if (sides == mask)
                return {tile[nine ? 1 : 0], rot};

            sides = ((sides << 1) | (sides >> 3)) & 15;
        }
    }

    return {0, 0};
}

static std::pair<int, int> pickPlus(int links) {
    int const pieces[6][2] = {
        {644, 0}, {643, 1}, {645, 5},
        {739, 3}, {1075, 11}, {1076, 15}
    };

    for (auto& piece : pieces) {
        int sides = piece[1];

        for (int rot = 0; rot < 360; rot += 90) {
            if (sides == links)
                return {piece[0], rot};

            sides = ((sides << 1) | (sides >> 3)) & 15;
        }
    }

    return {644, 0};
}

static std::set<Cell> findHoles(std::set<Cell> const& solid) {
    std::set<Cell> holes;

    if (solid.empty())
        return holes;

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

    int lowY = minY <= 0 ? 0 : minY - 1;

    std::set<Cell> outside;
    std::vector<Cell> todo = {{maxX + 1, maxY + 1}};

    while (!todo.empty()) {
        Cell cell = todo.back();
        todo.pop_back();

        int x = cell.first;
        int y = cell.second;

        if (x < minX - 1 || x > maxX + 1 ||
            y < lowY || y > maxY + 1)
            continue;

        if (solid.count(cell) || !outside.insert(cell).second)
            continue;

        todo.push_back({x + 1, y});
        todo.push_back({x - 1, y});
        todo.push_back({x, y + 1});
        todo.push_back({x, y - 1});
    }

    for (int x = minX; x <= maxX; x++) {
        for (int y = lowY; y <= maxY; y++) {
            if (!solid.count({x, y}) && !outside.count({x, y}))
                holes.insert({x, y});
        }
    }

    return holes;
}

class DecoPopup : public geode::Popup {
protected:
    std::function<void(bool)> m_place;
    std::function<void()> m_undo;

    std::vector<CCNode*> m_defaultNodes;
    std::vector<CCNode*> m_nineNodes;

    std::vector<std::pair<CCMenuItemSpriteExtra*, CCSprite*>> m_locks;

    CCLabelBMFont* m_styleLabel = nullptr;
    CCLabelBMFont* m_colorLabel = nullptr;
    CCLayerColor* m_strike = nullptr;

    CCLabelBMFont* text(char const* str, float x, float y) {
        auto label = CCLabelBMFont::create(str, "bigFont.fnt");
        label->setScale(0.45f);

        m_mainLayer->addChildAtPosition(
            label, Anchor::BottomLeft, {x, y}
        );

        return label;
    }

    CCMenuItemSpriteExtra* button(
        char const* str,
        float x,
        float y,
        std::function<void()> action,
        bool lockable = false
    ) {
        auto sprite = ButtonSprite::create(str);
        sprite->setScale(0.6f);
        sprite->setCascadeColorEnabled(true);

        auto item = CCMenuItemExt::createSpriteExtra(
            sprite,
            [action](auto) { action(); }
        );

        m_buttonMenu->addChildAtPosition(
            item, Anchor::BottomLeft, {x, y}
        );

        if (lockable)
            m_locks.push_back({item, sprite});

        return item;
    }

    CCNode* toggle(bool& value, float y) {
        auto box = CCMenuItemExt::createTogglerWithStandardSprites(
            0.55f,
            [&value](CCMenuItemToggler* t) {
                value = !t->isToggled();
            }
        );

        box->toggle(value);

        m_buttonMenu->addChildAtPosition(
            box, Anchor::BottomLeft, {190.f, y}
        );

        return box;
    }

    void refresh() {
        bool locked = g_style == 1 && NINE_LOCKED;

        m_styleLabel->setString(
            g_style == 0 ? "Default" : "Nine Circles"
        );

        m_styleLabel->setColor(
            locked ? ccc3(120, 120, 120) : ccc3(255, 255, 255)
        );

        m_strike->setVisible(locked);

        for (auto& lock : m_locks) {
            lock.first->setEnabled(!locked);
            lock.second->setColor(
                locked ? ccc3(100, 100, 100) : ccc3(255, 255, 255)
            );
        }

        auto& color = colors[g_color];

        m_colorLabel->setString(color.name);
        m_colorLabel->setColor(ccc3(color.r, color.g, color.b));

        for (auto node : m_defaultNodes)
            node->setVisible(g_style == 0);

        for (auto node : m_nineNodes)
            node->setVisible(g_style == 1 && !NINE_LOCKED);
    }

    bool init(
        std::function<void(bool)> place,
        std::function<void()> undo
    ) {
        if (!Popup::init(240.f, 220.f))
            return false;

        m_place = place;
        m_undo = undo;

        this->setTitle("Auto-Deco");

        m_styleLabel = text("", 120.f, 170.f);

        m_strike = CCLayerColor::create(
            ccc4(200, 200, 200, 255), 110.f, 2.f
        );

        m_mainLayer->addChild(m_strike, 5);
        m_strike->setPosition({65.f, 169.f});

        auto swapStyle = [this] {
            g_style = 1 - g_style;
            refresh();
        };

        button("<", 30.f, 170.f, swapStyle);
        button(">", 210.f, 170.f, swapStyle);

        m_defaultNodes.push_back(text("Rods", 90.f, 140.f));
        m_defaultNodes.push_back(toggle(g_rods, 140.f));

        m_defaultNodes.push_back(text("Chains", 90.f, 114.f));
        m_defaultNodes.push_back(toggle(g_chains, 114.f));

        m_defaultNodes.push_back(text("Inner line", 90.f, 88.f));
        m_defaultNodes.push_back(toggle(g_inner, 88.f));

        m_nineNodes.push_back(text("Glow", 90.f, 140.f));
        m_nineNodes.push_back(toggle(g_glow, 140.f));

        m_colorLabel = text("", 120.f, 114.f);
        m_nineNodes.push_back(m_colorLabel);

        m_nineNodes.push_back(button("<", 45.f, 114.f, [this] {
            g_color = (g_color + 5) % 6;
            refresh();
        }));

        m_nineNodes.push_back(button(">", 195.f, 114.f, [this] {
            g_color = (g_color + 1) % 6;
            refresh();
        }));

        button("Preview", 70.f, 55.f, [this] {
            auto action = m_place;
            this->onClose(nullptr);
            action(true);
        }, true);

        button("Undo", 170.f, 55.f, [this] {
            m_undo();
        });

        button("Decorate", 120.f, 22.f, [this] {
            auto action = m_place;
            this->onClose(nullptr);
            action(false);
        }, true);

        refresh();
        return true;
    }

public:
    static DecoPopup* create(
        std::function<void(bool)> place,
        std::function<void()> undo
    ) {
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
        if (!EditorUI::init(layer))
            return false;

        float width = m_copyBtn->getScaledContentSize().width;

        auto square = CCSprite::create("GJ_button_01.png");
        auto spike = CCSprite::createWithSpriteFrameName(
            "spike_01_001.png"
        );

        auto size = square->getContentSize();

        spike->setScale(
            size.width * 0.6f / spike->getContentSize().width
        );

        spike->setPosition({
            size.width / 2,
            size.height / 2
        });

        square->addChild(spike);
        square->setScale(width / size.width);

        auto button = CCMenuItemSpriteExtra::create(
            square,
            this,
            menu_selector(DecorUI::onDeco)
        );

        // Updated RGB button positioning with Copy-button fallback.
        auto menu = CCMenu::create();

        CCNode* target = nullptr;

        if (auto buttons = this->getChildByID("editor-buttons-menu")) {
            target = buttons->getChildByID("hsv-button");
        }

        auto from = target
            ? target
            : static_cast<CCNode*>(m_copyBtn);

        auto world = from->getParent()->convertToWorldSpace(
            from->getPosition()
        );

        auto pos = this->convertToNodeSpace(world);

        float down = target ? 0.f : width * 3.54f;

        menu->setPosition({
            pos.x - width * 1.28f,
            pos.y - down
        });

        menu->addChild(button);
        this->addChild(menu, 10);

        return true;
    }

    void onDeco(CCObject*) {
        if (m_fields->confirm)
            return;

        DecoPopup::create(
            [this](bool preview) {
                this->place(preview);
            },
            [this] {
                this->undoDeco();
            }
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
            m_editorLayer->createObjectsFromString(
                m_fields->originals, true, false
            );
        }

        m_fields->added.clear();
        m_fields->originals.clear();
    }

    void closeConfirm() {
        if (m_fields->confirm)
            m_fields->confirm->removeFromParent();

        m_fields->confirm = nullptr;
    }

    void showConfirm() {
        auto menu = CCMenu::create();

        auto size = CCDirector::sharedDirector()->getWinSize();

        menu->setPosition({
            size.width / 2,
            size.height - 55.f
        });

        auto keep = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("Keep"),
            [this](auto) {
                this->closeConfirm();
            }
        );

        keep->setPosition({-45.f, 0.f});

        auto cancel = CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create("Cancel"),
            [this](auto) {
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
        bool nine = g_style == 1;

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

                if (id != 467 && id != 1338 && id != 1339)
                    continue;

                old.push_back(obj);

                originals += std::string(
                    obj->getSaveString(m_editorLayer)
                ) + ";";

                layer = obj->m_editorLayer;

                float x = obj->getPositionX();
                float y = obj->getPositionY() - 90.f;

                if (id == 467) {
                    Cell cell = {
                        (int)std::floor(x / 30.f),
                        (int)std::floor(y / 30.f)
                    };

                    blocks.insert(cell);
                    solid.insert(cell);
                    continue;
                }

                int w = id == 1339 ? 2 : 1;
                int h = 1;

                if (std::abs(
                    (int)std::round(obj->getRotation())
                ) % 180 == 90) {
                    std::swap(w, h);
                }

                int left = (int)std::floor(
                    (x - w * 15.f + 1.f) / 30.f
                );

                int bottom = (int)std::floor(
                    (y - h * 15.f + 1.f) / 30.f
                );

                for (int i = 0; i < w; i++) {
                    for (int j = 0; j < h; j++) {
                        solid.insert({left + i, bottom + j});
                    }
                }

                auto slope = [&](int newID, std::string const& extra) {
                    out += fmt::format(
                        "1,{},2,{},3,{},4,{},5,{},6,{},20,{}{};",
                        newID,
                        x,
                        y,
                        obj->m_isFlipX ? 1 : 0,
                        obj->m_isFlipY ? 1 : 0,
                        obj->getRotation(),
                        layer,
                        extra
                    );
                };

                if (nine) {
                    slope(id, ",24,5");

                    slope(
                        id == 1338 ? 349 : 351,
                        ",21,900,24,3,121,1"
                    );
                }
                else {
                    slope(
                        id == 1338 ? 1743 : 1744,
                        ""
                    );
                }
            }
        }

        if (old.empty()) {
            FLAlertLayer::create(
                "Auto-Deco",
                "Select plain outline blocks or slopes first!",
                "OK"
            )->show();

            return;
        }

        auto add = [&](
            int id,
            int x,
            int y,
            int rot,
            bool noTouch,
            std::string const& extra = ""
        ) {
            out += fmt::format(
                "1,{},2,{},3,{},6,{},20,{},121,{}{};",
                id,
                x * 30 + 15,
                y * 30 + 15,
                rot,
                layer,
                noTouch ? 1 : 0,
                extra
            );
        };

        std::set<Cell> holes;

        if (!nine)
            holes = findHoles(solid);

        if (!g_inner)
            solid.insert(holes.begin(), holes.end());

        for (auto& cell : holes) {
            add(5, cell.first, cell.second, 0, true);
        }

        for (auto& cell : blocks) {
            int x = cell.first;
            int y = cell.second;

            int mask = 0;

            if (!solid.count({x, y + 1}))
                mask |= 1;

            if (!solid.count({x + 1, y}))
                mask |= 2;

            if (!solid.count({x, y - 1}))
                mask |= 4;

            if (!solid.count({x - 1, y}))
                mask |= 8;

            auto tile = pickTile(mask, nine);

            if (nine) {
                if (tile.first == 468) {
                    float dx =
                        tile.second == 90 ? 14.25f :
                        tile.second == 270 ? -14.25f : 0.f;

                    float dy =
                        tile.second == 0 ? 14.25f :
                        tile.second == 180 ? -14.25f : 0.f;

                    out += fmt::format(
                        "1,468,2,{},3,{},6,{},20,{},24,5;",
                        x * 30 + 15 + dx,
                        y * 30 + 15 + dy,
                        tile.second,
                        layer
                    );
                }
                else if (tile.first != 0) {
                    add(
                        tile.first,
                        x,
                        y,
                        tile.second,
                        false,
                        ",24,5"
                    );
                }

                Cell const diagonals[4] = {
                    {x - 1, y + 1},
                    {x + 1, y + 1},
                    {x + 1, y - 1},
                    {x - 1, y - 1}
                };

                int const sides[4] = {9, 3, 6, 12};

                for (int i = 0; i < 4; i++) {
                    if ((mask & sides[i]) == 0 &&
                        !solid.count(diagonals[i])) {
                        add(
                            472,
                            x,
                            y,
                            i * 90,
                            true,
                            ",24,5"
                        );
                    }
                }

                auto plus = pickPlus(~mask & 15);

                add(
                    plus.first,
                    x,
                    y,
                    plus.second,
                    true,
                    ",21,900,24,3"
                );

                if (g_glow) {
                    auto glow = [&](int dx, int dy, int rot) {
                        out += fmt::format(
                            "1,503,2,{},3,{},6,{},20,{},21,900,24,1,121,1;",
                            x * 30 + 15 + dx,
                            y * 30 + 15 + dy,
                            rot,
                            layer
                        );
                    };

                    if (mask & 1)
                        glow(0, 24, 0);

                    if (mask & 2)
                        glow(24, 0, 90);

                    if ((mask & 4) && y > 0)
                        glow(0, -24, 180);

                    if (mask & 8)
                        glow(-24, 0, 270);
                }

                continue;
            }

            add(
                tile.first == 0 ? 5 : tile.first,
                x,
                y,
                tile.second,
                false
            );

            if (g_chains && mask == 15 && y > 0) {
                out += fmt::format(
                    "1,41,2,{},3,{},20,{};",
                    x * 30 + 15,
                    y * 30 + 59,
                    layer
                );
            }

            if (g_rods && (mask & 1)) {
                auto top = [&](int nx) {
                    return blocks.count({nx, y}) &&
                        !solid.count({nx, y + 1});
                };

                if (top(x - 1) != top(x + 1)) {
                    out += fmt::format(
                        "1,15,2,{},3,{},20,{};",
                        x * 30 + 15,
                        y * 30 + 51,
                        layer
                    );
                }
            }
        }

        if (nine) {
            std::vector<Ref<GameObject>> triggers;

            for (auto obj : CCArrayExt<GameObject*>(
                m_editorLayer->m_objects
            )) {
                if (obj->m_objectID == 899 &&
                    std::abs(obj->getPositionX() - 1.f) < 1.f &&
                    std::abs(obj->getPositionY() - 1095.f) < 1.f) {
                    triggers.push_back(obj);
                }
            }

            for (auto& obj : triggers) {
                originals += std::string(
                    obj->getSaveString(m_editorLayer)
                ) + ";";

                old.push_back(obj);
            }

            auto& color = colors[g_color];

            out += fmt::format(
                "1,899,2,1,3,1005,7,{},8,{},9,{},10,0,23,900,35,1;",
                color.r,
                color.g,
                color.b
            );
        }

        this->deselectAll();

        for (auto& obj : old) {
            m_editorLayer->removeObject(obj.data(), true);
        }

        auto created = m_editorLayer->createObjectsFromString(
            out, true, false
        );

        m_fields->added.clear();
        m_fields->originals = originals;

        if (created) {
            for (auto obj : CCArrayExt<GameObject*>(created)) {
                m_fields->added.push_back(obj);
            }
        }

        if (preview)
            this->showConfirm();
    }
};