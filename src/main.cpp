#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace geode::prelude;

// Level coordinates: ground is y = 0, one grid cell is 30 units.
namespace deco {

struct Theme {
    char const* name;
    std::vector<int> top, hanging, back;
    char const* fill;     // colours are "red,green,blue" as trigger keys
    char const* line;
    char const* glow;
    char const* detail;
    char const* bg;
    char const* ground;
};

inline std::vector<Theme> const& themes() {
    static std::vector<Theme> const list = {
        { "Neon", { 15, 16, 17 }, { 41, 110 }, { 50, 497, 148, 405 },
          "7,12,8,10,9,30", "7,0,8,255,9,255", "7,0,8,170,9,255", "7,255,8,60,9,220", "7,25,8,10,9,60", "7,15,8,5,9,40" },
        { "Lava", { 125, 126, 127 }, { 126, 127, 41 }, { 149, 53 },
          "7,30,8,8,9,5", "7,255,8,170,9,40", "7,255,8,70,9,0", "7,255,8,110,9,20", "7,70,8,15,9,5", "7,35,8,8,9,3" },
        { "Forest", { 124, 125, 126 }, { 41, 110 }, { 129, 130, 131 },
          "7,10,8,28,9,14", "7,150,8,255,9,120", "7,60,8,200,9,80", "7,90,8,210,9,90", "7,40,8,100,9,90", "7,15,8,45,9,25" },
        { "Ice", { 19, 20, 21 }, { 19, 20, 21 }, { 54, 53 },
          "7,40,8,80,9,120", "7,235,8,250,9,255", "7,120,8,210,9,255", "7,180,8,230,9,255", "7,60,8,120,9,190", "7,30,8,70,9,120" },
        { "Machine", { 86, 87, 97 }, { 106, 107, 41 }, { 85, 86, 87 },
          "7,28,8,28,9,32", "7,255,8,200,9,60", "7,255,8,150,9,0", "7,150,8,150,9,160", "7,55,8,55,9,65", "7,30,8,30,9,36" },
    };
    return list;
}

enum class Role { Fill, Line, Glow, Detail, Back, Core, Aura, Far };

struct Box { float left, bottom, right, top; bool solid, target, hazard = false; };

// nx, ny: which way the piece faces. surface: the block face it must touch.
struct Piece { Role role; int id; float x, y, rot, scale; int nx, ny; float surface; };

struct Options { int theme = 0, density = 45, maxObjects = 6000; bool fill = true, glow = true, rich = true; };

constexpr int FILL_ID = 211, LINE_ID = 468, GLOW_ID = 503;
constexpr int CORE_ID = 467, ORB_ID = 1886;

inline int cellOf(float v) { return static_cast<int>(std::floor(v / 30.f)); }

inline unsigned noise(int a, int b, int salt) {
    unsigned h = static_cast<unsigned>(a) * 73856093u
        ^ static_cast<unsigned>(b) * 19349663u
        ^ static_cast<unsigned>(salt) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    return h ^ (h >> 15);
}

// filled: centres of fill squares already in the level, so blocks aren't done twice.
inline std::vector<Piece> plan(
    std::vector<Box> const& boxes,
    std::set<std::pair<int, int>> const& filled,
    Options const& opt
) {
    using Cell = std::pair<int, int>;
    std::set<Cell> used, solid, targets;

    for (auto const& b : boxes) {
        int i0 = cellOf(b.left + 1), i1 = std::max(i0, cellOf(b.right - 1));
        int j0 = cellOf(b.bottom + 1), j1 = std::max(j0, cellOf(b.top - 1));
        if (i1 - i0 > 100 || j1 - j0 > 100) continue;

        auto onGrid = [](float v) { return std::fabs(v - std::round(v / 30.f) * 30.f) < 1.f; };
        bool block = b.solid && onGrid(b.left) && onGrid(b.right) && onGrid(b.bottom)
            && onGrid(b.top) && b.right - b.left > 29 && b.top - b.bottom > 29;

        for (int i = i0; i <= i1; ++i) {
            for (int j = j0; j <= j1; ++j) {
                used.insert({ i, j });
                if (!block) continue;
                solid.insert({ i, j });
                if (b.target && !filled.count({ i * 30 + 15, j * 30 + 15 })) targets.insert({ i, j });
            }
        }
    }

    std::vector<Piece> out;
    auto add = [&](Piece const& p) {
        if (static_cast<int>(out.size()) < opt.maxObjects) out.push_back(p);
    };
    auto const& theme = themes()[opt.theme];
    int const sides[4][3] = { { 0, 1, 0 }, { 1, 0, 90 }, { 0, -1, 180 }, { -1, 0, 270 } };

    // blocks: dark body, bright edges, soft glow around them
    for (auto const& cell : targets) {
        int i = cell.first, j = cell.second;
        float cx = i * 30.f + 15, cy = j * 30.f + 15;
        if (opt.fill) add({ Role::Fill, FILL_ID, cx, cy, 0, 1, 0, 0, 0 });

        for (auto const& s : sides) {
            int dx = s[0], dy = s[1];
            float rot = static_cast<float>(s[2]);
            if (j + dy < 0 || solid.count({ i + dx, j + dy })) continue;
            add({ Role::Line, LINE_ID, cx + dx * 14.25f, cy + dy * 14.25f, rot, 1, 0, 0, 0 });
            if (opt.glow) {
                float face = dx != 0 ? cx + dx * 15.f : cy + dy * 15.f;
                add({ Role::Glow, GLOW_ID, cx + dx * 30.f, cy + dy * 30.f, rot, 1, dx, dy, face });
            }
        }
    }

    // things standing on ledges and hanging underneath
    for (auto const& cell : targets) {
        int i = cell.first, j = cell.second;
        float cx = i * 30.f + 15;
        for (int dir : { 1, -1 }) {
            auto const& ids = dir == 1 ? theme.top : theme.hanging;
            unsigned n = noise(i, j, dir + 5);
            if (static_cast<int>(n % 100) >= opt.density) continue;
            if (j + dir < 0 || used.count({ i, j + dir }) || used.count({ i, j + 2 * dir })) continue;
            float face = (j + (dir == 1 ? 1 : 0)) * 30.f;
            add({ Role::Detail, ids[(n / 101) % ids.size()], cx, face + dir * 15.f,
                  dir == 1 ? 0.f : 180.f, 1, 0, dir, face });
            used.insert({ i, j + dir });
        }
    }

    // extra polish: block centres, spike auras, ground glow, distant shapes
    if (opt.rich && !targets.empty()) {
        for (auto const& cell : targets) {
            int i = cell.first, j = cell.second;
            if ((i + j) % 2 == 0)
                add({ Role::Core, CORE_ID, i * 30.f + 15, j * 30.f + 15, 0, 0.5f, 0, 0, 0 });
        }
        for (auto const& b : boxes) {
            if (!b.hazard || !b.target) continue;
            int i = cellOf((b.left + b.right) / 2), j = cellOf((b.bottom + b.top) / 2);
            if (!filled.count({ i * 30 + 15, j * 30 + 15 }))
                add({ Role::Aura, ORB_ID, i * 30.f + 15, j * 30.f + 15, 0, 1, 0, 0, 0 });
        }
        int first = targets.begin()->first, last = targets.rbegin()->first;
        for (int i = first - 5; i <= last + 5; ++i)
            if (i >= 0 && !used.count({ i, 0 }))
                add({ Role::Glow, GLOW_ID, i * 30.f + 15, 15, 0, 1, 0, 1, 0 });
        for (int i = first; i <= last; i += 9) {
            unsigned n = noise(i, 0, 21);
            add({ Role::Far, theme.back[n % theme.back.size()], i * 30.f + 15,
                  150.f + (n >> 8) % 5 * 30.f, 0, 2.f + (n >> 4) % 3 * 0.5f, 0, 0, 0 });
        }
    }

    // background shapes in the empty space
    if (!targets.empty()) {
        int maxJ = 0;
        for (auto const& cell : targets) maxJ = std::max(maxJ, cell.second);
        for (int i = targets.begin()->first; i <= targets.rbegin()->first; i += 3) {
            for (int j = 1; j <= maxJ + 6; j += 3) {
                unsigned n = noise(i, j, 9);
                if (static_cast<int>(n % 100) >= opt.density / 2) continue;
                bool clear = true;
                for (int a = -1; a <= 1; ++a)
                    for (int b = -1; b <= 1; ++b)
                        clear = clear && !used.count({ i + a, j + b });
                if (!clear) continue;
                add({ Role::Back, theme.back[(n / 101) % theme.back.size()], i * 30.f + 15, j * 30.f + 15,
                      0, 0.6f + ((n >> 8) % 7) * 0.1f, 0, 0, 0 });
            }
        }
    }
    return out;
}

struct Item { int id; float x, y; };

// A simple cube layout for normal speed: spikes, platforms and two-step stairs,
// with at least 7 empty blocks between obstacles.
inline std::vector<Item> layout(int length, unsigned seed) {
    std::mt19937 rng(seed);
    std::vector<Item> out;
    auto put = [&](int id, int i, int j) { out.push_back({ id, i * 30.f + 15, j * 30.f + 15 }); };
    auto platform = [&](int from, int width, int height) {
        for (int i = from; i < from + width; ++i)
            for (int j = 0; j < height; ++j) put(1, i, j);
    };

    int x = 14;
    while (x < length) {
        int kind = static_cast<int>(rng() % 4);
        if (kind < 2) {          // one or two spikes
            for (int k = 0; k <= kind; ++k) put(8, x + k, 0);
            x += kind + 1;
        }
        else if (kind == 2) {    // raised platform
            int width = 5 + static_cast<int>(rng() % 3);
            platform(x, width, 1);
            x += width;
        }
        else {                   // two steps up
            platform(x, 5, 1);
            platform(x + 5, 5, 2);
            x += 10;
        }
        x += 7 + static_cast<int>(rng() % 3);
    }
    return out;
}

}  // namespace deco

