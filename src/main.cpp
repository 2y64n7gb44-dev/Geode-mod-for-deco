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
    overrideId("trim-id", opt.palette.outerTrimId);
    overrideId("corner-id", opt.palette.cornerId);
    overrideId("bevel-id", opt.palette.innerBevelId);
    overrideId("pattern-id", opt.palette.patternId);
    overrideId("stud-id", opt.palette.studId);
    overrideId("ledge-id", opt.palette.ledgeId);
    overrideId("hang-id", opt.palette.hangId);
    overrideId("glow-id", opt.palette.glowId);
    overrideId("air-id", opt.palette.airId);
    overrideId("backdrop-id", opt.palette.backdropId);

    opt.outerTrim = Mod::get()->getSettingValue<bool>("outer-trim");
    opt.cornerBrackets = Mod::get()->getSettingValue<bool>("corner-brackets");
    opt.innerBevel = Mod::get()->getSettingValue<bool>("inner-bevel");
    opt.patterns = Mod::get()->getSettingValue<bool>("patterns");
    opt.studs = Mod::get()->getSettingValue<bool>("studs");
    opt.ledgeAccents = Mod::get()->getSettingValue<bool>("ledge-accents");
    opt.hangAccents = Mod::get()->getSettingValue<bool>("hang-accents");
    opt.edgeGlow = Mod::get()->getSettingValue<bool>("edge-glow");
    opt.airDetail = Mod::get()->getSettingValue<bool>("air-detail");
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
            zLayer = -3; // B4, far background
            zOrder = 0;
            break;
        case autodeco::Role::AirDetail:
            color = setting("glow-color");
            zLayer = -1; // B2
            zOrder = 1;
            break;
        case autodeco::Role::Pattern:
            color = setting("detail-color");
            zLayer = 2;  // B1
            zOrder = 0;
            break;
        case autodeco::Role::InnerBevel:
            color = setting("detail-color");
            zLayer = 2;  // B1
            zOrder = 1;
            break;
        case autodeco::Role::OuterTrim:
            color = setting("trim-color");
            zLayer = 5;  // T1
            zOrder = 2;
            break;
        case autodeco::Role::CornerBracket:
            color = setting("trim-color");
            zLayer = 5;  // T1
            zOrder = 3;
            break;
        case autodeco::Role::Stud:
            color = setting("trim-color");
            zLayer = 5;  // T1
            zOrder = 4;
            break;
        case autodeco::Role::GlowRim:
            color = setting("glow-color");
            zLayer = 4;  // T1 glow layer
            zOrder = 1;
            break;
        case autodeco::Role::LedgeAccent:
            color = setting("detail-color");
            zLayer = 3;  // B1
            zOrder = 2;
            break;
        case autodeco::Role::HangAccent:
            color = setting("detail-color");
            zLayer = 3;  // B1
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

            if (piece.role == autodeco::Role::LedgeAccent || piece.role == autodeco::Role::HangAccent) {
                float half = object->getContentSize().height * std::abs(object->getScaleY()) / 2.f;
                float direction = piece.role == autodeco::Role::HangAccent ? -1.f : 1.f;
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
