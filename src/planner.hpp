#pragma once
// Pure decoration logic. No Geode or cocos2d code here, so it can be tested on its own.
// All coordinates are "level coordinates": ground is y = 0, one grid cell is 30 units.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <tuple>
#include <unordered_set>
#include <vector>

namespace autodeco {

constexpr float CELL = 30.f;

struct Box {
    float left, bottom, right, top;
    bool solid;   // a block the player can stand on
    bool target;  // should this box be decorated?
};

enum class Role { Outline, Top, Hanging, Background };

struct Piece {
    Role role;
    int id;
    float x, y;
    float rotation;
    float scale;
    float surface;  // for Top/Hanging: the block edge the sprite must touch
};

struct Style {
    std::vector<int> top;
    std::vector<int> hanging;
    std::vector<int> background;
};

struct Options {
    Style style;
    int outlineId = 468;  // thin 30-wide line
    bool outlines = true;
    bool background = true;
    int density = 35;     // 0..100
    int seed = 1;
    int maxObjects = 4000;
};

// Identifies an object already in the level, so outlines are never stacked twice.
using ExistingKey = std::tuple<int, int, int, int>;

inline ExistingKey makeKey(int id, float x, float y, float rotation) {
    int rot = static_cast<int>(std::lround(rotation)) % 360;
    if (rot < 0) rot += 360;
    return { id, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)), rot };
}

inline Style styleByName(std::string const& name) {
    // 15-17 rods, 18-21 decorative spikes, 41 chain, 48-49 clouds,
    // 50-54 pulsing shapes, 85-87 decorative gears
    if (name == "Clean") return { {}, {}, { 50, 51 } };
    if (name == "Cave")  return { { 19, 20, 21 }, { 19, 20, 21, 41 }, { 53, 51 } };
    if (name == "Sky")   return { {}, { 41 }, { 48, 49 } };
    return { { 16, 17 }, { 41 }, { 85, 86, 87 } };  // Tech
}

namespace detail {

inline std::int64_t cellKey(int i, int j) {
    return (static_cast<std::int64_t>(i) << 32) ^ static_cast<std::uint32_t>(j);
}

// Stable pseudo-random number: the same seed and cell always give the same answer.
inline std::uint32_t noise(int seed, int i, int j, int salt) {
    std::uint32_t h = 2166136261u;
    for (int v : { seed, i, j, salt }) {
        h ^= static_cast<std::uint32_t>(v);
        h *= 16777619u;
        h ^= h >> 13;
    }
    h *= 0x5bd1e995u;
    return h ^ (h >> 15);
}

inline bool onGrid(float v) {
    return std::fabs(v - std::round(v / CELL) * CELL) < 1.f;
}

inline int cellOf(float v) {
    return static_cast<int>(std::floor(v / CELL));
}

}  // namespace detail

