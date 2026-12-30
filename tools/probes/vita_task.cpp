// Freestanding ARM Linux test of the actual Thumb task switch (docs/vita.md).
// Use a synthetic image and the kernel's exit syscall; no game data or libc.
#define BOF3_TASK_SWITCH_FUNCTIONS
#include "game/task_switch_armv7.h"
#include "common/image_base.h"
#include "common/slot32.h"

namespace bof3::image {
std::uintptr_t g_window;
}
unsigned char Task_FrameDepth[128];
alignas(16) static unsigned char memory[0x680000];
static volatile unsigned trace;

[[noreturn]] static void Finish(int code) {
    asm volatile("mov r0,%0\n movs r7,#1\n svc #0" : : "r"(code) : "r0","r7","memory");
    __builtin_unreachable();
}

static void Replacement() {
    if (Task_FrameDepth[32]) Finish(5);
    trace = trace * 10 + 4;
    Task_Exit();
    Finish(6);
}
static void One() {
    volatile unsigned local = 123;
    trace = 1;
    // Both tasks use the same registers with different values. Check the
    // actual AAPCS callee-saved core and VFP registers across the switch.
    unsigned core, fp;
    asm volatile("movw r8,#1234\n vmov s16,r8\n movs r0,#2\n bl Task_Sleep\n"
                 "mov %0,r8\n vmov %1,s16"
                 : "=r"(core), "=r"(fp)
                 :
                 : "r0","r1","r2","r3","r8","r12","lr","s16","cc","memory");
    if (core != 1234 || fp != 1234) Finish(13);
    if (local != 123) Finish(7);
    trace = trace * 10 + 3;
    Task_Exit();
    Finish(8);
}
static void Two() {
    trace = trace * 10 + 2;
    asm volatile("movw r8,#4321\n vmov s16,r8" : : : "r8","s16");
    Task_Sleep(1);
    Task_FrameDepth[32] = 9;
    Task_Restart(reinterpret_cast<void*>(Replacement));
    Finish(9);
}
extern "C" void _start() {
    using namespace task_sched;
    bof3::image::g_window = reinterpret_cast<std::uintptr_t>(memory);
    auto* records = reinterpret_cast<volatile unsigned*>(memory + 0x66c7d0);
    bof3::Slot32<unsigned char> slot{};
    slot = memory + 0x123456;
    if (slot.v != 0x123456 || slot.Native() != memory + 0x123456) Finish(10);
    slot = nullptr;
    if (slot.Native() || Low32(memory + 0x10) != 0x10) Finish(11);
    Task_SetStackBase();
    unsigned sp;
    asm volatile("mov %0,sp" : "=r"(sp));
    if (records[34] != ((sp - bof3::image::g_window - kStackSize) & ~15u)) Finish(12);
    records[34] = 0x160000;
    for (unsigned i = 0; i < 2; ++i) {
        const unsigned saved = records[34] - i * kStackSize - kFirstFrame;
        records[i * 8] = 2;
        records[i * 8 + 1] = saved;
        *reinterpret_cast<unsigned*>(memory + saved + kEntrySlot) = reinterpret_cast<unsigned>(i ? Two : One);
    }
    Task_RunAll();
    if (trace != 12 || records[0] != 0x20001 || records[8] != 0x10001) Finish(1);
    Task_RunAll();
    if (trace != 12 || records[0] != 0x10001 || records[8] != 2) Finish(2);
    Task_RunAll();
    if (trace != 1234 || records[0] || records[8]) Finish(3);
    Task_RunAll();
    Finish(trace == 1234 ? 0 : 4);
}
