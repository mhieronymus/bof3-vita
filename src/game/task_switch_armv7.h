#pragma once
#include <cstdint>
namespace task_sched {
constexpr std::uint32_t kStackSize = 0x8000;
// AAPCS32: d8..d15, r4..r11, r12 (alignment), lr.
constexpr std::uint32_t kFirstFrame = 104, kEntrySlot = 100;
}

#ifdef BOF3_TASK_SWITCH_FUNCTIONS
// The record and scheduler stack words are relative to Bof3_Window.
// The saved lr is a native Thumb function pointer, just as in Task_Create.
#define SAVE "push {r4-r12,lr}\n vpush {d8-d15}\n"
#define LOAD "vpop {d8-d15}\n pop {r4-r12,pc}\n"
#define RECORDS "ldr r3, =Bof3_Window\n ldr r3,[r3]\n ldr r1, =0x66c7d0\n add r1,r3\n"
#define CURRENT RECORDS "ldr r2,[r1,#128]\n add r12,r1,r2\n"
#define BACK "b Task_BackToScheduler\n"
extern "C" __attribute__((naked)) void Task_RunAll() {
    asm(SAVE RECORDS
        "sub r0,sp,r3\n str r0,[r1,#132]\n movs r2,#0\n"
        "1: str r2,[r1,#128]\n add r12,r1,r2\n ldrh r0,[r12]\n cbz r0,3f\n"
        "cmp r0,#1\n bne 2f\n ldrh r0,[r12,#2]\n subs r0,#1\n strh r0,[r12,#2]\n"
        "bne 3f\n movs r0,#2\n strh r0,[r12]\n"
        "2: ldr r0,[r12,#4]\n add r0,r3\n mov sp,r0\n" LOAD
        ".Ltask_next: 3: adds r2,#32\n cmp r2,#128\n blo 1b\n" LOAD);
}
extern "C" __attribute__((naked)) void Task_BackToScheduler() {
    asm(CURRENT "ldr r0,[r1,#132]\n add r0,r3\n mov sp,r0\n b .Ltask_next");
}
extern "C" __attribute__((naked)) void Task_SetStackBase() {
    asm(RECORDS "sub r0,sp,r3\n sub r0,#32768\n bic r0,#15\n str r0,[r1,#136]\n bx lr");
}
extern "C" __attribute__((naked)) void Task_Sleep(int) {
    asm(SAVE CURRENT "strh r0,[r12,#2]\n movs r0,#1\n strh r0,[r12]\n"
        "sub r0,sp,r3\n str r0,[r12,#4]\n" BACK);
}
extern "C" __attribute__((naked)) void Task_Restart(void*) {
    asm(CURRENT "mov lr,#2\n strh lr,[r12]\n ldr lr,=Task_FrameDepth\n movs r3,#0\n strb r3,[lr,r2]\n"
        "ldr r3,[r1,#136]\n sub r3,r3,r2,lsl #10\n sub r3,#104\n str r3,[r12,#4]\n"
        "ldr r1,=Bof3_Window\n ldr r1,[r1]\n add r3,r1\n str r0,[r3,#100]\n" BACK);
}
extern "C" __attribute__((naked)) void Task_Exit() {
    asm(CURRENT "movs r0,#0\n movs r1,#0\n strd r0,r1,[r12]\n strd r0,r1,[r12,#8]\n strd r0,r1,[r12,#16]\n" BACK);
}
#undef BACK
#undef CURRENT
#undef RECORDS
#undef LOAD
#undef SAVE
#endif
