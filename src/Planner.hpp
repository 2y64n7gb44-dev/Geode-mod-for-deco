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

// Layered Modern role set
enum class Role {
    OuterTrim,     // Neon outer borders / rim strips
    CornerBracket, // Modern corner brackets / caps
    InnerBevel,    // Nested inner outline / border inset
    Pattern,       // Inner geometric details / crosses / diagonal cuts
    Stud,          // Micro rivets / dots on outer corners
    LedgeAccent,   // Minimal modern ledge spikes / tech bits on top
    HangAccent,    // Hanging rods / cables / details underneath
    GlowRim,       // Soft neon glow strips on exposed edges
    AirDetail,     // Floating modern diamonds / arrows / tiny dots
    Backdrop       // Distant vertical geometric pillars / bars
};

struct Piece {
    Role role;
    int id;
    float x, y;
    float rotation;
    float scaleX;
    float scaleY;
    bool blending;
    float surface;
};

struct ModernPreset {
    int outerTrimId = 468;      // thin rim line
    int cornerId = 468;         // corner bracket line
    int innerBevelId = 468;     // inset line
    int patternId = 17;         // cross / tech detail
    int studId = 16;            // micro dot / rivet
    int ledgeId = 18;           // small modern top accent
    int hangId = 41;            // thin cable / hanging bit
    int glowId = 505;           // neon edge glow
    int airId = 52;             // modern floating diamond / arrow
    int backdropId = 468;       // vertical BG bar
};

struct Options {
    ModernPreset palette;
    bool outerTrim = true;
    bool cornerBrackets = true;
    bool innerBevel = true;
    bool patterns = true;
    bool studs = true;
    bool ledgeAccents = true;
    bool hangAccents = true;
    bool edgeGlow = true;
    bool airDetail = true;
    bool backdrop = true;
    int density = 65;
    int seed = 1;
    int maxObjects = 5000;
};

using ExistingKey = std::tuple<int, int, int, int>;

inline ExistingKey makeKey(int id, float x, float y, float rotation) {
    int rot = static_cast<int>(std::lround(rotation)) % 360;
    if (rot < 0) rot += 360;
    return { id, static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)), rot };
}

