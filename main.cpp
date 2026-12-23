#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>

#include <cmath>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "Planner.hpp"

using namespace geode::prelude;

namespace {

// The editor draws level y = 0 (the ground) at this height.
constexpr float GROUND_OFFSET = 90.f;

int setting(char const* key) {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
}

// "15, 16,17" -> {15, 16, 17}. Anything that is not a positive number is skipped.
std::vector<int> parseIds(std::string const& text) {
    std::vector<int> ids;
    int value = 0;
    bool valid = true;
    for (char c : text + ",") {
        if (c >= '0' && c <= '9') {
            if (value < 100000) value = value * 10 + (c - '0');
        }
        else if (c == ',') {
            if (valid && value > 0) ids.push_back(value);
            value = 0;
            valid = true;
        }
        else if (c != ' ') {
            valid = false;
        }
    }
    return ids;
}

autodeco::Options readOptions() {
    autodeco::Options opt;
    opt.style = autodeco::styleByName(Mod::get()->getSettingValue<std::string>("style"));

    auto custom = [](char const* key, std::vector<int>& target) {
        auto ids = parseIds(Mod::get()->getSettingValue<std::string>(key));
        if (!ids.empty()) target = ids;
    };
    custom("custom-top", opt.style.top);
    custom("custom-hanging", opt.style.hanging);
    custom("custom-background", opt.style.background);

    opt.outlines = Mod::get()->getSettingValue<bool>("outlines");
    opt.background = Mod::get()->getSettingValue<bool>("background");
    opt.outlineId = setting("outline-id");
    opt.density = setting("density");
    opt.seed = setting("seed");
    opt.maxObjects = setting("max-objects");
    return opt;
}

std::string objectString(autodeco::Piece const& p) {
    int color = 0, zLayer = 0, zOrder = 0;
    switch (p.role) {
        case autodeco::Role::Outline:
            color = setting("outline-color");
            zLayer = 5;  // T1, above the blocks
            zOrder = 2;
            break;
        case autodeco::Role::Top:
        case autodeco::Role::Hanging:
            color = setting("detail-color");
            zLayer = 3;  // B1
            zOrder = 1;
            break;
        case autodeco::Role::Background:
            color = setting("background-color");
            zLayer = -3;  // B4, far back
            zOrder = 0;
            break;
    }

    // 1 id, 2 x, 3 y, 6 rotation, 20 editor layer, 21 color, 24 z layer,
    // 25 z order, 32 scale, 64 don't fade, 67 don't enter, 121 no touch
    return fmt::format(
        "1,{},2,{:.2f},3,{:.2f},6,{:.0f},20,{},21,{},24,{},25,{},32,{:.2f},64,1,67,1,121,1;",
        p.id, p.x, p.y, p.rotation, setting("editor-layer"), color, zLayer, zOrder, p.scale
    );
}

void notify(std::string const& text, NotificationIcon icon) {
    Notification::create(text, icon)->show();
}

}  // namespace

class $modify(DecoEditorUI, EditorUI) {
    struct Fields {
        std::vector<Ref<GameObject>> made;  // what this editor session added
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
            // skip anything you already deleted by hand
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

            // Safety net: never leave anything behind that could change gameplay.
            if (object->m_objectType != GameObjectType::Decoration) {
                m_editorLayer->removeObject(object, true);
                ++rejected;
                continue;
            }

            // Stand the sprite on its ledge, or hang it flush underneath.
            if (piece.role == autodeco::Role::Top || piece.role == autodeco::Role::Hanging) {
                float half = object->getContentSize().height * std::abs(object->getScaleY()) / 2.f;
                float direction = piece.role == autodeco::Role::Top ? 1.f : -1.f;
                float wanted = piece.surface + GROUND_OFFSET + direction * half;
                float delta = wanted - object->getPositionY();
                if (half > 0.f && std::abs(delta) <= 60.f) {
                    this->moveObject(object, { 0.f, delta });
                }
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
            notify(fmt::format("Added {} decoration objects", added), NotificationIcon::Success);
        }
    }
};

// Hide the buttons while playtesting so you can't decorate mid-run.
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
