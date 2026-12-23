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

    opt.colors.outerBase = setting("outer-base-color");
    opt.colors.innerBase = setting("inner-base-color");
    opt.colors.lineTrim = setting("line-trim-color");
    opt.colors.accentBlock = setting("accent-block-color");
    opt.colors.glow = setting("glow-color");
    opt.colors.detail = setting("detail-color");

    auto overrideId = [](char const* key, int& target) {
        int val = setting(key);
        if (val > 0) target = val;
    };
    overrideId("outer-base-id", opt.ids.outerBaseId);
    overrideId("inner-base-id", opt.ids.innerBaseId);
    overrideId("line-id", opt.ids.lineId);
    overrideId("accent-id", opt.ids.accentId);
    overrideId("glow-id", opt.ids.glowId);
    overrideId("detail-id", opt.ids.detailId);

    opt.outerBase = Mod::get()->getSettingValue<bool>("outer-base");
    opt.innerBase = Mod::get()->getSettingValue<bool>("inner-base");
    opt.lineTrim = Mod::get()->getSettingValue<bool>("line-trim");
    opt.accentBlocks = Mod::get()->getSettingValue<bool>("accent-blocks");
    opt.glow = Mod::get()->getSettingValue<bool>("glow");
    opt.details = Mod::get()->getSettingValue<bool>("details");

    opt.density = setting("density");
    opt.seed = setting("seed");
    opt.maxObjects = setting("max-objects");
    return opt;
}

std::string objectString(autodeco::Piece const& p, autodeco::Colors const& colors, int baseEditorLayer) {
    int color = colors.outerBase;
    int zLayer = 3;
    int zOrder = 0;
    int editorLayer = baseEditorLayer;

    switch (p.role) {
        case autodeco::Role::OuterBase:
            color = colors.outerBase;
            zLayer = 3;
            zOrder = 0;
            break;
        case autodeco::Role::InnerBase:
            color = colors.innerBase;
            zLayer = 3;
            zOrder = 1;
            break;
        case autodeco::Role::LineTrim:
            color = colors.lineTrim;
            zLayer = 5;
            zOrder = 2;
            editorLayer = baseEditorLayer + 1;
            break;
        case autodeco::Role::AccentBlock:
            color = colors.accentBlock;
            zLayer = 4;
            zOrder = 0;
            break;
        case autodeco::Role::Detail:
            color = colors.detail;
            zLayer = 5;
            zOrder = 1;
            break;
        case autodeco::Role::GlowSmall:
            color = colors.glow;
            zLayer = 6; // T2
            zOrder = 0;
            break;
        case autodeco::Role::GlowMid:
            color = colors.glow;
            zLayer = 6; // T2
            zOrder = 1;
            break;
        case autodeco::Role::GlowLarge:
            color = colors.glow;
            zLayer = 6; // T2
            zOrder = 2;
            break;
    }

    return fmt::format(
        "1,{},2,{:.2f},3,{:.2f},6,{:.0f},20,{},21,{},24,{},25,{},35,{:.2f},64,1,67,1,96,{},121,1,128,{:.2f},129,{:.2f};",
        p.id, p.x, p.y, p.rotation, editorLayer, color, zLayer, zOrder, p.opacity,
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

        if (selected.empty()) {
            notify("Select the structure blocks you want to decorate first", NotificationIcon::Info);
            return;
        }

        std::vector<autodeco::Box> boxes;
        std::set<autodeco::ExistingKey> existing;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            auto rect = object->getObjectRect();
            float bottom = rect.getMinY() - GROUND_OFFSET;
            float top = rect.getMaxY() - GROUND_OFFSET;

            bool isSelected = selected.count(object) > 0;
            boxes.push_back({
                rect.getMinX(), bottom, rect.getMaxX(), top,
                object->m_objectType == GameObjectType::Solid,
                isSelected
            });
            if (!isSelected && object->m_objectType == GameObjectType::Decoration) {
                existing.insert(autodeco::makeKey(
                    autodeco::Role::OuterBase,
                    object->m_objectID,
                    object->getPositionX(),
                    object->getPositionY() - GROUND_OFFSET,
                    object->getRotation()
                ));
            }
        }

        auto opt = readOptions();
        auto pieces = autodeco::plan(boxes, existing, opt);
        if (pieces.empty()) {
            notify("Nothing to decorate (needs grid-aligned solid blocks)", NotificationIcon::Info);
            return;
        }

        int baseEditorLayer = setting("editor-layer");
        this->deselectAll();
        int added = 0, rejected = 0;
        for (auto const& piece : pieces) {
            auto created = m_editorLayer->createObjectsFromString(
                objectString(piece, opt.colors, baseEditorLayer),
                true,
                false
            );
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
                fmt::format("Added {}. Skipped {} non-decoration objects", added, rejected),
                NotificationIcon::Warning
            );
        } else {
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
