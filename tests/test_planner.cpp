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
    opt.palette = paletteByName("Modern");
    opt.density = 100;
    opt.backdrop = false;

    // one floating block: fill, shadow, and three outer highlights
    auto one = plan({ block(5, 4) }, {}, opt);
    assert(count(one, Role::Fill) == 1);
    assert(count(one, Role::Shadow) == 1);
    assert(count(one, Role::Highlight) == 3);

    // two touching blocks share a face: outer highlights omit the shared seams
    assert(count(plan({ block(0, 3), block(1, 3) }, {}, opt), Role::Highlight) == 4);

    // on the ground: no bottom shadow
    auto ground = plan({ block(2, 0) }, {}, opt);
    assert(count(ground, Role::Highlight) == 3 && count(ground, Role::Shadow) == 0);

    // a non-solid object adds occupied space but does not become a backdrop target
    Box orb { 5 * CELL, 5 * CELL, 6 * CELL, 6 * CELL, false, true };
    assert(count(plan({ block(5, 4), orb }, {}, opt), Role::Fill) == 1);

    // selection: untargeted blocks get nothing
    assert(plan({ block(5, 4, false) }, {}, opt).empty());

    // running twice never stacks pieces
    std::set<ExistingKey> existing;
    for (auto const& p : one) existing.insert(makeKey(p.id, p.x, p.y, p.rotation));
    assert(plan({ block(5, 4) }, existing, opt).empty());

    // limit, determinism, background never on top of blocks
    opt.backdrop = true;
    std::vector<Box> level;
    for (int i = 0; i < 300; ++i) level.push_back(block(i, (i / 10) % 4));
    auto a = plan(level, {}, opt), b = plan(level, {}, opt);
    assert(a.size() == b.size() && count(a, Role::Backdrop) > 0);
    for (std::size_t k = 0; k < a.size(); ++k) assert(a[k].x == b[k].x && a[k].id == b[k].id);
    for (auto const& p : a) {
        if (p.role != Role::Backdrop) continue;
        for (auto const& s : level)
            assert(!(p.x > s.left && p.x < s.right && p.y > s.bottom && p.y < s.top));
    }
    opt.maxObjects = 50;
    assert(plan(level, {}, opt).size() == 50);

    std::puts("All planner tests passed");
}
