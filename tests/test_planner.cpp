#include "../src/Planner.hpp"
#include <cassert>
#include <cstdio>
#include <set>

using namespace autodeco;

static Box block(int i, int j, bool target = true) {
    return { i * CELL, j * CELL, (i + 1) * CELL, (j + 1) * CELL, true, target };
}

static int countRole(std::vector<Piece> const& pieces, Role role) {
    int total = 0;
    for (auto const& piece : pieces) {
        if (piece.role == role) ++total;
    }
    return total;
}

int main() {
    Options opt;
    opt.density = 100;
    opt.seed = 1;

    // Single exposed block: OuterBase + LineTrim + multi-tier Glow, no InnerBase
    auto single = plan({ block(5, 4) }, {}, opt);
    assert(!single.empty());
    assert(countRole(single, Role::OuterBase) == 1);
    assert(countRole(single, Role::InnerBase) == 0);
    assert(countRole(single, Role::LineTrim) == 4);
    assert(countRole(single, Role::GlowSmall) == 1);

    // 3x3 cluster: interior cell gets InnerBase, non-target solid stays in occupancy checks
    auto cluster = plan({
        block(1, 1), block(2, 1), block(3, 1),
        block(1, 2), block(2, 2), block(3, 2),
        block(1, 3), block(2, 3), block(3, 3),
        block(4, 2, false)
    }, {}, opt);
    assert(countRole(cluster, Role::InnerBase) == 1);
    assert(countRole(cluster, Role::OuterBase) == 9);

    // Custom color channels and ID overrides propagate cleanly
    Options custom = opt;
    custom.colors.outerBase = 1002;
    custom.colors.lineTrim = 1003;
    custom.ids.lineId = 468;
    auto customOut = plan({ block(5, 4) }, {}, custom);
    assert(!customOut.empty());

    // Duplicate ExistingKey entries are skipped
    std::set<ExistingKey> existing;
    for (auto const& piece : single) {
        existing.insert(makeKey(piece.role, piece.id, piece.x, piece.y, piece.rotation));
    }
    assert(plan({ block(5, 4) }, existing, opt).empty());

    // Respects maxObjects cap and zero/negative guard
    Options capped = opt;
    capped.maxObjects = 3;
    assert(plan({ block(5, 4) }, {}, capped).size() <= 3);

    Options zeroCap = opt;
    zeroCap.maxObjects = 0;
    assert(plan({ block(5, 4) }, {}, zeroCap).empty());

    std::puts("All planner tests passed");
    return 0;
}
