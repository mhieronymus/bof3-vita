#include "os/os.h"
#include "os/fp_control.h"
#include "common/image_base.h"
#include "vita/start.h"
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

// Older VitaSDK headers omit this SceLibKernel export (NID 0xAFE2B300).
extern "C" int sceKernelCallWithChangeStack(void*, SceSize, int (*)(int), int);

namespace bof3::os {
std::uint64_t Counter() { return sceKernelGetProcessTimeWide(); }
std::uint64_t CounterFrequency() { return 1000000; }
std::uint64_t TickMs64() { return Counter() / 1000; }
std::uint32_t TickMs32() { return TickMs64(); }
std::uint32_t ThreadId() { return sceKernelGetThreadId(); }
std::uint32_t ProcessId() { return sceKernelGetProcessId(); }

bool SetEnv(const char* key, const char* value) noexcept {
    return (value ? setenv(key, value, 1) : unsetenv(key)) == 0;
}
bool SetEnvW(const wchar_t* key, const wchar_t* value) noexcept {
    return SetEnv(ToUtf8(key).c_str(), value ? ToUtf8(value).c_str() : nullptr);
}
bool ExecutablePath(std::string* path) {
    *path = "app0:eboot.bin";
    return true;
}
bool ModulePath(const void* inside, std::string* path, std::uintptr_t* base) {
    ModuleImageInfo info;
    if (!ModuleImage(inside, &info)) return false;
    if (base) *base = info.base;
    return ExecutablePath(path);
}
bool ModuleImage(const void* inside, ModuleImageInfo* out) {
    SceKernelModuleInfo info{};
    info.size = sizeof info;
    const auto id = sceKernelGetModuleIdByAddr(const_cast<void*>(inside));
    if (id < 0 || sceKernelGetModuleInfo(id, &info) < 0) return false;
    *out = {};
    for (auto& s : info.segments) {
        if (!s.memsz) continue;
        auto lo = reinterpret_cast<std::uintptr_t>(s.vaddr);
        out->parts.push_back({lo, lo + s.memsz, bool(s.perms & 4), bool(s.perms & 1)});
        if (!out->base || lo < out->base) out->base = lo;
    }
    for (auto& p : out->parts) out->extent = std::max<std::size_t>(out->extent, p.hi - out->base);
    return out->extent != 0;
}

// Vita has no lazy commit. Only accept ranges already backed by the image.
static bool Inside(const void* at, size_t n) {
    auto off = reinterpret_cast<uintptr_t>(at) - image::g_window;
    return off < vita::windowSize && n <= vita::windowSize - off;
}
void* MemCommit(void* at, size_t n, Prot prot) {
    if (Inside(at, n) && prot == Prot::ReadWrite) return at;
    errno = EINVAL;
    return nullptr;
}
void* MemAlloc(void* at, size_t n, Prot prot) {
    if (at || prot != Prot::ReadWrite) { errno = ENOTSUP; return nullptr; }
    void* p = memalign(4096, n);
    if (p) std::memset(p, 0, n);
    return p;
}
bool MemRelease(void* p, size_t) {
    if (Inside(p, 1)) return false;
    std::free(p);
    return true;
}
bool MemQuery(const void* at, MemInfo* out) {
    if (Inside(at, 1)) {
        *out = {image::g_window, image::g_window, vita::windowSize, MemState::Committed,
                true, true, false, false, true};
        return true;
    }
    ModuleImageInfo info;
    auto a = reinterpret_cast<uintptr_t>(at);
    if (ModuleImage(at, &info))
        for (auto& p : info.parts)
            if (a >= p.lo && a < p.hi) {
                *out = {p.lo, info.base, p.hi - p.lo, MemState::Committed, p.readable,
                        !p.executable, p.executable};
                return true;
            }
    return false;
}
bool MemProtect(void* at, size_t n, Prot mode, ProtSave* old) {
    if (!Inside(at, n) || mode != Prot::ReadWrite) { errno = ENOTSUP; return false; }
    if (old) old->native = unsigned(Prot::ReadWrite);
    return true;
}
bool MemRestore(void* at, size_t n, const ProtSave& old) {
    return MemProtect(at, n, Prot(old.native));
}
void FlushCode(void* at, size_t n) {
    auto* p = static_cast<char*>(at);
    __builtin___clear_cache(p, p + n);
}

static thread_local StackRange current;
struct StackCall {
    StackRange range;
    void (*fn)(void*);
    void* arg;
};
static int OnStack(int context) {
    auto& call = *reinterpret_cast<StackCall*>(context);
    const auto previous = current;
    current = call.range;
    call.fn(call.arg);
    current = previous;
    return 0;
}
StackRange CurrentStack() noexcept {
    if (current.base) return current;
    SceKernelThreadInfo t{};
    t.size = sizeof t;
    if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &t) < 0) return {};
    return {t.stack, static_cast<char*>(t.stack) + t.stackSize};
}
bool RunOnPlacedStack(void* lo, void* hi, void (*fn)(void*), void* arg) noexcept {
    const auto start = reinterpret_cast<uintptr_t>(lo), end = reinterpret_cast<uintptr_t>(hi);
    if (!start || end <= start || ((start | end) & 7) || !fn) {
        errno = EINVAL;
        return false;
    }
    // Moving SP alone leaves the original thread limits in effect. The Vita
    // reports 0x10006 on preemption even with space left on the new stack.
    // Register the whole range, including the task slices, for the call.
    StackCall call{{lo, hi}, fn, arg};
    if (sceKernelCallWithChangeStack(lo, end - start, OnStack, reinterpret_cast<int>(&call)) != 0) {
        errno = EIO;
        return false;
    }
    return true;
}
struct OwnStack::State {
    void* low;
    bool busy;
    fp::CarriedMode mode;
};
OwnStackResult OwnStack::Run(void (*fn)(void*), void* arg) noexcept {
    if (!state_) {
        auto* p = memalign(16, spec_.reserve);
        if (!p) return OwnStackResult::NoStack;
        state_ = new State{p, false, {}};
    }
    if (state_->busy) return OwnStackResult::Nested;
    state_->busy = true;
    fp::CarriedMode saved;
    fp::SaveCarried(&saved);
    if (!spec_.callers_fp_mode) fp::LoadCarried(&state_->mode);
    void* hi = static_cast<char*>(state_->low) + spec_.reserve;
    bool ran = RunOnPlacedStack(state_->low, hi, fn, arg);
    fp::SaveCarried(&state_->mode);
    fp::LoadCarried(&saved);
    state_->busy = false;
    return ran ? OwnStackResult::Done : OwnStackResult::NoFiber;
}
const char* OwnStackFailure(OwnStackResult r) noexcept {
    return r == OwnStackResult::Nested ? "Nested stack switch" :
           r == OwnStackResult::NoStack ? "Out of stack memory" : "Invalid stack range";
}
} // namespace bof3::os
