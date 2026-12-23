#include "../src/Planner.hpp"
#include <cassert>
#include <cstdio>

using namespace autodeco;

static Box block(int i, int j, bool target = true) {
    return { i * CELL, j * CELL, (i + 1) * CELL, (j + 1) * CELL, true, target };
}

static int count(std::vector<Piece> const& v, Role r) {
    int n = 0;
    for (auto const& p : v) n += p.role == r;
    return n;
}

int main() {
    Options opt;
    opt.density = 100;

    auto one = plan({ block(5, 4) }, {}, opt);
    assert(count(one, Role::OuterBase) == 1);
    assert(count(one, Role::InnerBase) == 0); // exposed block skips inner fill
    assert(count(one, Role::LineTrim) == 4);
    assert(count(one, Role::GlowSmall) == 1);

    // Interior block gets InnerBase and no LineTrim
    auto cluster = plan({
        block(1, 1), block(2, 1), block(3, 1),
        block(1, 2), block(2, 2), block(3, 2),
        block(1, 3), block(2, 3), block(3, 3)
    }, {}, opt);
    assert(count(cluster, Role::InnerBase) == 1);

    // Duplicate existing keys are skipped
    std::set<ExistingKey> existing;
    for (auto const& p : one) existing.insert(makeKey(p.role, p.id, p.x, p.y, p.rotation));
    assert(plan({ block(5, 4) }, existing, opt).empty());

    std::puts("All planner tests passed");
}
