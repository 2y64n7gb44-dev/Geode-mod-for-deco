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
    Fill,
    InnerDetail,
    ThinOutline,
    ContrastOutline,
    Extrude3D,
    Glow
};

struct Piece {
    Role role;
    int id;
    float x, y;
    float rotation;
    float scaleX;
    float scaleY;
    bool blending;
};

struct ModernIds {
    int fillId = 211;
    int innerGearId = 85;
    int innerSlopeId = 19;
    int thinOutlineId = 468;
    int contrastOutlineId = 468;
    int extrudeId = 211;
    int glowId = 505;
};

struct Colors {
    int fill = 1004;
    int thinOutline = 1011;
    int innerDetail = 1004;
    int contrastOutline = 1001;
    int extrude = 1007;
    int glow = 1012;
};

struct Options {
    ModernIds ids;
    Colors colors;
    bool fill = true;
    bool innerDetail = true;
    bool thinOutline = true;
    bool contrastOutline = true;
    bool extrude3D = true;
    bool glow = true;
    int density = 50;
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
    auto push = [&](Role role, int id, float x, float y, float rot, float sx, float sy, bool blend) {
        if (full() || id <= 0) return;
        auto key = makeKey(role, id, x, y, rot);
        if (seen.count(key)) return;
        seen.insert(key);
        out.push_back({ role, id, x, y, rot, sx, sy, blend });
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

        // 1. Base fill
        if (opt.fill) {
            push(Role::Fill, opt.ids.fillId, cx, cy, 0.f, 1.f, 1.f, false);
        }

        // 2. Inner details
        auto n = noise(opt.seed, i, j, 11);
        if (opt.innerDetail) {
            if (density > 0 && (n % 100) < density) {
                push(Role::InnerDetail, opt.ids.innerGearId, cx, cy, 0.f, 0.55f, 0.55f, false);
            }
            if (topOpen && leftOpen) {
                push(Role::InnerDetail, opt.ids.innerSlopeId, cx - 6.f, cy + 6.f, 0.f, 0.45f, 0.45f, false);
            }
        }

        // 3. Contrast outline (one Z-layer below thin outline)
        if (opt.contrastOutline) {
            if (topOpen)   push(Role::ContrastOutline, opt.ids.contrastOutlineId, cx, cy + 14.5f, 0.f,   1.f, 0.65f, false);
            if (botOpen)   push(Role::ContrastOutline, opt.ids.contrastOutlineId, cx, cy - 14.5f, 180.f, 1.f, 0.65f, false);
            if (leftOpen)  push(Role::ContrastOutline, opt.ids.contrastOutlineId, cx - 14.5f, cy, 270.f, 1.f, 0.65f, false);
            if (rightOpen) push(Role::ContrastOutline, opt.ids.contrastOutlineId, cx + 14.5f, cy, 90.f,  1.f, 0.65f, false);
        }

        // 4. Thin bright outline
        if (opt.thinOutline) {
            if (topOpen)   push(Role::ThinOutline, opt.ids.thinOutlineId, cx, cy + 15.f, 0.f,   1.f, 0.25f, true);
            if (botOpen)   push(Role::ThinOutline, opt.ids.thinOutlineId, cx, cy - 15.f, 180.f, 1.f, 0.25f, true);
            if (leftOpen)  push(Role::ThinOutline, opt.ids.thinOutlineId, cx - 15.f, cy, 270.f, 1.f, 0.25f, true);
            if (rightOpen) push(Role::ThinOutline, opt.ids.thinOutlineId, cx + 15.f, cy, 90.f,  1.f, 0.25f, true);
        }

        // 5. 3D extrusion offset
        if (opt.extrude3D) {
            if (rightOpen) push(Role::Extrude3D, opt.ids.extrudeId, cx + 16.f, cy - 6.f, 0.f, 0.35f, 0.95f, false);
            if (botOpen)   push(Role::Extrude3D, opt.ids.extrudeId, cx + 6.f, cy - 16.f, 0.f, 0.95f, 0.35f, false);
        }

        // 6. Low-opacity glow on outer edges
        if (opt.glow && (topOpen || leftOpen || rightOpen)) {
            push(Role::Glow, opt.ids.glowId, cx, cy, 0.f, 1.25f, 1.25f, true);
        }
    }

    return out;
}

} // namespace autodeco
