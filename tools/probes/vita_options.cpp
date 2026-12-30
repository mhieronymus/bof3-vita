#include "game/widescreen.h"
#include "vita/texture.h"
#include <cassert>

template<bool Alpha, bool Stp, bool Keyed> void checkTexture() {
    static std::uint16_t pixels[65536];
    static std::uint32_t out[65536];
    static unsigned char mask[65536];
    for (unsigned i=0; i<65536; ++i) pixels[i] = i;
    constexpr unsigned key = 0x9123;
    vita::expand555<Alpha,Stp,Keyed>(reinterpret_cast<unsigned char*>(pixels),65536,key,out,mask);
    auto expand = [](unsigned n) { n &= 31; return n*8 + n/4; };
    for (unsigned i=0; i<65536; ++i) {
        const unsigned rgb = (expand(i>>10)<<16) | (expand(i>>5)<<8) | expand(i);
        const bool transparent = Alpha && i<32768 && (!Stp || !rgb);
        const bool keyed = Keyed && ((i ^ key) & (Alpha ? 32767 : 65535)) == 0;
        assert(out[i] == (rgb | (keyed || transparent ? 0u : 0xff000000u)));
        if (Stp) assert(mask[i] == (keyed || i<32768 ? 255 : 0));
    }
}

int main() {
    using namespace vita;
    checkTexture<true,true,true>();
    checkTexture<true,true,false>();
    checkTexture<true,false,true>();
    checkTexture<true,false,false>();
    checkTexture<false,false,true>();
    checkTexture<false,false,false>();
    static_assert(Widescreen_Rows(0) == 0 && Widescreen_Rows(53) == 0);
    static_assert((320 + 2 * expandedPad) * 2 == 960);
    static_assert((240 + 2 * Widescreen_Rows(expandedPad)) * 2 == 544);
    static_assert(fastDirection(255, 128) && !fastDirection(128, 128) && !fastDirection(220, 230));
    assert(speed(false, false) == 1 && speed(true, false) == 1 && speed(false, true) == 2);
    assert(battle.select(3));
    assert(speed(true, true) == 3 && speed(false, true) == 2);
    assert(fast.select(4) && speed(true, true) == 4);
    fast.step(1);
    assert(speed(false, true) == 1 && speed(true, true) == 3);
    fast.step(-1);
    assert(!fast.select(0) && fast.value() == 4);
    for (unsigned i = 0; i < 3; ++i) {
        const auto factor = 1u << i;
        assert(encounters.select(100 / factor));
        for (unsigned steps = 0; steps <= 65535; ++steps)
            assert(encounterSteps(steps) == steps / factor);
    }
    assert(encounters.select(0) && encounterSteps(65535) == 0);
    assert(!encounters.select(80));
    encounters.step(1);
    assert(encounters.value() == 100);
    assert(encounters.read("25") && encounters.value() == 25);
    for (const char* invalid : {"", "-1", "25%", "25.0", "050", "76", "2550"})
        assert(!encounters.read(invalid) && encounters.value() == 25);
    assert(encounters.read("0") && !encounters.value());
    assert(encounters.read("100") && encounters.value() == 100);
    assert(!fast.read("0") && fast.read("3") && fast.value() == 3);
    assert(encounters.select(75) && encounterSteps(123)==92);
    assert(output.value()==60 && fps.value()==1 && steady.value() && aa.value());
    output.step(-1);
    assert(output.value()==45 && output.read("45") && !output.read("44"));
    output.step(-1);
    assert(output.value()==30 && output.select(60));
    for (unsigned rate : {0u,25u,30u,45u,60u}) {
        unsigned extra = 0;
        for (unsigned i=0; i<300; ++i) extra += midpoint(rate,i);
        assert(extra == (rate > 30 ? (rate-30)*10 : 0));
    }
    for (auto* setting : settings) {
        const auto start = setting->index;
        for (unsigned i=0; i<setting->count; ++i) setting->step(1);
        assert(setting->index==start);
    }
    for (unsigned rate : {25u, 30u, 60u}) {
        OutputClock clock;
        unsigned frames = 0;
        for (unsigned n=0; n<600; ++n) frames += clock.present(1000000ull*n/60, rate);
        assert(frames==10*rate);
    }
}
