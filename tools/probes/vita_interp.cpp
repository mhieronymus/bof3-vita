// Host probe for the Vita-only matcher, with a controllable clock.
#include "render/interp.cpp"
#include <cassert>
#include <cstdlib>

static std::uint64_t clockStep;
std::uint64_t bof3::os::Counter() {
    static std::uint64_t time;
    return time += clockStep;
}
std::uint64_t bof3::os::CounterFrequency() { return 1000000; }
std::uint32_t bof3::os::GetEnv(const char*, char*, std::uint32_t) { return 0; }
void bof3::memory_refused::Say(const char*) { std::abort(); }
void bof3::Log(const char*, ...) { std::abort(); }

// Two instances of the same model use identical texture coordinates. Their
// depth order reverses, and the next frame uses the other packet pool.
static void Models(unsigned draws, float turn, bool upright = false) {
    using namespace render;
    using namespace render::interp;
    SetOn(true);
    constexpr U faces = 6, pool = 0x10000, quads = 0x800000;
    Surface page{};
    page.width = page.height = 256;
    TexVersion tex{&page};
    std::vector<Vertex> v(draws * 6), out(v.size());
    std::vector<Command> cmds(draws);
    Frame f{v.data(), draws * 6, draws * 6, cmds.data(), draws, draws};
    auto record = [&](bool next) {
        ForgetDraws();
        const U base = next ? 2 * pool : pool;
        ForgetPrims(base, base + pool);
        for (U tree = 0; tree < 2; ++tree) {
            const U packet = base + tree * faces * 0x48;
            if (upright) TagCell(packet, packet + faces * 0x48, 0x400000 + tree, 1);
            else TagModel(packet, faces, 0x400000 + tree, quads, 0x28);
            assert(FieldItem(packet + 0x48) - FieldItem(packet) == (upright ? 0x48 : 0x28));
        }
        for (U i = 0; i < draws; ++i) {
            auto& cmd = cmds[i];
            cmd.kind = Cmd::kDraw;
            cmd.first = i * 6;
            cmd.count = 6;
            cmd.state.texture = &tex;
            U face = i;
            if (next && i < faces * 2)
                face = upright ? (i + faces) % (2 * faces) : faces * 2 - 1 - i;
            if (i < faces * 2) NoteItem(i, FieldItem(base + face * 0x48));
            else NoteItem(i, i + 1);
            for (U k = 0; k < 6; ++k) {
                auto& p = v[cmd.first + k];
                p.u = k == 1 || k == 3 || k == 5;
                p.v = k == 2 || k == 4 || k == 5;
                p.x = face * 6 + 12 * p.u + (next ? 6 : 0);
                // Every panel in one MapCell_DrawUprights record shares
                // the same top and base on its inner edge.
                if (upright && i < faces * 2 && !p.u)
                    p.x = (face / faces) * 36 + (next ? 6 : 0);
                p.y = 20 * p.v + (next ? turn * p.u : 0);
                p.rhw = next ? 0.25f : 0.5f;
            }
        }
    };
    record(false);
    assert(!FieldItem(pool + 2 * faces * 0x48));
    if (!upright) assert(!FieldItem(pool + 1));
    KeepFrame(f);
    record(true);
    assert(FieldItem(pool) == FieldItem(2 * pool));
    assert(FieldItem(pool) != FieldItem(pool + faces * 0x48));
    ForgetPrims(pool, 2 * pool);
    assert(!FieldItem(pool) && FieldItem(2 * pool));
    Stats stats{};
    assert(BuildFrame(f, out.data(), 96, &stats));
    assert(stats.by_item == draws && !stats.unmatched);
    for (U i = 0; i < v.size(); ++i) {
        assert(out[i].x == v[i].x - 3);
        assert(out[i].y == v[i].y - turn * 0.5f * v[i].u);
        assert(out[i].rhw == 0.375f);
    }
    if (draws > kSmallFrame) {
        // Simulate a changed model in the same object slot.
        g_notes[0].item += 0x1000;
        assert(BuildFrame(f, out.data(), 96, &stats));
        assert(stats.unmatched == 1 && out[0].x == v[0].x);
    }
    SetOn(false);
    TagCell(2 * pool, 2 * pool + 0x48, 0x400000, 1);
    assert(!FieldItem(2 * pool));
}

