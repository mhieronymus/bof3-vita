// Freestanding ARM probe. Use the actual ability list, help lookup, browse
// and confirmation routines with a synthetic image at a nonzero base.
#include "game/battle/battle_3.cpp"
#include "game/msg_pool.h"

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
namespace msg_pool { std::uint8_t* g_pool; }
namespace bof3x::input::sigma {
std::uint16_t Sigma(std::uint16_t bits) { return bits; }
}
alignas(16) static unsigned char memory[0xa00000];
extern "C" void _start() {
    using namespace battle_actor_copies::at;
    bof3::image::g_window = reinterpret_cast<std::uintptr_t>(memory);
    auto& menu = battle_actor_copies::g;
    auto& check = battle_misc::g;
    menu.auto_repeat = [](unsigned bits) { return bits; };
    menu.play_effect = [](unsigned short id) {
        if (id != 0x103) Finish(9);
        return 0u;
    };
    menu.can_use = [] { return unsigned(ItemMenu_CanUseSelected()); };
    check.item_usable = [](unsigned kind, unsigned actor, unsigned id) {
        if (kind != 2 || (actor & 255) != BattleActorCopies_ItemActor || (id & 255) != 0x78) Finish(6);
        return 1u;
    };
    menu.ability_list = check.item_list = AbilityListWord;
    menu.msg_system = SystemMessageWord;
    // Give ability 0x78 test message 5. Its block starts at byte 8 and
    // the message starts 32 bytes into that block.
    msg_pool::g_pool = memory + 0x990000;
    msg_pool::g_pool[0] = 8;
    msg_pool::g_pool[8 + 2 * 5] = 32;
    memory[kItemRecords.v + 0x78 * kItemRecordSize + 6] = 5;
    BattleActorCopies_QueueWrite = 1;
    constexpr unsigned command = 0x980000;
    move_script::SetLong(memory + kCommand.v, command);
    for (unsigned actor = 0; actor < 3; ++actor)
        for (unsigned page = 0; page < 4; ++page)
            for (unsigned cursor = 0; cursor < 10; ++cursor) {
                WindowRecords[16].state = 0;
                BattleActorCopies_ItemActor = actor;
                Window16_Page = page;
                memory[kItemCursor.v] = cursor;
                auto list = Char_AbilityList(actor, page, 1);
                list[cursor] = 0x78;
                if (menu.ability_list(actor, page, 1) != 0x802DC0 + actor * 0x14C + 0x60 + 10 * page) Finish(1);
                if (check.item_list(actor, page, 1) != Low32(list)) Finish(2);
                if (menu.msg_system(5) != 0x990028) Finish(3);
                Input_Pressed = Field_ConfirmButtons = 0x40;
                BattleE4_Step3 = 1;
                BattleItem_Browse();
                if (move_script::Long(memory + kQueueText.v) != 0x990028) Finish(4);
                if (BattleE4_Step3 != 3 || move_script::Word(memory + command + 2) != 0x78) Finish(5);
                list[cursor] = 0;
                memory[command + 2] = 0;
                move_script::SetLong(memory + kQueueText.v, 0);
            }
    Finish(0);
}
