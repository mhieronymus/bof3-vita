#pragma once
#include <cstdint>
#include <cstring>

namespace vita {
// Expand a row of DirectDraw 1555 pixels, including the point-sampled
// blend mask. A nonzero colour with bit 15 clear is semi-transparent
// when STP is enabled; zero and keyed pixels use primitive alpha.
template<bool Alpha, bool Stp, bool Keyed>
inline void expand555(const unsigned char* __restrict src, unsigned width, unsigned key,
                      std::uint32_t* __restrict out, unsigned char* __restrict mask) {
    constexpr unsigned rawMask = Alpha ? 0x7fff : 0xffff;
    for (unsigned x = 0; x < width; ++x) {
        std::uint16_t p;
        std::memcpy(&p, src + x * 2, 2);
        const unsigned rgb = ((p & 0x7c00u) << 9) | ((p & 0x3e0u) << 6) | ((p & 31u) << 3);
        const bool keyed = Keyed && ((p ^ key) & rawMask) == 0;
        const bool visible = !Alpha || (Stp ? p != 0 : (p & 0x8000) != 0);
        out[x] = rgb | ((rgb >> 5) & 0x070707) | (visible && !keyed ? 0xff000000u : 0);
        if constexpr (Stp) mask[x] = keyed || !(p & 0x8000) ? 255 : 0;
    }
}
} // namespace vita
