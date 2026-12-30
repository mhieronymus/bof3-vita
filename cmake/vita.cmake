enable_language(C)
include("${VITASDK}/share/vita.cmake")
include(FetchContent)
set(SDL_SHARED OFF)
set(SDL_STATIC ON)
set(SDL_TEST_LIBRARY OFF)
set(SDL_GPU OFF)
set(SDL_RENDER OFF)
set(SDL_INSTALL OFF)
FetchContent_Declare(SDL3 GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
                    GIT_TAG release-3.4.16 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(SDL3)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(BOF3X_VERSION_TAG "v0.9.0-vita")
set(BOF3X_VITA_VERSION "00.90")
include(cmake/gen_headers.cmake)
include(cmake/game_sources.cmake)
include(cmake/dll_sources.cmake)
list(FILTER _dll_sources EXCLUDE REGEX "_fuzz\\.cpp$")
string(REPLACE ";" "\n" _sources "${_dll_sources}")
file(WRITE "${_gen_dir}/vita.txt" "${_sources}\n")
execute_process(COMMAND "${BOF3X_PYTHON}" tools/linux_probe/linux_tree.py
    --cmake-list "${_gen_dir}/vita.txt" "${_gen_dir}/vita.cmake" --no-d3d11
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" COMMAND_ERROR_IS_FATAL ANY)
include("${_gen_dir}/vita.cmake")
list(FILTER BOF3X_LINUX_SOURCES EXCLUDE REGEX "/(render_sdlgpu|render_backend|crash|crash_posix|achievements|badges|text_face)\\.cpp$")
file(GLOB extra CONFIGURE_DEPENDS src/vita/*.cpp src/media/*.cpp src/os/posix/*.cpp)
list(FILTER extra EXCLUDE REGEX "/(addr_window|memory|module|placed|own_stack|process|running|named_event|clock)\\.cpp$")
add_executable(bof3x ${BOF3X_LINUX_SOURCES} ${extra} src/common/window_room.cpp
    src/os/file.cpp src/os/heap_arena.cpp src/launcher/config.cpp src/launcher/start.cpp
    src/launcher/suites.cpp src/launcher/exe_image.cpp src/launcher/save/finds.cpp src/common/home.cpp)
add_dependencies(bof3x bof3x_symbols bof3x_rebase bof3x_suites)
set_source_files_properties(src/vita/render.cpp src/render/render_shim.cpp src/render/interp.cpp
    src/render/render_common.cpp src/game/platform/d3d.cpp src/game/platform/gte.cpp
    src/game/field/area_map.cpp src/game/platform/magic_080.cpp src/game/text/tex.cpp
    src/audio/spu.cpp src/audio/seq.cpp src/game/platform/music_seq.cpp
    src/media/str_movie.cpp src/media/xa_adpcm.cpp
    PROPERTIES COMPILE_OPTIONS "-O3;-mcpu=cortex-a9")
target_include_directories(bof3x PRIVATE src third_party "${_gen_dir}")
target_compile_definitions(bof3x PRIVATE BOF3X_VITA=1 BOF3X_BASED=1 BOF3X_D3D11=0 BOF3X_SDLGPU=0
    BOF3X_VITA_VERSION="${BOF3X_VITA_VERSION}"
    BOF3X_OS_SDL __cdecl= __stdcall=)
target_compile_options(bof3x PRIVATE -fsigned-char -fno-strict-aliasing -ffp-contract=off
    -ffunction-sections -fdata-sections -falign-functions=8 -fmax-errors=4 -Wno-attributes)
# vita-elf-create reads this variable by name, outside the linker's call graph.
target_link_options(bof3x PRIVATE -Wl,--gc-sections,-u,sceUserMainThreadStackSize)
target_link_libraries(bof3x PRIVATE SDL3::SDL3-static vitaGL vitashark SceShaccCgExt
    SceShaccCg_stub mathneon SceGxm_stub SceDisplay_stub SceCtrl_stub SceSysmodule_stub
    ScePower_stub SceAppMgr_stub SceCommonDialog_stub SceTouch_stub SceKernelDmacMgr_stub
    taihen_stub pthread m)
vita_create_self(eboot.bin bof3x UNSAFE)
set(art "${CMAKE_CURRENT_BINARY_DIR}/sce_sys")
set(live "livearea/contents")
# VitaSDK splits the packer's arguments on spaces in source paths.
foreach(file icon0.png pic0.png ${live}/bg.png ${live}/startup.png ${live}/template.xml)
    configure_file("vita/sce_sys/${file}" "${art}/${file}" COPYONLY)
endforeach()
string(APPEND VITA_MKSFOEX_FLAGS " -s VERSION=${BOF3X_VITA_VERSION}")
vita_create_vpk(bof3x.vpk BOF3XVITA eboot.bin VERSION ${BOF3X_VITA_VERSION} NAME "Breath of Fire III"
    FILE "${art}/icon0.png" sce_sys/icon0.png
    FILE "${art}/pic0.png" sce_sys/pic0.png
    FILE "${art}/${live}/startup.png" sce_sys/${live}/startup.png
    FILE "${art}/${live}/bg.png" sce_sys/${live}/bg.png
    FILE "${art}/${live}/template.xml" sce_sys/${live}/template.xml)
