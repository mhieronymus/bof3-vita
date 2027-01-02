// Moved here by tools/move_funcs.py from magic_s06.cpp (docs/source-layout-round.md).
#include "game/magic/magic_008.h"

#include <bit>
#include <cstdint>
#include <cstring>

#include "bof3/symbols.gen.h"
#include "game/magic_harness.h"
#include "game/move_script_bytes.h"
#include "game/record_views.h"
#include "game/records.h"
#include "game/screen_fill.h"
#include "hook/detour.h"
#include "hook/log.h"

namespace {

namespace at = magic_harness::at;

}  // namespace

namespace {

unsigned char* Sc() { return Sprite_Current; }

// A draw-mode packet (tpage `tpage`, dithered) committed to layer `layer`.
void DrawMode(unsigned tpage, unsigned layer) {
    MH_CALL(Gpu_SetDrawMode)(Gfx_PacketNext, 0, 1, tpage, 0);
    MH_CALL(Gfx_CommitPrim)(layer, 0xC);
}

void PutRgb(unsigned char* at, unsigned char v) { at[0] = at[1] = at[2] = v; }

}  // namespace

#define S06_EXPORT extern "C" __attribute__((disable_tail_calls))

// original 0x4A29C0: a flash over the screen, two semi-transparent gouraud
// quads (x 0..319, the wide frame's under DIV-0041; y 0..120 white at the
// top to shade +9 x 16, then 120..359 back to white), between draw modes tpage 0x35 and 0x15 on layer 1. The shade
// is read once, before the first quad.
S06_EXPORT void __cdecl Magic008_DrawFlash(void) {
    DrawMode(0x35, 1);
    unsigned char* p = Gfx_PacketNext;
    const unsigned char shade = static_cast<unsigned char>(Sc()[9] << 4);
    MH_CALL(Gpu_SetPolyG4)(p);
    MH_CALL(Gpu_SetSemiTrans)(p, 1);
    screen_fill::G4(p, 319, 0, 120);
    PutRgb(p + 4, 0x80);
    PutRgb(p + 0x14, 0x80);
    PutRgb(p + 0x24, shade);
    PutRgb(p + 0x34, shade);
    MH_CALL(Gfx_CommitPrim)(1, 0x44);
    p = Gfx_PacketNext;
    MH_CALL(Gpu_SetPolyG4)(p);
    MH_CALL(Gpu_SetSemiTrans)(p, 1);
    screen_fill::G4(p, 319, 120, 359);
    PutRgb(p + 4, shade);
    PutRgb(p + 0x14, shade);
    PutRgb(p + 0x24, 0x80);
    PutRgb(p + 0x34, 0x80);
    MH_CALL(Gfx_CommitPrim)(1, 0x44);
    DrawMode(0x15, 1);
}

void Magic008_Inject() {
    BOF3_INJECT(Magic008_DrawFlash);
}