// RunCell can emit a mixture of draw modes, flat, shaded and textured
// polygons. The record's byte offsets survive changes to every other
// record's location, including the wrap from the higher packet pool.
static void CellPackets() {
    using namespace render;
    using namespace render::interp;
    SetOn(true);
    constexpr U pool = 0x10000, high = 2 * pool, record = 0x900000;
    constexpr U count = 300;
    std::vector<Vertex> v(count * 6), out(v.size());
    std::vector<Command> cmds(count);
    Frame f{v.data(), count * 6, count * 6, cmds.data(), count, count};
    auto recordFrame = [&](bool next) {
        ForgetDraws();
        const U base = next ? pool : high;
        ForgetPrims(base, base + pool);
        // Move two adjacent wall panels past a run of identical panels.
        // Like the bridge fence, each has its own record of kind 0x42.
        // The second packet of a shaded record follows a draw mode.
        const U first = next ? 0x48 : 0, second = 0x48 - first;
        TagCell(base, base + 0x48, next ? record + 64 : record, 0x42);
        TagCell(base + 0x48, base + 0x90, next ? record : record + 64, 0x42);
        TagCell(base + 0x90, base + 0xe0, record + 4, 0x21);
        TagCell(base + 0xe0, base + 0x118, record + 8, 0x11);
        // Two individually culled quads. The first is absent on pass two.
        if (!next) TagCell(base + 0x118, base + 0x160, record + 12, 0x28);
        const U survivor = next ? 0x118 : 0x160;
        TagCell(base + survivor, base + survivor + 0x48, record + 32, 0x28);
        const U offsets[] = {first, second, 0x9c, 0xe0, survivor};
        for (U i = 0; i < count; ++i) {
            const U face = next ? (i + 15) % count : i;
            auto& cmd = cmds[i];
            cmd.kind = Cmd::kDraw;
            cmd.first = i * 6;
            cmd.count = 6;
            NoteItem(i, face < 5 ? FieldItem(base + offsets[face]) : face + 1);
            for (U k = 0; k < 6; ++k) {
                auto& p = v[cmd.first + k];
                p.x = float(face * 2 + k + (next ? 8 : 0));
                p.y = float(k + (next ? 4 : 0));
                p.u = face == 4 && next ? 0.25f : 0.f;
            }
        }
    };
    recordFrame(false);
    KeepFrame(f);
    recordFrame(true);
    assert(FieldItem(high + 0x160) == FieldItem(pool + 0x118));
    assert(FieldItem(high + 0x118) != FieldItem(pool + 0x118));
    assert(!FieldItem(pool + 0x160));
    Stats stats{};
    assert(BuildFrame(f, out.data(), 96, &stats));
    assert(stats.by_item == count && stats.unmatched == 0);
    for (U i = 0; i < v.size(); ++i) {
        assert(out[i].x == v[i].x - 4 && out[i].y == v[i].y - 2);
        assert(out[i].u == v[i].u);
    }
    ForgetPrims(high, high + pool);
    TagCell(high, high + 0x48, record, 0x40);
    assert(FieldItem(high) != FieldItem(pool + 0x48));
    TagCell(high + 0x48, high + 0x48, record + 20, 4);
    assert(!FieldItem(high + 0x48));
    SetOn(false);
}

// Two identical props and an actor change depth order relative to terrain.
// A pan moves both props; one also moves independently on the next step.
static void Sprites(unsigned draws) {
    using namespace render;
    using namespace render::interp;
    SetOn(true);
    Surface page{}, pose{};
    TexVersion tex{}, other{};
    tex.surface = &page;
    other.surface = &pose;
    std::vector<Vertex> v(draws * 6), out(v.size());
    std::vector<Command> cmds(draws);
    Frame f{v.data(), draws * 6, draws * 6, cmds.data(), draws, draws};
    constexpr U a = 0x3000, b = 0x1000, actor = 0x2000;
    auto record = [&](U step) {
        ForgetDraws();
        const U base = step % 2 ? 0x10000 : 0x20000;
        ForgetPrims(base, base + 0x10000);
        U ground = 0;
        for (U i = 0; i < draws; ++i) {
            auto& c = cmds[i];
            c.kind = Cmd::kDraw;
            c.first = i * 6;
            c.count = 6;
            const U slot = step % 2 ? draws - 1 - i : i;
            const U id = slot == 1 ? a : slot == 3 ? b : slot == 6 ? actor : 0;
            c.state.texture = id == actor && step == 1 ? &other : &tex;
            const float x = 80 + (id ? slot : ground) * 4 + step * 8 + (id == b && step == 2 ? 16 : 0);
            const float y = 110 - step * 4;
            if (id) {
                const U packet = base + i * 32;
                TagPrim(packet, id);
                NoteDraw(i, ObjectOf(packet), x, y);
            } else NoteItem(i, ++ground);
            for (U k = 0; k < c.count; ++k) {
                auto& p = v[c.first + k];
                // The new pose has a different extent relative to the feet.
                p.x = x + (k & 1) * 16 - (id == actor && step == 1 ? 6 : 0);
                p.y = y - (k % 3) * 8;
            }
        }
    };
    for (U step = 0; step < 3; ++step) {
        record(step);
        if (step) {
            Stats stats{};
            assert(BuildFrame(f, out.data(), 96, &stats));
            assert(stats.by_ident == 3);
            for (const auto& n : g_notes) if (n.object) {
                for (U k = 0; k < 6; ++k) {
                    const U j = cmds[n.index].first + k;
                    assert(out[j].x == v[j].x - (step == 2 && n.object == b ? 12 : 4));
                    assert(out[j].y == v[j].y + 2);
                }
            }
        }
        KeepFrame(f);
    }
    if (draws > kSmallFrame) {
        // A new pose alone must not break the match. The actor can
        // follow a prop into its old spot without exchanging places.
        cmds[6].state.texture = &other;
        g_notes[1].x -= 8;
        for (U k = 0; k < 6; ++k) v[cmds[1].first + k].x -= 8;
        g_notes[6].x -= 20;
        for (U k = 0; k < 6; ++k) v[cmds[6].first + k].x -= 26;
        Stats stats{};
        assert(BuildFrame(f, out.data(), 96, &stats));
        assert(stats.by_ident == 3 && !stats.relabelled);
        assert(out[cmds[6].first].x == v[cmds[6].first].x + 10);
        record(2);

        // The game can put different party members in the same slots
        // after a battle. The two figures themselves did not move.
        std::swap(g_notes[1].object, g_notes[3].object);
        assert(BuildFrame(f, out.data(), 96, &stats));
        assert(stats.relabelled == 2 && stats.by_ident == 1);
        for (U j = 0; j < v.size(); ++j)
            assert(out[j].x == v[j].x && out[j].y == v[j].y);
        std::swap(g_notes[1].object, g_notes[3].object);

        // A newly visible prop has no old position, even when it shares
        // the old texture. A teleport must also stay at its destination.
        g_notes[1].object = 0x4000;
        g_notes[3].x += 200;
        for (U k = 0; k < 6; ++k) {
            v[cmds[1].first + k].x += 8;
            v[cmds[3].first + k].x += 200;
        }
        assert(BuildFrame(f, out.data(), 96, &stats));
        assert(stats.by_ident == 1 && stats.unmatched == 2);
        for (U i : {1u, 3u})
            assert(out[cmds[i].first].x == v[cmds[i].first].x);
    }
    SetOn(false);
}

