#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>

#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "Planner.hpp"

using namespace geode::prelude;

namespace {

constexpr float GROUND_OFFSET = 90.f;

int setting(char const* key) {
    return Mod::get()->getSettingValue<int>(key);
}

autodeco::Options readOptions() {
    autodeco::Options opt;
    opt.palette = autodeco::paletteByName(Mod::get()->getSettingValue<std::string>("style"));

    auto overrideId = [](char const* key, int& target) {
        int val = setting(key);
        if (val > 0) target = val;
    };
    overrideId("fill-id", opt.palette.fillId);
    overrideId("shadow-id", opt.palette.shadowId);
    overrideId("highlight-id", opt.palette.highlightId);
    overrideId("backdrop-id", opt.palette.barId);

    opt.fill = Mod::get()->getSettingValue<bool>("fill");
    opt.shadow = Mod::get()->getSettingValue<bool>("shadow");
    opt.highlight = Mod::get()->getSettingValue<bool>("highlight");
    opt.backdrop = Mod::get()->getSettingValue<bool>("backdrop");
    opt.density = setting("density");
    opt.seed = setting("seed");
    opt.maxObjects = setting("max-objects");
    return opt;
}

std::string objectString(autodeco::Piece const& p) {
    int color = 0, zLayer = 0, zOrder = 0;
    switch (p.role) {
        case autodeco::Role::Backdrop:
            color = setting("backdrop-color");
            zLayer = -3; // B4
            zOrder = 0;
            break;
        case autodeco::Role::Shadow:
            color = setting("shadow-color");
            zLayer = 2;  // B2
            zOrder = 0;
            break;
        case autodeco::Role::Fill:
            color = setting("fill-color");
            zLayer = 3;  // B1
            zOrder = 0;
            break;
        case autodeco::Role::Highlight:
            color = setting("highlight-color");
            zLayer = 5;  // T1
            zOrder = 2;
            break;
    }

    // 1 id, 2 x, 3 y, 6 rot, 20 editor layer, 21 color, 24 zLayer, 25 zOrder,
    // 64 don't fade, 67 don't enter, 96 blending, 121 no touch, 128/129 scale X/Y
    return fmt::format(
        "1,{},2,{:.2f},3,{:.2f},6,{:.0f},20,{},21,{},24,{},25,{},64,1,67,1,96,{},121,1,128,{:.2f},129,{:.2f};",
        p.id, p.x, p.y, p.rotation, setting("editor-layer"), color, zLayer, zOrder,
        p.blending ? 1 : 0, p.scaleX, p.scaleY
    );
}

void notify(std::string const& text, NotificationIcon icon) {
    Notification::create(text, icon)->show();
}

} // namespace

class $modify(DecoEditorUI, EditorUI) {
    struct Fields {
        std::vector<Ref<GameObject>> made;
    };

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        auto menu = CCMenu::create();
        menu->setID("menu"_spr);

        auto addButton = [&](char const* text, float x, SEL_MenuHandler handler) {
            auto sprite = ButtonSprite::create(text);
            sprite->setScale(0.5f);
            auto button = CCMenuItemSpriteExtra::create(sprite, this, handler);
            button->setPosition({ x, 0.f });
            menu->addChild(button);
        };
        addButton("Decorate", -62.f, menu_selector(DecoEditorUI::onDecorate));
        addButton("Remove", 2.f, menu_selector(DecoEditorUI::onRemoveDeco));
        addButton("Style", 58.f, menu_selector(DecoEditorUI::onStyle));

        auto size = CCDirector::get()->getWinSize();
        menu->setPosition({ size.width / 2.f, size.height - 48.f });
        this->addChild(menu, 100);
        return true;
    }

    void showUI(bool show) {
        EditorUI::showUI(show);
        if (auto menu = this->getChildByID("menu"_spr)) menu->setVisible(show);
    }

    void onStyle(CCObject*) {
        openSettingsPopup(Mod::get());
    }

    void onRemoveDeco(CCObject*) {
        auto& made = m_fields->made;
        if (made.empty()) {
            notify("Nothing added since you opened the editor", NotificationIcon::Info);
            return;
        }

        this->deselectAll();
        int removed = 0;
        for (auto& object : made) {
            if (m_editorLayer->m_objects->containsObject(object.data())) {
                m_editorLayer->removeObject(object.data(), true);
                ++removed;
            }
        }
        made.clear();
        this->updateButtons();
        notify(fmt::format("Removed {} objects", removed), NotificationIcon::Success);
    }

    void onDecorate(CCObject*) {
        std::set<GameObject*> selected;
        if (auto array = this->getSelectedObjects()) {
            for (auto object : CCArrayExt<GameObject*>(array)) selected.insert(object);
        }

        std::vector<autodeco::Box> boxes;
        std::set<autodeco::ExistingKey> existing;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            auto rect = object->getObjectRect();
            float bottom = rect.getMinY() - GROUND_OFFSET;
            float top = rect.getMaxY() - GROUND_OFFSET;

            boxes.push_back({
                rect.getMinX(), bottom, rect.getMaxX(), top,
                object->m_objectType == GameObjectType::Solid,
                selected.empty() || selected.count(object) > 0
            });
            existing.insert(autodeco::makeKey(
                object->m_objectID,
                object->getPositionX(),
                object->getPositionY() - GROUND_OFFSET,
                object->getRotation()
            ));
        }

        auto pieces = autodeco::plan(boxes, existing, readOptions());
        if (pieces.empty()) {
            notify("Nothing to decorate (needs grid-aligned blocks)", NotificationIcon::Info);
            return;
        }

        this->deselectAll();
        int added = 0, rejected = 0;
        for (auto const& piece : pieces) {
            auto created = m_editorLayer->createObjectsFromString(objectString(piece), true, false);
            if (!created || created->count() == 0) continue;
            auto object = static_cast<GameObject*>(created->objectAtIndex(0));

            if (object->m_objectType != GameObjectType::Decoration) {
                m_editorLayer->removeObject(object, true);
                ++rejected;
                continue;
            }

            m_fields->made.push_back(object);
            ++added;
        }
        this->updateButtons();

        if (rejected > 0) {
            notify(
                fmt::format("Added {}. Skipped {} non-decoration objects (check your IDs)", added, rejected),
                NotificationIcon::Warning
            );
        }
        else {
            notify(fmt::format("Added {} modern decoration objects", added), NotificationIcon::Success);
        }
    }
};

class $modify(DecoLevelEditorLayer, LevelEditorLayer) {
    void setDecoMenuVisible(bool visible) {
        if (!m_editorUI) return;
        if (auto menu = m_editorUI->getChildByID("menu"_spr)) menu->setVisible(visible);
    }

    void onPlaytest() {
        LevelEditorLayer::onPlaytest();
        this->setDecoMenuVisible(false);
    }

    void onStopPlaytest() {
        LevelEditorLayer::onStopPlaytest();
        this->setDecoMenuVisible(true);
    }
};