inline std::vector<Piece> plan(
    std::vector<Box> const& boxes,
    std::set<ExistingKey> const& existing,
    Options const& opt
) {
    using namespace detail;

    std::unordered_set<std::int64_t> occupied, solid, targetSet;
    std::vector<std::pair<int, int>> targets;  // grid-aligned solid cells to decorate

    for (auto const& b : boxes) {
        // every object blocks space, so decoration never covers orbs, portals, spikes...
        int i0 = cellOf(b.left + 1.f), i1 = std::max(i0, cellOf(b.right - 1.f));
        int j0 = cellOf(b.bottom + 1.f), j1 = std::max(j0, cellOf(b.top - 1.f));
        // ignore absurdly large boxes (e.g. a block scaled 1000x)
        if (i1 - i0 > 200 || j1 - j0 > 200) continue;
        for (int i = i0; i <= i1; ++i)
            for (int j = j0; j <= j1; ++j) occupied.insert(cellKey(i, j));

        bool aligned = onGrid(b.left) && onGrid(b.right) && onGrid(b.bottom) && onGrid(b.top)
            && b.right - b.left > CELL - 1.f && b.top - b.bottom > CELL - 1.f;
        if (!b.solid || !aligned) continue;

        for (int i = i0; i <= i1; ++i) {
            for (int j = j0; j <= j1; ++j) {
                solid.insert(cellKey(i, j));
                if (b.target && targetSet.insert(cellKey(i, j)).second)
                    targets.emplace_back(i, j);
            }
        }
    }

    std::sort(targets.begin(), targets.end());
    std::vector<Piece> out;
    auto full = [&] { return static_cast<int>(out.size()) >= opt.maxObjects; };
    auto isFree = [&](int i, int j) { return j >= 0 && !occupied.count(cellKey(i, j)); };

    // 1. outlines on every exposed block face
    if (opt.outlines) {
        for (auto const& cell : targets) {
            int i = cell.first, j = cell.second;
            float cx = i * CELL + CELL / 2, cy = j * CELL + CELL / 2;
            auto edge = [&](int di, int dj, float x, float y, float rot) {
                if (full() || solid.count(cellKey(i + di, j + dj))) return;
                if (j + dj < 0) return;  // resting on the ground
                if (existing.count(makeKey(opt.outlineId, x, y, rot))) return;
                out.push_back({ Role::Outline, opt.outlineId, x, y, rot, 1.f, 0.f });
            };
            edge(0, 1, cx, cy + 14.25f, 0.f);
            edge(0, -1, cx, cy - 14.25f, 180.f);
            edge(-1, 0, cx - 14.25f, cy, 270.f);
            edge(1, 0, cx + 14.25f, cy, 90.f);
        }
    }

    // 2. details standing on ledges and hanging under them
    auto const density = static_cast<std::uint32_t>(std::clamp(opt.density, 0, 100));
    auto pick = [&](std::vector<int> const& ids, std::uint32_t n) {
        return ids[(n / 101u) % ids.size()];
    };

    for (auto [i, j] : targets) {
        float cx = i * CELL + CELL / 2;

        auto n = noise(opt.seed, i, j, 1);
        if (!full() && !opt.style.top.empty() && n % 100 < density
            && isFree(i, j + 1) && isFree(i, j + 2)) {
            float surface = (j + 1) * CELL;
            out.push_back({ Role::Top, pick(opt.style.top, n), cx, surface + CELL / 2, 0.f, 1.f, surface });
            occupied.insert(cellKey(i, j + 1));
        }

        n = noise(opt.seed, i, j, 2);
        if (!full() && !opt.style.hanging.empty() && n % 100 < density
            && isFree(i, j - 1) && isFree(i, j - 2)) {
            float surface = j * CELL;
            out.push_back({ Role::Hanging, pick(opt.style.hanging, n), cx, surface - CELL / 2, 180.f, 1.f, surface });
            occupied.insert(cellKey(i, j - 1));
        }
    }

    // 3. sparse scenery behind the empty space around the layout
    if (opt.background && !opt.style.background.empty() && !targets.empty()) {
        int minI = targets.front().first, maxI = targets.back().first;
        int maxJ = 0;
        for (auto [i, j] : targets) maxJ = std::max(maxJ, j);

        for (int i = minI; i <= maxI && !full(); i += 3) {
            for (int j = 1; j <= maxJ + 6 && !full(); j += 3) {
                auto n = noise(opt.seed, i, j, 3);
                if (n % 100 >= density / 2) continue;

                bool clear = true;
                for (int di = -1; di <= 1; ++di)
                    for (int dj = -1; dj <= 1; ++dj)
                        clear = clear && isFree(i + di, j + dj);
                if (!clear) continue;

                float scale = 0.6f + static_cast<float>((n >> 8) % 7) * 0.1f;
                out.push_back({ Role::Background, pick(opt.style.background, n),
                    i * CELL + CELL / 2, j * CELL + CELL / 2, 0.f, scale, 0.f });
            }
        }
    }

    return out;
}

}  // namespace autodeco
