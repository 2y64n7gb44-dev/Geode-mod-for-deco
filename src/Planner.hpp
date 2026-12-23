#pragma once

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
    bool solid;
    bool target;
};

enum class Role { Fill, Shadow, Highlight, Backdrop };

struct Piece {
    Role role;
    int id;
    float x, y;
    float rotation;
    float scaleX;
    float scaleY;
    bool blending;
};

struct ModernPalette {
    int fillId = 211;       // flat square/block fill
    int shadowId = 211;     // offset drop-shadow slab
    int highlightId = 468;  // thin edge/rim strip
    int barId = 468;        // geometric BG bar/panel
};

struct Options {
    ModernPalette palette;
    bool fill = true;
    bool shadow = true;
    bool highlight = true;
    bool backdrop = true;
    int density = 35;       // controls BG bar spacing & accent cadence (0..100)
    int seed = 1;
    int maxObjects = 4000;
};

using ExistingKey = std::tuple<int, int, int, int>;

inline ExistingKey makeKey(int id, float x, float y, float rotation) {
    int rot = static_cast<int>(std::lround(rotation)) % 360;
    if (rot < 0) rot += 360;
    return { id, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)), rot };
}

inline ModernPalette paletteByName(std::string const& name) {
    if (name == "Neon")     return { 211, 211, 1752, 468 };
    if (name == "Monolith") return { 211, 211, 468,  211 };
    if (name == "Minimal")  return { 211, 211, 468,  468 };
    return { 211, 211, 1752, 468 }; // Modern (default)
}

namespace detail {

inline std::uint64_t cellKey(int i, int j) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(i)) << 32)
         | static_cast<std::uint32_t>(j);
}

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

} // namespace detail

inline std::vector<Piece> plan(
    std::vector<Box> const& boxes,
    std::set<ExistingKey> const& existing,
    Options const& opt
) {
    using namespace detail;

    std::unordered_set<std::uint64_t> occupied, solid, targetSet;
    std::vector<std::pair<int, int>> targets;

    for (auto const& b : boxes) {
        int i0 = cellOf(b.left + 1.f), i1 = std::max(i0, cellOf(b.right - 1.f));
        int j0 = cellOf(b.bottom + 1.f), j1 = std::max(j0, cellOf(b.top - 1.f));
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
    std::set<ExistingKey> seen = existing;

    auto full = [&] { return static_cast<int>(out.size()) >= opt.maxObjects; };
    auto hasSolid = [&](int i, int j) { return solid.count(cellKey(i, j)) > 0; };
    auto isFree = [&](int i, int j) { return j >= 0 && !occupied.count(cellKey(i, j)); };

    auto push = [&](Role role, int id, float x, float y, float rot, float sx, float sy, bool blend) {
        if (full() || id <= 0) return;
        auto key = makeKey(id, x, y, rot);
        if (seen.count(key)) return;
        seen.insert(key);
        out.push_back({ role, id, x, y, rot, sx, sy, blend });
    };

    // 1. Solid inner fill + drop shadow for connected block clusters
    for (auto [i, j] : targets) {
        float cx = i * CELL + CELL / 2.f;
        float cy = j * CELL + CELL / 2.f;

        if (opt.fill) {
            push(Role::Fill, opt.palette.fillId, cx, cy, 0.f, 0.96f, 0.96f, false);
        }

        if (opt.shadow && !hasSolid(i, j - 1) && j > 0) {
            push(Role::Shadow, opt.palette.shadowId, cx + 4.f, cy - 6.f, 0.f, 0.95f, 0.92f, false);
        }
    }

    // 2. Crisp modern edge highlights (top/outer bevels, skipping buried shared seams)
    if (opt.highlight) {
        for (auto [i, j] : targets) {
            float cx = i * CELL + CELL / 2.f;
            float cy = j * CELL + CELL / 2.f;

            bool topOpen = !hasSolid(i, j + 1);
            bool leftOpen = !hasSolid(i - 1, j);
            bool rightOpen = !hasSolid(i + 1, j);

            if (topOpen)   push(Role::Highlight, opt.palette.highlightId, cx, cy + 13.5f, 0.f,   1.f, 0.45f, true);
            if (leftOpen)  push(Role::Highlight, opt.palette.highlightId, cx - 13.5f, cy, 270.f, 0.6f, 0.35f, true);
            if (rightOpen) push(Role::Highlight, opt.palette.highlightId, cx + 13.5f, cy, 90.f,  0.6f, 0.35f, true);
        }
    }

    // 3. Geometric modern backdrop panels/bars in open spans
    auto const density = static_cast<std::uint32_t>(std::clamp(opt.density, 0, 100));
    if (opt.backdrop && density > 0 && !targets.empty()) {
        int minI = targets.front().first, maxI = targets.back().first;
        int minJ = targets.front().second, maxJ = minJ;
        for (auto [i, j] : targets) {
            minJ = std::min(minJ, j);
            maxJ = std::max(maxJ, j);
        }

        int stepX = density >= 70 ? 4 : (density >= 35 ? 6 : 8);
        for (int i = minI; i <= maxI && !full(); i += stepX) {
            auto n = noise(opt.seed, i, maxJ, 7);
            if ((n % 100) >= std::max<std::uint32_t>(20u, density)) continue;

            int baseJ = std::max(1, minJ);
            float x = i * CELL + CELL * 1.5f;
            float y = (baseJ + 2) * CELL + static_cast<float>(n % 3) * CELL;
            if (!isFree(i, baseJ + 2)) continue;

            float barHeight = 2.5f + static_cast<float>((n >> 5) % 4);
            push(Role::Backdrop, opt.palette.barId, x, y, 90.f, barHeight, 0.55f, true);
        }
    }

    return out;
}

} // namespace autodeco