namespace {

constexpr float GROUND = 90.f;  // the editor draws level y = 0 here

int number(char const* key) {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
}

int themeIndex() {
    auto name = Mod::get()->getSettingValue<std::string>("theme");
    for (size_t i = 0; i < deco::themes().size(); ++i)
        if (name == deco::themes()[i].name) return static_cast<int>(i);
    return 0;
}

std::string objectString(deco::Piece const& p) {
    // colour channel, z layer, z order for each role
    int color = 901, layer = 5, order = 1;
    if (p.role == deco::Role::Line) { color = 902; order = 3; }
    if (p.role == deco::Role::Glow) { color = 903; layer = 3; order = 0; }
    if (p.role == deco::Role::Detail) { color = 904; layer = 3; order = 2; }
    if (p.role == deco::Role::Back) { color = 905; layer = -3; order = 0; }
    if (p.role == deco::Role::Core) { color = 904; order = 2; }
    if (p.role == deco::Role::Aura) { color = 903; layer = 3; order = 0; }
    if (p.role == deco::Role::Far) { color = 905; layer = -5; order = 0; }

    return fmt::format(
        "1,{},2,{:.2f},3,{:.2f},6,{:.0f},20,{},21,{},22,{},24,{},25,{},32,{:.2f},64,1,67,1,121,1;",
        p.id, p.x, p.y, p.rot, number("editor-layer"), color, color, layer, order, p.scale
    );
}

void notify(std::string const& text) {
    Notification::create(text, NotificationIcon::Info)->show();
}

}  // namespace