inline ModernPreset paletteByName(std::string const& name) {
    if (name == "Neon")     return { 468, 468, 468, 17, 16, 18, 41, 505, 52, 468 };
    if (name == "Monolith") return { 468, 468, 468, 15, 16, 18, 41, 505, 52, 468 };
    if (name == "Minimal")  return { 468, 468, 468, 16, 16, 18, 41, 505, 52, 468 };
    return { 468, 468, 468, 17, 16, 18, 41, 505, 52, 468 }; // Modern (default)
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

    auto push = [&](Role role, int id, float x, float y, float rot, float sx, float sy, bool blend, float surface = 0.f) {
        if (full() || id <= 0) return;
        auto key = makeKey(id, x, y, rot);
        if (seen.count(key)) return;
        seen.insert(key);
        out.push_back({ role, id, x, y, rot, sx, sy, blend, surface });
    };

    auto const density = static_cast<std::uint32_t>(std::clamp(opt.density, 0, 100));

    // 1. Structural multi-layer block decoration
    for (auto [i, j] : targets) {
        float cx = i * CELL + CELL / 2.f;
        float cy = j * CELL + CELL / 2.f;

        bool topOpen = !hasSolid(i, j + 1);
        bool botOpen = (j > 0) && !hasSolid(i, j - 1);
        bool leftOpen = !hasSolid(i - 1, j);
        bool rightOpen = !hasSolid(i + 1, j);

        auto n = noise(opt.seed, i, j, 42);

        // A. Inner geometric pattern / tech cuts inside block
        if (opt.patterns) {
            push(Role::Pattern, opt.palette.patternId, cx, cy, 0.f, 0.5f, 0.5f, true);
            if (n % 100 < density) {
                push(Role::Pattern, opt.palette.patternId, cx - 7.f, cy - 7.f, 45.f, 0.25f, 0.25f, true);
                push(Role::Pattern, opt.palette.patternId, cx + 7.f, cy + 7.f, 45.f, 0.25f, 0.25f, true);
            }
        }

        // B. Inner nested border / dual-rim inset
        if (opt.innerBevel) {
            push(Role::InnerBevel, opt.palette.innerBevelId, cx, cy, 0.f, 0.72f, 0.72f, true);
        }

        // C. Outer neonatal edge trims on exposed sides
        if (opt.outerTrim) {
            if (topOpen)   push(Role::OuterTrim, opt.palette.outerTrimId, cx, cy + 13.5f, 0.f,   1.f, 0.4f, true);
            if (botOpen)   push(Role::OuterTrim, opt.palette.outerTrimId, cx, cy - 13.5f, 180.f, 1.f, 0.4f, true);
            if (leftOpen)  push(Role::OuterTrim, opt.palette.outerTrimId, cx - 13.5f, cy, 270.f, 1.f, 0.4f, true);
            if (rightOpen) push(Role::OuterTrim, opt.palette.outerTrimId, cx + 13.5f, cy, 90.f,  1.f, 0.4f, true);
        }

        // D. Outer Edge Glow for authentic modern neon vibe
        if (opt.edgeGlow) {
            if (topOpen)   push(Role::GlowRim, opt.palette.glowId, cx, cy + 14.f, 0.f,   1.1f, 0.5f, true);
            if (botOpen)   push(Role::GlowRim, opt.palette.glowId, cx, cy - 14.f, 180.f, 1.1f, 0.5f, true);
            if (leftOpen)  push(Role::GlowRim, opt.palette.glowId, cx - 14.f, cy, 270.f, 1.1f, 0.5f, true);
            if (rightOpen) push(Role::GlowRim, opt.palette.glowId, cx + 14.f, cy, 90.f,  1.1f, 0.5f, true);
        }

        // E. Corner brackets & rivets at outer exposed corners
        if (opt.cornerBrackets) {
            if (topOpen && leftOpen)  push(Role::CornerBracket, opt.palette.cornerId, cx - 11.f, cy + 11.f, 315.f, 0.45f, 0.45f, true);
            if (topOpen && rightOpen) push(Role::CornerBracket, opt.palette.cornerId, cx + 11.f, cy + 11.f, 45.f,  0.45f, 0.45f, true);
            if (botOpen && leftOpen)  push(Role::CornerBracket, opt.palette.cornerId, cx - 11.f, cy - 11.f, 225.f, 0.45f, 0.45f, true);
            if (botOpen && rightOpen) push(Role::CornerBracket, opt.palette.cornerId, cx + 11.f, cy - 11.f, 135.f, 0.45f, 0.45f, true);
        }

        if (opt.studs) {
            if (topOpen && leftOpen)  push(Role::Stud, opt.palette.studId, cx - 11.f, cy + 11.f, 0.f, 0.4f, 0.4f, true);
            if (topOpen && rightOpen) push(Role::Stud, opt.palette.studId, cx + 11.f, cy + 11.f, 0.f, 0.4f, 0.4f, true);
            if (botOpen && leftOpen)  push(Role::Stud, opt.palette.studId, cx - 11.f, cy - 11.f, 0.f, 0.4f, 0.4f, true);
            if (botOpen && rightOpen) push(Role::Stud, opt.palette.studId, cx + 11.f, cy - 11.f, 0.f, 0.4f, 0.4f, true);
        }

        // F. Ledge Top Accents
        if (opt.ledgeAccents && topOpen && (n % 100 < density) && isFree(i, j + 1)) {
            float surface = (j + 1) * CELL;
            push(Role::LedgeAccent, opt.palette.ledgeId, cx, surface + 4.f, 0.f, 0.5f, 0.5f, true, surface);
            occupied.insert(cellKey(i, j + 1));
        }

        // G. Underhang / Hanging details
        if (opt.hangAccents && botOpen && ((n >> 2) % 100 < (density / 2u)) && isFree(i, j - 1)) {
            float surface = j * CELL;
            push(Role::HangAccent, opt.palette.hangId, cx, surface - 5.f, 180.f, 0.55f, 0.55f, true, surface);
            occupied.insert(cellKey(i, j - 1));
        }
    }

    // 2. Air / Ambient particles & floating geometric shapes
    if (opt.airDetail && density > 0 && !targets.empty()) {
        int minI = targets.front().first, maxI = targets.back().first;
        int maxJ = 0;
        for (auto [i, j] : targets) maxJ = std::max(maxJ, j);

        for (int i = minI - 2; i <= maxI + 2 && !full(); i += 3) {
            for (int j = 1; j <= maxJ + 4 && !full(); j += 3) {
                if (solid.count(cellKey(i, j))) continue;
                auto n = noise(opt.seed, i, j, 99);
                if (n % 100 >= (density / 2u)) continue;

                float cx = i * CELL + CELL / 2.f + static_cast<float>((n % 7) - 3) * 3.f;
                float cy = j * CELL + CELL / 2.f + static_cast<float>(((n >> 3) % 7) - 3) * 3.f;

                float scale = 0.35f + static_cast<float>((n >> 6) % 3) * 0.12f;
                push(Role::AirDetail, opt.palette.airId, cx, cy, static_cast<float>((n >> 4) % 4) * 45.f, scale, scale, true);
            }
        }
    }

    // 3. Modern architectural backdrop / vertical pillars
    if (opt.backdrop && density > 0 && !targets.empty()) {
        int minI = targets.front().first, maxI = targets.back().first;
        int minJ = targets.front().second, maxJ = minJ;
        for (auto [i, j] : targets) {
            minJ = std::min(minJ, j);
            maxJ = std::max(maxJ, j);
        }

        int stepX = density >= 70 ? 3 : 5;
        for (int i = minI - 3; i <= maxI + 3 && !full(); i += stepX) {
            auto n = noise(opt.seed, i, maxJ, 101);
            if (n % 100 >= density) continue;

            float x = i * CELL + CELL / 2.f;
            float y = (minJ + maxJ) * CELL / 2.f;

            float barHeight = 2.0f + static_cast<float>((n >> 4) % 4) * 1.5f;
            push(Role::Backdrop, opt.palette.backdropId, x, y, 90.f, barHeight, 0.45f, true);
        }
    }

    return out;
}

} // namespace autodeco
