#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>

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
    opt.colors.fill = setting("fill-color");
    opt.colors.thinOutline = setting("thin-outline-color");
    opt.colors.innerDetail = setting("inner-detail-color");
    opt.colors.whiteOutline = setting("white-outline-color");
    opt.colors.extrude = setting("extrude-color");
    opt.colors.blackGlow = setting("black-glow-color");

    opt.fill = Mod::get()->getSettingValue<bool>("fill");
    opt.innerDetail = Mod::get()->getSettingValue<bool>("inner-detail");
    opt.thinOutline = Mod::get()->getSettingValue<bool>("thin-outline");
    opt.whiteOutline = Mod::get()->getSettingValue<bool>("white-outline");
    opt.extrude3D = Mod::get()->getSettingValue<bool>("extrude-3d");
    opt.blackGlow = Mod::get()->getSettingValue<bool>("black-glow");

    opt.density = setting("density");
    opt.seed = setting("seed");
    opt.maxObjects = setting("max-objects");
    return opt;
}

std::string objectString(autodeco::Piece const& p, autodeco::Colors const& colors) {
    int color = colors.fill;
    int zLayer = 3;
    int zOrder = 0;

    switch (p.role) {
        case autodeco::Role::BlackGlow:
            color = colors.blackGlow;
            zLayer = -3;
            zOrder = 0;
            break;
        case autodeco::Role::Extrude3D:
            color = colors.extrude;
            zLayer = 2;
            zOrder = 0;
            break;
        case autodeco::Role::Fill:
            color = colors.fill;
            zLayer = 3;
            zOrder = 0;
            break;
        case autodeco::Role::InnerDetail:
            color = colors.innerDetail;
            zLayer = 3;
            zOrder = 1;
            break;
        case autodeco::Role::WhiteOutline:
            color = colors.whiteOutline;
            zLayer = 4;
            zOrder = 1;
            break;
        case autodeco::Role::ThinOutline:
            color = colors.thinOutline;
            zLayer = 5;
            zOrder = 2;
            break;
    }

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
        }

        auto opt = readOptions();
        auto pieces = autodeco::plan(boxes, existing, opt);
        if (pieces.empty()) {
            notify("Nothing to decorate (needs grid-aligned solid blocks)", NotificationIcon::Info);
            return;
        }

        this->deselectAll();
        int added = 0, rejected = 0;
        for (auto const& piece : pieces) {
            auto created = m_editorLayer->createObjectsFromString(objectString(piece, opt.colors), true, false);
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
