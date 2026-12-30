// Host probe for the Vita-only matcher, with a controllable clock.
#include "render/interp.cpp"
#include <cassert>

static std::uint64_t clockStep;
std::uint64_t bof3::os::Counter() {
    static std::uint64_t time;
    return time += clockStep;
}

int main() {
    using namespace render;
    using namespace render::interp;
    constexpr unsigned n = 300;
    Vertex v[n]{}, out[n]{};
    Command cmd[n]{};
    Frame f{v, n, n, cmd, n, n};
    for (unsigned i = 0; i < n; ++i) {
        cmd[i].kind = Cmd::kDraw;
        cmd[i].first = i;
        cmd[i].count = 1;
        v[i].x = i*2;
        g_notes.push_back({i, 0, 0, 0, i+1});
    }
    g_notes[0] = {0, 111, 2, 4, 0};
    KeepVita(f);
    g_notes[0].x += 12;
    v[0].x += 14;
    for (unsigned i = 1; i < n; ++i) v[i].x += 6;
    std::swap(g_notes[7].item, g_notes[9].item);
    v[10].x += 200;
    Stats stats{};
    assert(BuildVita(f,out,96,&stats));
    assert(stats.by_item == n-2 && stats.by_ident == 1 && stats.unmatched == 1);
    assert(out[0].x == 8 && out[3].x == 9 && out[7].x == 19 && out[9].x == 19);
    assert(out[10].x == v[10].x && v[0].x == 14);
    // Missing notes and non-draw commands must not offset the cursor.
    cmd[14].kind = Cmd::kClear;
    g_notes.erase(g_notes.begin()+13);
    KeepVita(f);
    for (auto& vertex : v) vertex.x += 8;
    assert(BuildVita(f,out,96,&stats));
    assert(stats.draws == n-1 && stats.by_item == n-3 && stats.unmatched == 0);
    assert(out[13].x == v[13].x-4 && out[15].x == v[15].x-4);
    clockStep = 6000;
    assert(!BuildVita(f,out,96,&stats));
    clockStep = 0;
    cmd[9].kind = Cmd::kGrab;
    assert(!BuildVita(f,out,96,&stats));
    cmd[9].kind = Cmd::kDraw;
    for (auto& vertex : v) vertex.x += 500;
    assert(!BuildVita(f,out,96,&stats));
}
