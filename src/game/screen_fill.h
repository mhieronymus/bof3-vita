#pragma once

#include <cstring>
#include "game/widescreen.h"

// DIV-0041, DIV-0277. Only full-screen effects opt in. Keep their original
// edges during self-tests and on 240-row displays. On Vita the expanded
// view needs continuous outer edges, including for 319 x 239 corner pairs.
namespace screen_fill {
// The Vita shader adds half a pixel to the 2x coordinates. At native
// resolution the first sample lies exactly on the excluded top edge.
// Extend by one native pixel and keep the bottom edge fixed.
constexpr float Top(int rows) {
    return rows ? -rows - 0.5f : 0.0f;
}

inline void Put(unsigned char* p, float value) {
    std::memcpy(p, &value, sizeof value);
}

inline void Tile(unsigned char* p, float minimumWidth = 320.0f) {
    const unsigned columns = Widescreen_Fill();
    const int rows = Widescreen_Rows(columns);
    // Negate as integers so the original zero coordinates stay positive zero.
    Put(p + 8, static_cast<float>(-static_cast<int>(columns)));
    Put(p + 0xC, Top(rows));
    const float width = 320.0f + 2 * columns;
    Put(p + 0x14, width < minimumWidth ? minimumWidth : width);
    Put(p + 0x18, 240.0f + rows - Top(rows));
}

// The two untextured quad layouts differ by the colour word per corner.
// Keep overscan (e.g. the cabin shade ends at y=320) and interior seams.
inline void Quad(unsigned char* p, unsigned stride, float right, float top, float bottom, bool flipped) {
    const unsigned columns = Widescreen_Fill();
    const int rows = Widescreen_Rows(columns);
    const float left = static_cast<float>(-static_cast<int>(columns));
    right = (rows ? 320.0f : right) + columns;
    if (top == 0) top = Top(rows);
    if (rows && (bottom == 239 || bottom == 240)) bottom = 240.0f + rows;
    for (unsigned i = 0; i < 4; ++i) {
        Put(p + 8 + stride*i, (i & 1) != flipped ? right : left);
        Put(p + 0xC + stride*i, i < 2 ? top : bottom);
    }
}

inline void G4(unsigned char* p, float right = 320, float top = 0, float bottom = 240, bool flipped = false) {
    Quad(p, 0x10, right, top, bottom, flipped);
}
inline void F4(unsigned char* p, float right = 320, float bottom = 240) {
    Quad(p, 0xC, right, 0, bottom, false);
}
}  // namespace screen_fill
