// Run real effect builders and GPU setters against a small recording packet pool.
#include "bof3/symbols.gen.h"
#include "game/screen_fill.h"
#include <bit>
#include <cstring>

[[noreturn]] static void Finish(int code) {
    asm volatile("mov r0,%0\n movs r7,#1\n svc #0" : : "r"(code) : "r0","r7","memory");
    __builtin_unreachable();
}

namespace bof3 {
[[noreturn]] void Fatal(const char*, ...) { Finish(90); }
namespace image {
std::uintptr_t g_window;
std::uint32_t g_runBase = kBase;
[[noreturn]] void ImageBaseUnset() { Finish(91); }
}
}
namespace scenario_harness { bool g_active; }
extern unsigned g_live;
extern bool g_fills_armed;
alignas(16) static unsigned char memory[0xa00000];
static unsigned char* const pool = memory + 0x1000;

extern "C" void Gfx_CommitPrim(unsigned, unsigned size) {
    Gfx_PacketNext = Gfx_PacketNext + size;
    if (Gfx_PacketNext.Native() > pool + 256) Finish(92);
}

static float Read(const unsigned char* p) {
    float v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

static void Check(int pad, int rows) {
    const float top = rows ? -16.5f : 0.0f;
    Gfx_PacketNext = pool;
    EffectKind11_DrawShade();
    const auto* p = pool + 12;
    if (Gfx_PacketNext.Native() != p + 0x44 || p[7] != 0x3a) Finish(1);
    for (unsigned i = 0; i < 4; ++i) {
        const auto* v = p + 16*i;
        if (v[4] || v[5] || v[6] || Read(v+16) != 0.01f) Finish(2);
        if (Read(v+8) != (i & 1 ? 320+pad : -pad)) Finish(3);
        if (Read(v+12) != (i < 2 ? top : 320)) Finish(4);
    }

    Gfx_PacketNext = pool;
    EffectKind38_DrawTint();
    if (p[7] != 0x62 || p[4] != 10 || p[5] != 20 || p[6] != 30) Finish(5);
    if ((!pad && std::bit_cast<unsigned>(Read(p+8))) || (!rows && std::bit_cast<unsigned>(Read(p+12)))) Finish(13);
    if (Read(p+8) != -pad || Read(p+12) != top) Finish(6);
    if (Read(p+20) != 320+2*pad || Read(p+12)+Read(p+24) != 240+rows) Finish(7);
    // The FBO excludes the top edge when it falls on the first sample.
    // The shader adds 0.5 in 2x coordinates before the viewport scales them.
    if (rows) for (int scale = 1; scale <= 2; ++scale) {
        const float first = (Read(p+12)+rows+0.25f)*scale;
        if (first >= 0.5f || first+Read(p+24)*scale < 272*scale-0.5f) Finish(14);
    }

    Gfx_PacketNext = pool;
    EffectKind12_DrawGradient();
    if (Read(p+12) != 0 || Read(p+28) != 0 || Read(p+44) != 100 || Read(p+60) != 100) Finish(8);

    Gfx_PacketNext = pool;
    EffectKindAA_DrawFill(127);
    const auto* lower = p + 0x44;
    if (Read(p+12) != top || Read(p+44) != 120 || Read(lower+12) != 120 || Read(lower+44) != 240+rows) Finish(9);

    const int right = (rows ? 320 : 319) + pad;
    const int bottom = rows ? 256 : 239;
    screen_fill::F4(pool, 319, 239);
    if (Read(pool+8) != -pad || Read(pool+12) != top || Read(pool+44) != right || Read(pool+48) != bottom) Finish(10);
    screen_fill::G4(pool, 319, 0, 239, true);
    if (Read(pool+8) != right || Read(pool+12) != top || Read(pool+56) != -pad || Read(pool+60) != bottom) Finish(11);
    screen_fill::Tile(pool, 960);
    if (Read(pool+20) != 960 || Read(pool+12) != top || Read(pool+24) != 240+rows-top) Finish(12);
}

extern "C" void _start() {
    bof3::image::g_window = reinterpret_cast<std::uintptr_t>(memory);
    Sprite_Current = memory + 0x2000;
    Sprite_Current[0x5d] = 10;
    Sprite_Current[0x5e] = 20;
    Sprite_Current[0x5f] = 30;
    g_live = 80;
    Check(0, 0); // self-tests, before fills are armed
    g_fills_armed = true;
    Check(80, 16);
    g_live = 53;
    Check(53, 0);
    g_live = 0;
    Check(0, 0);
    Finish(0);
}
