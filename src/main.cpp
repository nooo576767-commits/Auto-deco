
#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <set>
#include <cmath>

using namespace geode::prelude;

class $modify(DecorUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;

        auto sprite = ButtonSprite::create(
            "Deco", 30, true, "bigFont.fnt", "GJ_button_01.png", 30.f, 0.5f
        );
        sprite->setScale(m_copyBtn->getScaledContentSize().width / sprite->getContentSize().width);

        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(DecorUI::onDecor)
        );
        auto menu = CCMenu::create();

        // sit just left of the Copy button
        auto world = m_copyBtn->getParent()->convertToWorldSpace(m_copyBtn->getPosition());
        auto pos = this->convertToNodeSpace(world);
        menu->setPosition({pos.x - 38.f, pos.y});

        menu->addChild(button);
        this->addChild(menu, 10);
        return true;
    }

    void onDecor(CCObject*) {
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
        int spacing = Mod::get()->getSettingValue<int64_t>("spacing");

        std::string out;
        auto add = [&](int id, int cx, int cy) {
            out += fmt::format("1,{},2,{},3,{},24,3;", id, cx * 30 + 15, cy * 30 + 15);
        };

        for (auto [x, y] : blocks) {
            if (x % spacing != 0) continue;
            if (!blocks.count({x, y + 1})) add(topID, x, y + 1);
            if (!blocks.count({x, y - 1}) && y > 0) add(bottomID, x, y - 1);
        }

        if (out.empty()) {
            FLAlertLayer::create("Auto-Deco", "No solid block edges found.", "OK")->show();
            return;
        }

        m_editorLayer->createObjectsFromString(out, false, false);
    }
};
