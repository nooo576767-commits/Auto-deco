#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <set>
#include <cmath>

using namespace geode::prelude;

class $modify(DecorUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;

        auto menu = m_undoBtn->getParent();
        auto sprite = ButtonSprite::create("DECO");
        sprite->setScale(0.6f);
        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(DecorUI::onDecor)
        );
        menu->addChild(button);
        menu->updateLayout();
        return true;
    }

    void onDecor(CCObject*) {
        auto selected = this->getSelectedObjects();
        if (!selected || selected->count() == 0) {
            FLAlertLayer::create("Auto-Deco", "Select some blocks first!", "OK")->show();
            return;
        }

        auto cell = [](float x, float y) {
            return std::make_pair((int)std::floor(x / 30.f), (int)std::floor(y / 30.f));
        };

        std::set<std::pair<int, int>> blocks;
        for (auto obj : CCArrayExt<GameObject*>(selected)) {
            if (obj->m_objectType != GameObjectType::Solid) continue;
            blocks.insert(cell(obj->getPositionX(), obj->getPositionY()));
        }

        int topID = Mod::get()->getSettingValue<int64_t>("top-id");
        int bottomID = Mod::get()->getSettingValue<int64_t>("bottom-id");
        int spacing = Mod::get()->getSettingValue<int64_t>("spacing");

        std::string out;
        auto add = [&](int id, int cx, int cy) {
            // key 24 = z layer (3 = B1)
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