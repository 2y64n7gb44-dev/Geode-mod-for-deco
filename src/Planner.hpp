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

enum class Role { Outline, Accent, Top, Hanging, Background };

struct Piece {
    Role role;
    int id;
    float x, y;
    float rotation;
    float scale;
    float surface;
};

struct Style {
    std::vector<int> top;
    std::vector<int> hanging;
    std::vector<int> background;
    std::vector<int> accent;
};

struct Options {
    Style style;
    int outlineId = 468;
    bool outlines = true;
    bool outlineCornersOnly = false;
    bool background = true;
    int density = 35;
    int seed = 1;
    int maxObjects = 4000;
};

using ExistingKey = std::tuple<int, int, int, int>;

inline ExistingKey makeKey(int id, float x, float y, float rotation) {
    int rot = static_cast<int>(std::lround(rotation)) % 360;
    if (rot < 0) rot += 360;
    return { id, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)), rot };
}

inline Style styleByName(std::string const& name) {
    if (name == "Clean") return { { 50 }, { 51 }, { 50, 51 }, { 52 } };
    if (name == "Cave")  return { { 19, 20, 21 }, { 19, 20, 21, 41 }, { 53, 51 }, { 18 } };
    if (name == "Sky")   return { { 48 }, { 41 }, { 48, 49 }, { 49 } };
    return { { 16, 17 }, { 41 }, { 85, 86, 87 }, { 15 } }; // Tech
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
    auto isFree = [&](int i, int j) { return j >= 0 && !occupied.count(cellKey(i, j)); };
    auto pushPiece = [&](Role role, int id, float x, float y, float rot, float scale, float surface) {
        if (full() || id <= 0) return;
        auto key = makeKey(id, x, y, rot);
        if (seen.count(key)) return;
        seen.insert(key);
        out.push_back({ role, id, x, y, rot, scale, surface });
    };

    auto hasSolid = [&](int i, int j) { return solid.count(cellKey(i, j)) > 0; };

    // 1. Controlled outlines: either outer corners or exposed faces
    if (opt.outlines) {
        for (auto [i, j] : targets) {
            float cx = i * CELL + CELL / 2.f;
            float cy = j * CELL + CELL / 2.f;

            bool topOpen = !hasSolid(i, j + 1);
            bool botOpen = (j > 0) && !hasSolid(i, j - 1);
            bool leftOpen = !hasSolid(i - 1, j);
            bool rightOpen = !hasSolid(i + 1, j);

            if (opt.outlineCornersOnly) {
                if (topOpen && leftOpen)  pushPiece(Role::Outline, opt.outlineId, cx - 14.25f, cy + 14.25f, 315.f, 0.65f, 0.f);
                if (topOpen && rightOpen) pushPiece(Role::Outline, opt.outlineId, cx + 14.25f, cy + 14.25f, 45.f,  0.65f, 0.f);
                if (botOpen && leftOpen)  pushPiece(Role::Outline, opt.outlineId, cx - 14.25f, cy - 14.25f, 225.f, 0.65f, 0.f);
                if (botOpen && rightOpen) pushPiece(Role::Outline, opt.outlineId, cx + 14.25f, cy - 14.25f, 135.f, 0.65f, 0.f);
            } else {
                if (topOpen)   pushPiece(Role::Outline, opt.outlineId, cx, cy + 14.25f, 0.f,   1.f, 0.f);
                if (botOpen)   pushPiece(Role::Outline, opt.outlineId, cx, cy - 14.25f, 180.f, 1.f, 0.f);
                if (leftOpen)  pushPiece(Role::Outline, opt.outlineId, cx - 14.25f, cy, 270.f, 1.f, 0.f);
                if (rightOpen) pushPiece(Role::Outline, opt.outlineId, cx + 14.25f, cy, 90.f,  1.f, 0.f);
            }
        }
    }

    // 2. Ledge/hanging details + corner accents
    auto const density = static_cast<std::uint32_t>(std::clamp(opt.density, 0, 100));
    auto pick = [](std::vector<int> const& ids, std::uint32_t n) {
        return ids.empty() ? 0 : ids[(n / 101u) % ids.size()];
    };

    for (auto [i, j] : targets) {
        float cx = i * CELL + CELL / 2.f;

        auto nTop = noise(opt.seed, i, j, 1);
        if (density > 0 && !opt.style.top.empty() && (nTop % 100) < density
            && isFree(i, j + 1) && isFree(i, j + 2)) {
            float surface = (j + 1) * CELL;
            float scale = 0.85f + static_cast<float>((nTop >> 6) % 4) * 0.1f;
            pushPiece(Role::Top, pick(opt.style.top, nTop), cx, surface + CELL / 2.f, 0.f, scale, surface);
            occupied.insert(cellKey(i, j + 1));

            if (!opt.style.accent.empty() && (nTop % 3) == 0) {
                pushPiece(Role::Accent, pick(opt.style.accent, nTop >> 3), cx, surface + 3.f, 0.f, 0.55f, surface);
            }
        }

        auto nHang = noise(opt.seed, i, j, 2);
        if (density > 0 && !opt.style.hanging.empty() && (nHang % 100) < density
            && isFree(i, j - 1) && isFree(i, j - 2)) {
            float surface = j * CELL;
            float scale = 0.85f + static_cast<float>((nHang >> 6) % 4) * 0.1f;
            pushPiece(Role::Hanging, pick(opt.style.hanging, nHang), cx, surface - CELL / 2.f, 180.f, scale, surface);
            occupied.insert(cellKey(i, j - 1));
        }
    }

    // 3. Background pass
    if (opt.background && density > 0 && !opt.style.background.empty() && !targets.empty()) {
        int minI = targets.front().first, maxI = targets.back().first;
        int maxJ = 0;
        for (auto [i, j] : targets) maxJ = std::max(maxJ, j);

        std::uint32_t bgThreshold = std::max<std::uint32_t>(3u, density / 2u);
        for (int i = minI; i <= maxI && !full(); i += 3) {
            for (int j = 1; j <= maxJ + 6 && !full(); j += 3) {
                auto n = noise(opt.seed, i, j, 3);
                if ((n % 100) >= bgThreshold) continue;

                bool clear = true;
                for (int di = -1; di <= 1; ++di)
                    for (int dj = -1; dj <= 1; ++dj)
                        clear = clear && isFree(i + di, j + dj);
                if (!clear) continue;

                float scale = 0.65f + static_cast<float>((n >> 8) % 6) * 0.12f;
                pushPiece(Role::Background, pick(opt.style.background, n),
                    i * CELL + CELL / 2.f, j * CELL + CELL / 2.f, 0.f, scale, 0.f);
            }
        }
    }

    return out;
}

} // namespace autodeco
