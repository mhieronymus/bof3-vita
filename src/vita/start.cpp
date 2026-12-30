#include "vita/start.h"
#include "vita/options.h"
#include "common/home.h"
#include "common/image_base.h"
#include "hook/log.h"
#include "launcher/start.h"
#include "launcher/config.h"
#include "os/os.h"
#include <psp2/ctrl.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/power.h>
#include <psp2/touch.h>
#include "input/bindings.h"
#include <unistd.h>

extern "C" {
unsigned int _newlib_heap_size_user = 128u << 20;
unsigned int sceUserMainThreadStackSize = 2u << 20;
}

void bof3x::StartDie(const std::wstring& message, StartRefusal) {
    bof3::Fatal("Setup: %s", bof3::os::ToUtf8(message.c_str()).c_str());
}

bool vita::FastHeld() {
    SceCtrlData state{};
    return sceCtrlPeekBufferPositive(0, &state, 1) > 0 && fastDirection(state.rx, state.ry);
}

unsigned vita::TouchButtons() {
    SceTouchData data{};
    unsigned buttons = 0;
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &data, 1) > 0) {
        for (unsigned i = 0; i < data.reportNum; ++i)
            buttons |= data.report[i].x < 960 ? bof3x::input::kL2 : bof3x::input::kR2;
    }
    return buttons;
}

void vita::Start() {
    using namespace bof3;
    using namespace bof3x;
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    const auto home = HomeDir();
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir(os::ToUtf8(home.c_str()).c_str(), 0777);
    os::SetEnvW(L"BOF3X_HOME", home.c_str());
    LogOpen(reinterpret_cast<void*>(&Start));
    Log("Vita " BOF3X_VITA_VERSION ": starting offline, home ux0:data/bof3x");
    os::ModuleImageInfo module;
    if (!os::ModuleImage(reinterpret_cast<void*>(&Start), &module)) Fatal("Cannot read the Vita module layout");
    image::g_ownBase = module.base;
    const auto game = home + L"/game", cache = home + L"/cache";
    if (!os::IsDirectoryW(game + L"/DAT") || !os::IsFileW(cache + L"/base/exe/data.toml"))
        Fatal("Copy the game and cache folders from a prepared install to ux0:data/bof3x.");
    os::SetEnvW(L"BOF3X_CACHE", cache.c_str());
    os::SetEnv("BOF3X_RENDER_API", "vitagl");
    // Per-frame timing writes can themselves stall the storage device.
    if (os::IsFileW(home + L"/profile.txt")) os::SetEnv("BOF3X_FPS_LOG", "1");
    Config cfg;
    cfg.wide = 2;
    StartReadSettings(home + L"/bof3x.ini", game, game, false, false, 0, cfg);
    cfg.cache = os::ToUtf8(cache.c_str());
    cfg.display = Display::kFullscreen;
    cfg.preset = Preset::kRecommended;
    cfg.interp = output.value() > 30;
    cfg.snap = cfg.satpixie = false;
    cfg.achievements = Achievements::kNone;
    cfg.ranked = false;
    if (cfg.wide == 3) cfg.wide = 1;
    cfg.scale = 2;
    cfg.scale_named = true;
    StartApply(game, cfg, false, false);
    if (chdir(os::ToUtf8(game.c_str()).c_str())) Fatal("Cannot open ux0:data/bof3x/game (errno %u)", os::LastError());
    Log("Vita: view %d, fast x%u, battle x%u, random encounters %u%%",
        cfg.wide, fast.value(), battle.value(), encounters.value());
}
