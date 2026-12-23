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

enum class Role {
    OuterBase,
    InnerBase,
    LineTrim,
    AccentBlock,
    GlowSmall,
    GlowMid,
    GlowLarge,
    Detail
};

struct Piece {
    Role role;
    int id;
    float x, y;
    float rotation;
    float scaleX;
    float scaleY;
    bool blending;
    float opacity = 1.f;
};

struct ModernIds {
    int outerBaseId = 211;
    int innerBaseId = 211;
    int lineId = 468;
    int accentId = 211;
    int glowId = 505;
    int detailId = 18;
};

struct Colors {
    int outerBase = 1004;
    int innerBase = 1007;   // darker than outerBase
    int lineTrim = 1011;    // clean accent line (e.g. blue/cyan)
    int accentBlock = 1012; // hue-shifted outer accent
    int glow = 1011;        // blended low-opacity glow
    int detail = 1001;
};

struct Options {
    ModernIds ids;
    Colors colors;
    bool outerBase = true;
    bool innerBase = true;
    bool lineTrim = true;
    bool accentBlocks = true;
    bool glow = true;
    bool details = true;
    int density = 35;
    int seed = 1;
    int maxObjects = 4000;
};

using ExistingKey = std::tuple<int, int, int, int, int>;

inline ExistingKey makeKey(Role role, int id, float x, float y, float rotation) {
    int rot = static_cast<int>(std::lround(rotation)) % 360;
    if (rot < 0) rot += 360;
    return {
        static_cast<int>(role),
        id,
        static_cast<int>(std::lround(x)),
        static_cast<int>(std::lround(y)),
        rot
    };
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

    if (opt.maxObjects <= 0) return {};

    std::unordered_set<std::uint64_t> solid, targetSet;
    std::vector<std::pair<int, int>> targets;

    for (auto const& b : boxes) {
        int i0 = cellOf(b.left + 1.f);
        int i1 = std::max(i0, cellOf(b.right - 1.f));
        int j0 = cellOf(b.bottom + 1.f);
        int j1 = std::max(j0, cellOf(b.top - 1.f));
        if (i1 - i0 > 200 || j1 - j0 > 200) continue;

        bool aligned = onGrid(b.left) && onGrid(b.right) && onGrid(b.bottom) && onGrid(b.top)
            && (b.right - b.left) > (CELL - 1.f) && (b.top - b.bottom) > (CELL - 1.f);
        if (!b.solid || !aligned) continue;

        for (int i = i0; i <= i1; ++i) {
            for (int j = j0; j <= j1; ++j) {
                solid.insert(cellKey(i, j));
                if (b.target && targetSet.insert(cellKey(i, j)).second) {
                    targets.emplace_back(i, j);
                }
            }
        }
    }

    if (targets.empty()) return {};

    std::sort(targets.begin(), targets.end());
    std::vector<Piece> out;
    out.reserve(std::min<std::size_t>(targets.size() * 6, static_cast<std::size_t>(opt.maxObjects)));
    std::set<ExistingKey> seen = existing;

    auto full = [&] { return static_cast<int>(out.size()) >= opt.maxObjects; };
    auto hasSolid = [&](int i, int j) { return solid.count(cellKey(i, j)) > 0; };
    auto push = [&](Role role, int id, float x, float y, float rot, float sx, float sy, bool blend, float opacity = 1.f) {
        if (full() || id <= 0) return;
        auto key = makeKey(role, id, x, y, rot);
        if (seen.count(key)) return;
        seen.insert(key);
        out.push_back({ role, id, x, y, rot, sx, sy, blend, opacity });
    };

    auto const density = static_cast<std::uint32_t>(std::clamp(opt.density, 0, 100));

    for (auto [i, j] : targets) {
        if (full()) break;

        float cx = i * CELL + CELL * 0.5f;
        float cy = j * CELL + CELL * 0.5f;

        bool topOpen = !hasSolid(i, j + 1);
        bool botOpen = (j > 0) && !hasSolid(i, j - 1);
        bool leftOpen = !hasSolid(i - 1, j);
        bool rightOpen = !hasSolid(i + 1, j);
        bool exposed = topOpen || botOpen || leftOpen || rightOpen;

        auto n = noise(opt.seed, i, j, 17);

        // 1. Base (outer shell + darker inner fill)
        if (opt.outerBase) {
            push(Role::OuterBase, opt.ids.outerBaseId, cx, cy, 0.f, 1.f, 1.f, false, 1.f);
        }
        if (opt.innerBase && !exposed) {
            push(Role::InnerBase, opt.ids.innerBaseId, cx, cy, 0.f, 0.75f, 0.75f, false, 1.f);
        }

        // 2. Clean outer trim lines on exposed faces
        if (opt.lineTrim) {
            if (topOpen)   push(Role::LineTrim, opt.ids.lineId, cx, cy + 14.5f, 0.f,   1.f, 0.3f, true, 0.9f);
            if (botOpen)   push(Role::LineTrim, opt.ids.lineId, cx, cy - 14.5f, 180.f, 1.f, 0.3f, true, 0.9f);
            if (leftOpen)  push(Role::LineTrim, opt.ids.lineId, cx - 14.5f, cy, 270.f, 1.f, 0.3f, true, 0.9f);
            if (rightOpen) push(Role::LineTrim, opt.ids.lineId, cx + 14.5f, cy, 90.f,  1.f, 0.3f, true, 0.9f);
        }

        // 3. Occasional accent blocks on exposed edges
        if (opt.accentBlocks && exposed && density > 0 && (n % 100) < (density / 2u)) {
            push(Role::AccentBlock, opt.ids.accentId, cx, cy, 0.f, 0.85f, 0.85f, true, 0.55f);
        }

        // 4. Three-tier low-opacity blended glow (0.6, 1.0, 1.8)
        if (opt.glow && exposed) {
            push(Role::GlowSmall, opt.ids.glowId, cx, cy, 0.f, 0.6f, 0.6f, true, 0.2f);
            if (density > 0 && (n % 100) < density) {
                push(Role::GlowMid, opt.ids.glowId, cx, cy, 0.f, 1.0f, 1.0f, true, 0.2f);
            }
            if ((topOpen && leftOpen) || (topOpen && rightOpen)) {
                push(Role::GlowLarge, opt.ids.glowId, cx, cy, 0.f, 1.8f, 1.8f, true, 0.2f);
            }
        }

        // 5. Light details without over-decorating
        if (opt.details && topOpen && density > 0 && ((n >> 3) % 100) < density) {
            push(Role::Detail, opt.ids.detailId, cx, cy + 12.f, 0.f, 0.45f, 0.45f, true, 0.85f);
        }
    }

    return out;
}

} // namespace autodeco
