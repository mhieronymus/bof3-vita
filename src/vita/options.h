#pragma once
#include <cstdint>
#include <string_view>

namespace vita {
inline constexpr unsigned expandedPad = 80;
constexpr unsigned rows(unsigned pad) { return pad == expandedPad ? 16 : 0; }

struct Option {
    const char* key;
    const char* label;
    const char* help;
    const char* choices[5];
    unsigned values[5];
    unsigned count, initial, index;

    constexpr unsigned value() const { return values[index]; }
    constexpr void step(int dir) { index = (index + (dir > 0 ? 1 : count - 1)) % count; }
    constexpr bool select(unsigned n) {
        for (unsigned i = 0; i < count; ++i)
            if (values[i] == n) { index = i; return true; }
        return false;
    }
    constexpr bool read(std::string_view text) {
        if (text.empty() || text.size() > 3 || (text.size() > 1 && text.front() == '0')) return false;
        unsigned n = 0;
        for (char c : text) {
            if (c < '0' || c > '9') return false;
            n = n * 10 + (c - '0');
        }
        return select(n);
    }
};
inline Option fast{"vita.fast", "Fast Forward", "Hold the right stick to the right",
                   {"Off", "2x", "3x", "4x"}, {1, 2, 3, 4}, 4, 1, 1};
inline Option battle{"vita.battle", "Fight Speed", "Set the speed in battle",
                     {"1x", "2x", "3x", "4x"}, {1, 2, 3, 4}, 4, 0, 0};
inline Option encounters{"vita.encounters", "Encounters", "Set the random battle rate",
                         {"100%", "75%", "50%", "25%", "Off"}, {100, 75, 50, 25, 0}, 5, 0, 0};
inline Option fps{"vita.fps", "FPS counter", "Show frame rates and game speed",
                  {"Off","On","Detailed"}, {0,1,2}, 3, 1, 1};
inline Option output{"vita.output", "Output FPS", "45 and 60 add frames between game frames",
                     {"Original","25","30","45","60"}, {0,25,30,45,60}, 5, 4, 4};
inline Option resolution{"vita.resolution", "Resolution", "Render at 1x or 2x before fitting",
                         {"1x","2x"}, {1,2}, 2, 1, 1};
inline Option steady{"vita.steady", "Reduce wobble", "Keep fractional 3D positions",
                     {"Off","On"}, {0,1}, 2, 1, 1};
inline Option aa{"vita.aa", "Anti-aliasing", "Smooth edges with two samples",
                 {"Off","On"}, {0,1}, 2, 1, 1};
inline Option* const settings[] = {&fast, &battle, &encounters, &fps, &output, &resolution, &steady, &aa};
// At 45 on a 60 Hz panel keep each real game frame and insert a midpoint
// on alternate ticks. Decide before building it, so the spare tick is free.
constexpr bool midpoint(unsigned rate, unsigned tick) {
    return rate == 60 || (rate == 45 && !(tick & 1));
}
struct OutputClock {
    std::uint64_t due = 0;
    bool present(std::uint64_t now, unsigned rate) {
        if (!rate) { due = 0; return true; }
        if (now + 1500 < due) return false;
        const unsigned period = (1000000 + rate / 2) / rate;
        due = (!due || now > due + period ? now : due) + period;
        return true;
    }
};
bool PauseMenu();
unsigned TouchButtons();
void Tick(unsigned speed);
inline unsigned activeSpeed = 1;
constexpr bool fastDirection(unsigned x, unsigned y) {
    return x > 208 && y >= 80 && y <= 176;
}
inline unsigned speed(bool fighting, bool held) {
    const unsigned base = fighting ? battle.value() : 1;
    return held && fast.value() > base ? fast.value() : base;
}
inline unsigned encounterSteps(unsigned steps) {
    return steps * encounters.value() / 100;
}
bool FastHeld();
} // namespace vita