// The play clock adds or removes two dots in front of repeated UI pieces.
// Each piece still has the same position, including on the blink frame.
static void MenuBlink() {
    using namespace render;
    using namespace render::interp;
    SetOn(true);
    constexpr U count = 300;
    Surface page{};
    TexVersion tex{&page};
    std::vector<Vertex> v(count * 6), out(count * 6);
    std::vector<Command> cmds(count);
    Frame f{v.data(), 0, count * 6, cmds.data(), 0, count};
    auto menu = [&](bool dots, int shift, int slide = 0, bool pad = false) {
        ForgetDraws();
        f.n_vertices = f.n_commands = 0;
        auto quad = [&](int x, int y, float u) {
            auto& cmd = cmds[f.n_commands++];
            cmd.kind = Cmd::kDraw;
            cmd.state.texture = &tex;
            cmd.first = f.n_vertices;
            cmd.count = 6;
            for (U j = 0; j < 6; ++j) {
                auto& p = v[f.n_vertices++];
                p.x = float(x + (j == 1 || j >= 4 ? 16 : 0));
                p.y = float(y + (j == 2 || j == 3 || j == 5 ? 16 : 0));
                p.u = u;
            }
        };
        for (int i = 0; i < 200; ++i) quad(i % 20 * 32, i / 20 * 32, 0);
        if (dots) {
            quad(140, 50, 0.125f);
            quad(140, 58, 0.125f);
        }
        for (int i = 0; i < 6; ++i) quad(80 + i * 16 + slide, 64, 0.25f);
        for (int i = 0; i < 7; ++i) quad(250 + i * 16, 44, 0.5f);
        quad(320 + shift, 180, 0.75f);
        if (pad) {
            quad(450, 180, 1);
            quad(466, 180, 1);
        }
    };
    menu(false, 0);
    KeepFrame(f);
    for (bool dots : {true, false}) {
        menu(dots, dots ? 8 : 0);
        Stats stats{};
        assert(BuildFrame(f, out.data(), 96, &stats));
        for (U i = 0; i < f.n_vertices; ++i) {
            // A separate sliding window must still move halfway.
            if (v[i].u == 0.75f) assert(out[i].x == v[i].x + (dots ? -4 : 4));
            else assert(out[i].x == v[i].x);
            assert(out[i].y == v[i].y);
        }
        KeepFrame(f);
    }
    // A real slide can move by exactly one tile. With the draw list
    // aligned, a neighbour at the same position must not stop the slide.
    menu(false, 0, 16);
    assert(BuildFrame(f, out.data(), 96, nullptr));
    for (U i = 0; i < f.n_vertices; ++i)
        if (v[i].u == 0.25f) assert(out[i].x == v[i].x - 8);
    // Two other draws disappear as the dots appear: unchanged total.
    menu(false, 0, 0, true);
    KeepFrame(f);
    menu(true, 0);
    assert(BuildFrame(f, out.data(), 96, nullptr));
    for (U i = 0; i < f.n_vertices; ++i)
        assert(out[i].x == v[i].x && out[i].y == v[i].y);
    SetOn(false);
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
    Models(32, 8);
    Models(300, 0);
    Models(300, 8);
    Models(32, 8, true);
    Models(300, 0, true);
    Models(300, 8, true);
    CellPackets();
    Sprites(32);
    Sprites(300);
    MenuBlink();
}
