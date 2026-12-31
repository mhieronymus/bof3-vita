// Exercise the memory-stream name passed from Music_OpenDecoder to the
// decoder's parser on ARM. Check the pointer before the first buffer read.
#include "audio/mp3.cpp"

[[noreturn]] static void Finish(int code) {
    asm volatile("mov r0,%0\n movs r7,#1\n svc #0" : : "r"(code) : "r0","r7","memory");
    __builtin_unreachable();
}

namespace bof3 {
[[noreturn]] void Fatal(const char*, ...) { Finish(10); }
namespace image {
std::uintptr_t g_window, g_ownBase;
std::uint32_t g_runBase = kBase;
[[noreturn]] void ImageBaseUnset() { Finish(11); }
}
}
namespace sound { Callees g; }

// Crt_sprintf's unsupported-format diagnostic needs Vita OS services.
extern "C" int __wrap_snprintf(char*, std::size_t, const char*, ...) { Finish(12); }

static mp3dec::Decoder decoder;
static unsigned char image[sound::kMemoryName.v + 64];

extern "C" void _start() {
    bof3::image::g_window = reinterpret_cast<std::uintptr_t>(image);
    std::memcpy(image + sound::kMemoryName.v, "%X@%X", 6);
    sound::g.sprintf = Crt_sprintf;
    sound::g.mp3_create = [](void** out) {
        *out = &decoder;
        decoder.frame = Low32(&decoder.frame_store);
        return 0;
    };
    sound::g.mp3_memory_io = mp3dec::MemoryIo;
    sound::g.mp3_set_io = mp3dec::SetIo;
    sound::g.mp3_open = [](void* d, const char* name, int mode) {
        std::uint32_t size, word;
        if (d != &decoder || mode != -1 || !mp3dec::ParseName(name, &size, &word)) Finish(1);
        if (size != 16 || Wide(const unsigned char*, word) != image + sizeof(image) - 16) Finish(2);
        decoder.opened = true;
        return 0;
    };
    sound::g.mp3_start = mp3dec::Start;
    if (Music_OpenDecoder(image + sizeof(image) - 16, 16) != &decoder || !decoder.started) Finish(3);
    Finish(0);
}