class $modify(DecoEditorUI, EditorUI) {
    struct Fields {
        std::vector<Ref<GameObject>> made;
        std::vector<Ref<GameObject>> triggers;
        std::vector<Ref<GameObject>> layout;
    };

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        auto menu = CCMenu::create();
        menu->setID("menu"_spr);
        auto button = [&](char const* text, float x, SEL_MenuHandler handler) {
            auto sprite = ButtonSprite::create(text);
            sprite->setScale(0.45f);
            auto item = CCMenuItemSpriteExtra::create(sprite, this, handler);
            item->setPosition({ x, 0.f });
            menu->addChild(item);
        };
        button("Gen", -130.f, menu_selector(DecoEditorUI::onGenerate));
        button("Decorate", -70.f, menu_selector(DecoEditorUI::onDecorate));
        button("Theme", -5.f, menu_selector(DecoEditorUI::onTheme));
        button("Remove", 58.f, menu_selector(DecoEditorUI::onClear));
        button("Options", 125.f, menu_selector(DecoEditorUI::onOptions));

        auto size = CCDirector::get()->getWinSize();
        menu->setPosition({ size.width / 2.f, size.height - 48.f });
        this->addChild(menu, 100);
        return true;
    }

    void showUI(bool show) {
        EditorUI::showUI(show);
        if (auto menu = this->getChildByID("menu"_spr)) menu->setVisible(show);
    }

    void onTheme(CCObject*) {
        auto const& list = deco::themes();
        auto next = std::string(list[(themeIndex() + 1) % list.size()].name);
        Mod::get()->setSettingValue<std::string>("theme", next);
        notify("Theme: " + next);
    }

    void onOptions(CCObject*) {
        openSettingsPopup(Mod::get());
    }

    int erase(std::vector<Ref<GameObject>>& list) {
        int count = 0;
        for (auto& object : list) {
            if (m_editorLayer->m_objects->containsObject(object.data())) {
                m_editorLayer->removeObject(object.data(), true);
                ++count;
            }
        }
        list.clear();
        return count;
    }

    void onClear(CCObject*) {
        this->deselectAll();
        int count = this->erase(m_fields->made) + this->erase(m_fields->triggers);
        this->updateButtons();
        notify(fmt::format("Removed {} objects", count));
    }

    GameObject* spawn(std::string const& text) {
        auto created = m_editorLayer->createObjectsFromString(text, true, false);
        if (!created || created->count() == 0) return nullptr;
        return static_cast<GameObject*>(created->objectAtIndex(0));
    }

    // colour triggers at the start of the level
    void addColors(deco::Theme const& t) {
        this->erase(m_fields->triggers);
        struct Channel { int id; char const* rgb; int blend; };
        Channel const channels[] = {
            { 901, t.fill, 0 }, { 902, t.line, 0 }, { 903, t.glow, 1 }, { 904, t.detail, 0 },
            { 905, t.glow, 1 }, { 1000, t.bg, 0 }, { 1001, t.ground, 0 },
        };
        float y = 315.f;
        for (auto const& c : channels) {
            auto text = fmt::format("1,899,2,-15,3,{},{},10,0,17,{},23,{},20,{};",
                y, c.rgb, c.blend, c.id, number("editor-layer"));
            if (auto object = this->spawn(text)) m_fields->triggers.push_back(object);
            y += 30.f;
        }
    }

    void onGenerate(CCObject*) {
        this->deselectAll();
        // replace whatever Gen made last time, along with its decoration
        if (!m_fields->layout.empty()) {
            this->erase(m_fields->layout);
            this->erase(m_fields->made);
            this->erase(m_fields->triggers);
        }
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            if (object->m_objectType == GameObjectType::Solid
                || object->m_objectType == GameObjectType::Hazard) {
                this->updateButtons();
                notify("Gen needs an empty level");
                return;
            }
        }

        std::random_device random;
        for (auto const& item : deco::layout(number("layout-length"), random())) {
            auto text = fmt::format("1,{},2,{},3,{};", item.id, item.x, item.y);
            if (auto object = this->spawn(text)) m_fields->layout.push_back(object);
        }
        this->updateButtons();
        notify("Layout made. Playtest it, then Decorate");
    }

    void onDecorate(CCObject*) {
        std::set<GameObject*> selected;
        if (auto array = this->getSelectedObjects()) {
            for (auto object : CCArrayExt<GameObject*>(array)) selected.insert(object);
        }

        std::vector<deco::Box> boxes;
        std::set<std::pair<int, int>> filled;
        for (auto object : CCArrayExt<GameObject*>(m_editorLayer->m_objects)) {
            auto rect = object->getObjectRect();
            boxes.push_back({
                rect.getMinX(), rect.getMinY() - GROUND, rect.getMaxX(), rect.getMaxY() - GROUND,
                object->m_objectType == GameObjectType::Solid,
                selected.empty() || selected.count(object) > 0,
                object->m_objectType == GameObjectType::Hazard
            });
            if (object->m_objectID == deco::FILL_ID || object->m_objectID == deco::ORB_ID) {
                filled.insert({
                    static_cast<int>(std::lround(object->getPositionX())),
                    static_cast<int>(std::lround(object->getPositionY() - GROUND))
                });
            }
        }

        deco::Options opt;
        opt.theme = themeIndex();
        opt.density = number("density");
        opt.maxObjects = number("max-objects");
        opt.fill = Mod::get()->getSettingValue<bool>("fill");
        opt.glow = Mod::get()->getSettingValue<bool>("glow");
        opt.rich = Mod::get()->getSettingValue<bool>("rich");

        auto pieces = deco::plan(boxes, filled, opt);
        if (pieces.empty()) {
            notify("Nothing new to decorate (needs blocks on the grid)");
            return;
        }

        this->deselectAll();
        int added = 0, skipped = 0;
        for (auto const& p : pieces) {
            auto object = this->spawn(objectString(p));
            if (!object) continue;

            // never keep anything that could change the gameplay
            if (object->m_objectType != GameObjectType::Decoration) {
                m_editorLayer->removeObject(object, true);
                ++skipped;
                continue;
            }

            // slide glow and details so they sit flush against the block
            if (p.nx != 0 || p.ny != 0) {
                float half = object->getContentSize().height * std::abs(object->getScaleY()) / 2.f;
                CCPoint move = { 0.f, 0.f };
                if (p.nx != 0) move.x = p.surface + p.nx * half - object->getPositionX();
                else move.y = p.surface + GROUND + p.ny * half - object->getPositionY();
                if (half > 0.f && std::abs(move.x) <= 60.f && std::abs(move.y) <= 60.f) {
                    this->moveObject(object, move);
                }
            }
            m_fields->made.push_back(object);
            ++added;
        }

        if (added > 0 && Mod::get()->getSettingValue<bool>("colors")) {
            this->addColors(deco::themes()[opt.theme]);
        }
        this->updateButtons();
        notify(fmt::format("Added {} objects, skipped {}", added, skipped));
    }
};

class $modify(DecoEditorLayer, LevelEditorLayer) {
    void setDecoMenu(bool visible) {
        if (!m_editorUI) return;
        if (auto menu = m_editorUI->getChildByID("menu"_spr)) menu->setVisible(visible);
    }

    void onPlaytest() {
        LevelEditorLayer::onPlaytest();
        this->setDecoMenu(false);
    }

    void onStopPlaytest() {
        LevelEditorLayer::onStopPlaytest();
        this->setDecoMenu(true);
    }
};
