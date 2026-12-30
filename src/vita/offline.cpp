#include "game/achievements/achievements.h"
#include "game/save_menu_callees.h"
#include "common/image_base.h"
#include "hook/log.h"

namespace bof3 {
namespace {
// Same fields as DIV-0255. A save taken to the offline build becomes Casual.
constexpr unsigned mark = 0x1042, checksum = 0x70;
void Casual() {
    auto* block = Wide(unsigned char*, Img(save_menu::at::kGameBlock.v));
    if (block[mark]) Log("Vita: ranked play ends on this device");
    block[mark] = 0;
}
}
bool Achievements_RankedLocked() { return kAchievementServices; }
void Achievements_NewGame() { Casual(); }
void Achievements_SaveLoaded() { Casual(); }
void Achievements_Quickloaded() { Casual(); }
void Achievements_SaveHalfBuilt(unsigned char* half) {
    if (!half[mark]) return;
    const unsigned sum = (half[checksum] | half[checksum+1] << 8) - half[mark];
    half[mark] = 0;
    half[checksum] = sum;
    half[checksum+1] = sum >> 8;
}
void Achievements_SaveBuilt(unsigned char* staging) { Achievements_SaveHalfBuilt(staging); }
}
