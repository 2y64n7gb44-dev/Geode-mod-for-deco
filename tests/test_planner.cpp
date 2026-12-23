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
    opt.style = styleByName("Tech");
    opt.density = 100;
    opt.background = false;

    // one floating block: 4 outlines, 1 top, 1 hanging
    auto one = plan({ block(5, 4) }, {}, opt);
    assert(count(one, Role::Outline) == 4);
    assert(count(one, Role::Top) == 1 && count(one, Role::Hanging) == 1);

    // two touching blocks share a face: 6 outlines
    assert(count(plan({ block(0, 3), block(1, 3) }, {}, opt), Role::Outline) == 6);

    // on the ground: no bottom outline, nothing hanging
    auto ground = plan({ block(2, 0) }, {}, opt);
    assert(count(ground, Role::Outline) == 3 && count(ground, Role::Hanging) == 0);

    // an orb above the block keeps that space clear
    Box orb { 5 * CELL, 5 * CELL, 6 * CELL, 6 * CELL, false, true };
    assert(count(plan({ block(5, 4), orb }, {}, opt), Role::Top) == 0);

    // selection: untargeted blocks get nothing
    assert(plan({ block(5, 4, false) }, {}, opt).empty());

    // running twice never stacks outlines
    std::set<ExistingKey> existing;
    for (auto const& p : one) existing.insert(makeKey(p.id, p.x, p.y, p.rotation));
    assert(count(plan({ block(5, 4) }, existing, opt), Role::Outline) == 0);

    // limit, determinism, background never on top of blocks
    opt.background = true;
    std::vector<Box> level;
    for (int i = 0; i < 300; ++i) level.push_back(block(i, (i / 10) % 4));
    auto a = plan(level, {}, opt), b = plan(level, {}, opt);
    assert(a.size() == b.size() && count(a, Role::Background) > 0);
    for (std::size_t k = 0; k < a.size(); ++k) assert(a[k].x == b[k].x && a[k].id == b[k].id);
    for (auto const& p : a) {
        if (p.role != Role::Background) continue;
        for (auto const& s : level)
            assert(!(p.x > s.left && p.x < s.right && p.y > s.bottom && p.y < s.top));
    }
    opt.maxObjects = 50;
    assert(plan(level, {}, opt).size() == 50);

    std::puts("All planner tests passed");
}
