// Freestanding ARM probe. Exercise the game's D3D callers against a
// recording vtable, with an image whose base has nonzero low bits.
#include "bof3/symbols.gen.h"
#include "game/d3d_lines.h"
#include "render/render_shim.h"

[[noreturn]] static void Finish(int code) {
    asm volatile("mov r0,%0\n movs r7,#1\n svc #0" : : "r"(code) : "r0","r7","memory");
    __builtin_unreachable();
}

namespace bof3 {
[[noreturn]] void Fatal(const char*, ...) { Finish(10); }
namespace image {
std::uintptr_t g_window;
std::uint32_t g_runBase = kBase;
[[noreturn]] void ImageBaseUnset() { Finish(11); }
}
}

alignas(16) static unsigned char memory[0x800000];
static void* methods[32];
static void** device = methods;
static unsigned calls;
// This probe supplies a converted row. Trying to allocate or convert one
// would mean that the real D3D caller read the wrong based pointer.
extern "C" void* Crt_malloc(unsigned) { Finish(12); }
bool render::StpTexels() { Finish(13); }
static void Palette() {
    static render::Surface page;
    static std::uint16_t colors[1024];
    Gfx_PixelFormat[0] = 2u << 24;
    auto* entry = reinterpret_cast<unsigned*>(Gfx_TexCache);
    constexpr unsigned clut = 1; // starts at color 16 of row 0
    entry[4] = Low32(&page);
    Gfx_ClutRows[1] = Low32(colors);
    for (unsigned mode = 0; mode <= 1; ++mode) {
        const unsigned n = mode ? 256 : 16;
        const unsigned ready = 1 | (mode << 8) | (clut << 16);
        entry[0] = ready;
        page.paletteBytes = n * 2;
        colors[16+n] ^= 1; // different palette, same generation counter
        ++Gfx_ClutRows[0];
        if (Gfx_TexCacheFind(0, clut, mode) || entry[0] != ready || entry[1] != Gfx_ClutRows[0]) Finish(5);
        colors[16+n-1] = 123;
        ++Gfx_ClutRows[0];
        if (Gfx_TexCacheFind(0, clut, mode) || entry[0] != ready+1) Finish(6);
        colors[16+n-1] = 0;
        if (Gfx_TexCacheFind(0, clut, mode) || entry[0] != ready+1) Finish(7); // stale indices
        colors[16+n] = 0;
    }
}
extern "C" int* __errno() {
    static int math_error;
    return &math_error;
}
static int State(void* self, unsigned state, unsigned value) {
    constexpr unsigned key[] = {0x1b,0x13,0x14}, arg[] = {1,5,6};
    if (self != &device || calls >= 3 || state != key[calls] || value != arg[calls]) Finish(1);
    ++calls;
    return 0;
}
static int Draw(void* self, unsigned type, unsigned format, const void* vertices, unsigned count, unsigned flags) {
    if (self != &device || type != 5 || format != 0x1c4 || count != 4 || flags) Finish(2);
    if (vertices != memory + D3d_Vertices_addr || calls != 3) Finish(3);
    return 42;
}
extern "C" void _start() {
    bof3::image::g_window = reinterpret_cast<std::uintptr_t>(memory);
    Palette();
    methods[22] = reinterpret_cast<void*>(&State);
    methods[28] = reinterpret_cast<void*>(&Draw);
    *reinterpret_cast<unsigned*>(memory + D3d_Device_addr) = Low32(&device);
    D3d_ScaleX = D3d_ScaleY = 2;
    D3d_SetBlend(0,0);
    Finish(d3d_lines::DrawWide(2) == 42 ? 0 : 4);
}
