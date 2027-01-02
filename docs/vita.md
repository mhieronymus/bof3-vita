# PlayStation Vita

**Status:** IN PROGRESS (2027-01-02). Experimental native ARMv7 build,
title ID `BOF3XVITA`. **v0.9** (`00.90` on Vita) means the tested cases
run at 30 FPS and a full playthrough is pending. Earlier test builds used
01.xx numbers. The German PlayStation edition reached the title
screen and the mine on a Vita. See the hardware tests below.

## Install

1. On a computer, use the [desktop launcher](install_process.md). Open
   **Sources** and add your copy of the game. The launcher accepts supported
   PlayStation `.cue`/`.bin` pairs, PSP `.iso` files and the Chinese PC
   installation. Let it finish. Start the game on the computer to check the
   installation. Then close it.
2. Use a Vita that can run homebrew. The renderer needs the shader compiler
   `ur0:data/libshacccg.suprx`. It also accepts
   `ur0:data/external/libshacccg.suprx`. Use a module from your own system.
   The VPK contains the engine only. It has no game data or Sony modules.
3. Back up any existing `ux0:data/bof3x/` folder. Copy the complete `game`
   and `cache` folders from the desktop installation into `ux0:data/bof3x/`.
   Keep both folders writable. Check these paths:

   ```text
   ux0:data/bof3x/game/DAT/
   ux0:data/bof3x/cache/base/exe/data.toml
   ```

   These paths are checks. You need the rest of both folders too.
   Leave the desktop `bof3x.ini` on the computer.
4. Copy `bof3x.vpk` to the Vita. Open it in VitaShell and install it.
   VitaSDK builds this executable with `UNSAFE` for native homebrew access.
   Only install a build you trust. Start **Breath of Fire III**.

If startup fails, save `ux0:data/bof3x/bof3x.log` before you start the
game again. Report the last message, the source edition, the language
and the screen mode. Keep the game files private.

## Controls and settings

Use the directional pad or left stick to move. The face buttons keep their
PlayStation positions. L and R give L1 and R1. Touch the left or right
half of the front screen for L2 or R2. **Hold the right stick to the right for fast forward.**
Release it to return to the current field or battle speed.

**Move the right stick up or press Start + Select** to open Vita Options.
Use up and down to select a row. Use left and right to change it.
Triangle restores all the defaults on this page. Press Cross or Circle
to save the settings and resume play. The Vita menu uses English in all languages.

You can also open the third item on the title screen, or open **Config** in the field.
Use **QoL** for Screen, Fast Forward, Fight Speed and Encounters. Use
**Cht** for EXP and Zenny. Press left or right to change a value. Close
Config to save it. These extra pages need a Latin language layer, such as
`en-US`. With Chinese or Japanese text, edit the file below while the game
is closed. You can also set `language=en-US` if your install has that layer.

| Screen | `wide` | Game view | Picture at 2× |
|---|---:|---:|---:|
| 4:3 | 0 | 320 × 240 | 640 × 480 |
| 16:9 | 1 | 426 × 240 | 852 × 480 |
| Vita (default) | 2 | 480 × 272 | 960 × 544 |

The renderer fits the picture to the panel and keeps its proportions.
Vita mode adds 80 columns per side and 16 rows above and below the
original view. Movies retain their aspect ratio. Some narrow areas have
side borders. Check for gaps at map edges and during transitions.

Default values in `ux0:data/bof3x/bof3x.ini`:

```ini
wide=2
vita.fast=2
vita.battle=1
vita.encounters=100
vita.resolution=2
vita.output=60
vita.fps=1
vita.steady=1
vita.aa=1
cheat.exp=1
cheat.zenny=1
```

- `vita.fast`: 1 turns fast forward off. Use 2, 3 or 4 for the speed.
- `vita.battle`: 1 to 4. The higher of the active speeds applies.
  The game can wait for audio at normal speed. The speed settings are
  targets. The renderer skips some frames above 1×.
- `vita.encounters`: 100, 75, 50, 25 or 0. This scales the step count used for
  random fights. The exact number of fights varies. Scripted battles remain.
- `cheat.exp` and `cheat.zenny`: separate multipliers from 0 to 10.
  For example, set both to 2 for double rewards.
- `vita.resolution`: 1 or 2. At 1× the renderer draws one pixel per game
  unit. At 2× it uses the last column of the table.
- `vita.output`: 0 (Original), 25, 30, 45 or 60. The game runs at 30 ticks per
  second. At 45 FPS the renderer adds a frame halfway between game frames
  every other tick. At 60 FPS it does this every tick. Both modes skip
  extra frames when time is short. On the 60 Hz panel, 45 FPS uses an
  uneven sequence of one, one and two refreshes per frame.
  25 and 30 limit presentations. Speed controls suspend this limit.
- `vita.fps`: 0 (Off), 1 (On) or 2 (Detailed). GAME counts source frames
  and OUT counts presentations per second. 100% is normal game speed.
  The multiplier shows the requested speed. Detailed adds the render
  size and queued SDL audio in milliseconds.
- `vita.steady`: 1 keeps the fractional positions from the engine's 3D
  projection. 0 rounds textured geometry to game pixels.
- `vita.aa`: 1 averages two bilinear samples in the final display pass.
  This also softens text in the game. 0 uses the nearest pixel.
  The Vita menu and counter are drawn after this pass.

The game runs offline. **Loading a ranked save makes the run Casual.**
Keep your original save on the computer. Back up `game/BISLPS??.DAT`
before you replace a game folder. See [save files](save-files.md).

## Build from the repository root

Use VitaSDK with `VITASDK` set, its `bin` folder on `PATH`, CMake 3.25
or later, Ninja, Git and Python 3.11 or later. Install vitaGL, vitaShaRK,
SceShaccCgExt, taiHEN stubs, mathneon and pthread in the SDK. See
[`cmake/vita.cmake`](../cmake/vita.cmake) for the link list. This build
of 01.03 used CMake 3.31.6, vitaGL `1ffcb99e65d979722c37eedd7298e9487f8eedb1`,
vitaShaRK `df24065e65098b2d1ac533760109ad4367573f28` and SDL `release-3.4.16`.
For an existing SDL checkout, add `-DFETCHCONTENT_SOURCE_DIR_SDL3=/path/to/SDL`
to the configure command.

```sh
cmake -G Ninja -B build-vita \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=MinSizeRel
cmake --build build-vita -j4
python3 tools/probes/vita_package.py build-vita
```

The output is `build-vita/bof3x.vpk`. Keep `bof3x` from that build for
symbol lookup. The program requests a 444 MHz CPU clock, a 128 MiB newlib
heap and a 2 MiB main thread stack. Its 64 MiB image includes the 32 MiB
game arena. The Vita build uses SDL3 for the window, audio and gamepad,
and vitaGL for drawing. It runs the Recommended preset with CRT effects
off. The VPK includes original icon, splash and LiveArea graphics.

### Tests without game files

```sh
g++ -std=c++20 -DBOF3X_VITA=1 -Isrc tools/probes/vita_options.cpp -o build-vita/options
build-vita/options
g++ -std=c++20 -O2 -ffunction-sections -fdata-sections -DBOF3X_VITA=1 -Isrc \
  -Wl,--gc-sections tools/probes/vita_interp.cpp -o build-vita/interp
build-vita/interp
arm-vita-eabi-g++ -std=c++20 -Os -ffreestanding -fno-unwind-tables \
  -fno-exceptions -nostdlib -static -mthumb -DBOF3X_VITA=1 -DBOF3X_BASED=1 \
  -Isrc -Wl,-Ttext=0x20000,-e,_start tools/probes/vita_task.cpp -o build-vita/task
qemu-arm -cpu cortex-a9 build-vita/task

# Test the real D3D callers in isolation. Drop unrelated static initializers
# and unwind metadata from copies of the objects.
for f in d3d d3d_lines; do
  arm-vita-eabi-objcopy -R '.init_array*' -R '.ARM.exidx*' -R '.ARM.extab*' \
    build-vita/CMakeFiles/bof3x.dir/src/game/platform/$f.cpp.obj build-vita/$f.probe.o
done
arm-vita-eabi-g++ -std=c++20 -Os -ffreestanding -fomit-frame-pointer \
  -fno-unwind-tables -fno-exceptions -nostdlib -static -mthumb \
  -DBOF3X_VITA=1 -DBOF3X_BASED=1 -D__cdecl= -D__stdcall= -Ibuild-vita/gen \
  -Isrc -Wl,--gc-sections,-Ttext=0x20000,-e,_start tools/probes/vita_draw.cpp \
  build-vita/d3d.probe.o build-vita/d3d_lines.probe.o -lm -lc -lgcc -o build-vita/draw
qemu-arm -cpu cortex-a9 build-vita/draw

# Check full-screen fills with the game's GPU packet builders.
for f in platform/gpu platform/gpu_2 platform/widescreen effect/effect_kind_{11,38,a8}; do
  arm-vita-eabi-objcopy -R '.init_array*' -R '.ARM.exidx*' -R '.ARM.extab*' \
    build-vita/CMakeFiles/bof3x.dir/src/game/$f.cpp.obj build-vita/${f##*/}.probe.o
done
arm-vita-eabi-g++ -std=c++20 -Os -ffreestanding -fomit-frame-pointer \
  -fno-unwind-tables -fno-exceptions -nostdlib -static -mthumb \
  -DBOF3X_VITA=1 -DBOF3X_BASED=1 -D__cdecl= -D__stdcall= -Ibuild-vita/gen \
  -Isrc -Wl,--gc-sections,-Ttext=0x20000,-e,_start tools/probes/vita_overlay.cpp \
  build-vita/{gpu,gpu_2,widescreen,effect_kind_11,effect_kind_38,effect_kind_a8}.probe.o \
  -lc -lgcc -o build-vita/overlay
qemu-arm -cpu cortex-a9 build-vita/overlay

# Test the battle ability window with a synthetic party and message pool.
arm-vita-eabi-g++ -std=c++20 -Os -ffunction-sections -fdata-sections \
  -fno-strict-aliasing -fomit-frame-pointer -mthumb -DBOF3X_VITA=1 -DBOF3X_BASED=1 \
  -D__cdecl= -D__stdcall= -Ibuild-vita/gen -Isrc -Ithird_party \
  -c tools/probes/vita_battle.cpp -o build-vita/vita_battle.obj
for f in battle/battle_item_cmd menu/char text/msg_box; do
  arm-vita-eabi-objcopy -R '.init_array*' -R '.ARM.exidx*' -R '.ARM.extab*' \
    build-vita/CMakeFiles/bof3x.dir/src/game/$f.cpp.obj build-vita/${f##*/}.probe.o
done
arm-vita-eabi-objcopy -R '.init_array*' -R '.ARM.exidx*' -R '.ARM.extab*' \
  build-vita/vita_battle.obj build-vita/vita_battle.probe.o
arm-vita-eabi-g++ -nostdlib -static -mthumb -Wl,--gc-sections,-Ttext=0x20000,-e,_start \
  build-vita/vita_battle.probe.o build-vita/battle_item_cmd.probe.o \
  build-vita/char.probe.o build-vita/msg_box.probe.o -lc -lgcc -o build-vita/battle
qemu-arm -cpu cortex-a9 build-vita/battle

# Test the address passed to the audio decoder.
arm-vita-eabi-g++ -std=c++20 -Os -ffunction-sections -fdata-sections \
  -fno-strict-aliasing -fomit-frame-pointer -mthumb -DBOF3X_VITA=1 -DBOF3X_BASED=1 \
  -D__cdecl= -D__stdcall= -Ibuild-vita/gen -Isrc -Ithird_party -Wno-invalid-offsetof \
  -c tools/probes/vita_stream.cpp -o build-vita/vita_stream.obj
for f in game/platform/music game/crt_rest media/xa_clip media/resample; do
  arm-vita-eabi-objcopy -R '.init_array*' -R '.ARM.exidx*' -R '.ARM.extab*' \
    build-vita/CMakeFiles/bof3x.dir/src/$f.cpp.obj build-vita/${f##*/}.probe.o
done
arm-vita-eabi-objcopy -R '.init_array*' -R '.ARM.exidx*' -R '.ARM.extab*' \
  build-vita/vita_stream.obj build-vita/vita_stream.probe.o
arm-vita-eabi-g++ -nostdlib -static -mthumb \
  -Wl,--wrap=snprintf,--gc-sections,-Ttext=0x20000,-e,_start \
  build-vita/vita_stream.probe.o build-vita/music.probe.o build-vita/crt_rest.probe.o \
  build-vita/xa_clip.probe.o build-vita/resample.probe.o -lc -lgcc -o build-vita/stream
qemu-arm -cpu cortex-a9 build-vita/stream
```

The options test covers geometry, frame scheduling, speed priority, step
scaling and all 65,536 pixel values in each of six 1555 conversion modes.
The interpolation test checks reordered map items, walls, upright panels,
model faces, mixed packet sizes, individual face culling, reordered
sprites, pose changes, reassigned party slots, moving objects,
a blinking clock, a sliding window, a scene change, a framebuffer grab
and the time limit. The task test runs
the Thumb task switch against synthetic records
and checks sleep, restart, exit, registers, stack data and pointer offsets.
The draw test checks palette invalidation, blend states and a triangle strip's vertex pointer,
format and count. The battle test checks the help message and confirmed
ability for all three party slots, four pages and ten cursor positions.
The stream test uses `Music_OpenDecoder`, `Crt_sprintf` and the decoder's
name parser. It checks that the pointer survives a round trip through
the name. The old code returned 2. The corrected code returned 0.
QEMU runs the probes as freestanding Linux processes.
It does not run the VPK.

On hardware, further checks include movie playback and sound, each view in
the same field, the separate Fight Speed setting, reward totals, save and
load, and sleep and resume.

### Startup on hardware, 2026-12-27

The 01.00 dump for `BOF3XVITA` reports stop reason `0x10006` (stack
overflow). The thread stack was `0x86801000..0x86A01000`. The saved SP
`0x8268DF50` was inside the engine stack `0x8258E000..0x8268E000` from
the log. The code segment loaded at `0x81074000`; PC `0x81330E28`
maps to `0x812BCE28` in that build's ELF. `arm-vita-eabi-objdump -Cd`
shows the byte read in `CopyData`'s initial zero check, before it reads
the cache. The address read was inside the image.

The old switch set SP alone. `src/vita/os.cpp` now calls
`sceKernelCallWithChangeStack` to register the stack limits for the
engine and each nested stack. The engine logs the result of
`sceKernelCheckThreadStack` at entry. The first 01.02 test reported
1,048,376 bytes free, passed `CopyData`, loaded `de-DE` and played
the opening STR. The log showed a 960 × 544 display and SDL audio.
The first game frame stopped in `Device_DrawPrimitive`. The format was
`0x8252E1C4` instead of `0x1C4`: `WordArg` had added the image window
to scalar arguments. The revised D3D calls keep scalar values intact
and apply the image offset to address words.

### Performance tests, 01.03

The device reported 444 MHz CPU, 222 MHz bus, 222 MHz GPU and 166 MHz
crossbar after graphics startup. The German opening used a 320 × 240
movie texture. The GPU fits this picture to the panel. Timing starts
after graphics initialization. To include frame timing and late-frame
messages in the log, create `ux0:data/bof3x/profile.txt` before launch.
Delete that file before normal play.

The large-frame matcher uses a table of terrain items and sorted indices
for map and model faces and for cell sprites. It checks up to four nearby
draws in each direction for untagged draws. It checks a 5.5 ms budget
every 64 commands. It skips an intermediate frame if a grab occurs
or more than 10% of the draws have no match. On an earlier 01.03 build,
the original matcher took 47.85 ms on average for 648 draws in an outdoor
scene. The first bounded version took 1.60 ms on average for 582 draws
in the mine. These scenes have different workloads.

### Whelp Breath, 01.04

On 01.03, hold Up and press Cross at the first command menu in the mine.
The German ability window opened, then the Vita reported `C2-12828-1`
at 1×. The scripted cast after a regular attack could finish. Both the
original partial dump and the reproduction mapped to `ItemUnderCursor`
at ELF `0x810E8F34` (`arm-vita-eabi-addr2line` and `objdump -Cd`).
The byte load used `r5 = 0x0525EE34` and `r3 = 0`. The page-2 list at
game address `0x802E34` plus the window base `0x8252E000` gives the
native pointer `0x82D30E34`. Adding the base again yields the bad address.

On Vita, the two ability-list callbacks and the help-message callback
in `battle_3.cpp` now convert their pointer results to game addresses
with `Low32`. The cursor, confirmation check and queue each convert back
once. This restores the original command behaviour. It changes no speed
settings or battle rules.

The ARM probe passed all 120 combinations under QEMU. Replacing just
one adapter at a time with the original pointer cast failed the expected
check: 1 for browsing, 2 for confirmation and 3 for the help text.

On the German Vita install (Vita view, 2× resolution, 60 FPS output,
Fight Speed 1×), start a new game and choose the top command with Up
and Cross. Confirm Whelp Breath and its targets with Cross. Both the
normal run and a second run with the right stick held right for 4×
showed the cursor and help text, defeated both miners and returned to
the field. The log interval from opening `MAGIC120.DAT` to opening
`BATL_RET.DAT` was 6,224 ms and 1,546 ms respectively. Both runs
reloaded `AREA024.DAT` and continued rendering. No new dump appeared.

### Tent rest, 00.90

On 01.04, load a German save in the tent (area 90), use the book and
select **Dich ausruhen**. The screen went black and the Vita reported
`C2-12828-1`. The last stream in the log was `OYASUMI`. Two earlier
dumps and the reproduction mapped to `memcmp` at ELF `0x8141BBB8`,
called from `media::IsXaClip` (`arm-vita-eabi-addr2line` and `objdump -Cd`).

The reproduction's stack held the native buffer address `0x84A1CE30`
in the decoder's `size@address` string. The log placed the arena at
`0x8452E000`, offset `0x02000000` in the Vita image. Adding the window
base `0x8252E000` to the native address again gave `0x06F4AE30` after
32-bit wraparound, exactly the failed read in `r0`. `Music_OpenDecoder`
now passes the game address (`0x024EEE30` in this run) to `%X` with
`Low32`. The decoder's `Wide` restores the original pointer. This keeps
the existing jingle and the wait for playback to finish (DIV-0215).

On 00.90, I loaded the same save twice on the Vita. I selected rest at
normal speed and then with 4× fast-forward held. The log interval from
opening `OYASUMI.DAT` to opening `PL034.DAT` was 7,456 ms and 7,001 ms
respectively. The second run slowed to normal speed while waiting for
audio and returned to 400% afterward. In both runs the party woke up,
Ryu responded to movement and the game returned to 30 FPS with 60 FPS
output at normal speed. No new dump appeared. The save and settings
matched the pre-test copies byte for byte.

### Field models in motion

`RunCell` tracks the packets that each map record emits, independent
of their order in the draw list. Each polygon uses the record address, handler
kind and byte offset in that sequence. This works for mixed packet
sizes and for draw modes between shaded polygons. Changes to other
records cannot shift a fence panel or overlay to a different match.
Two handlers, `MapCell_DrawQuads` and `MapCell_DrawTexQuads`, can cull
individual faces. They tag each visible quad by its own source subrecord
so removing a neighbour cannot change a surviving face's identity.

The game also draws some trees as models (see the [area 9 tree](ultrawide-culls-fix.md#8-the-bands-models-2026-11-15-after-the-round)).
`Sprite_AddDrawRecords` emits one textured quad per face. `Sprite_DrawPass`
sorts the records by depth. As the camera moves, two similar faces can
swap places in that list. Matching by texture and list position can then
put a face in the wrong place for one extra frame.

On Vita, each model face now uses the object and source quad addresses as its
identity. The tag follows the packet through the sort. `Gfx_BeginFrame`
clears the tags for the packet pool it reuses. The other pool stays live.
Both interpolation paths use the identity. The game still draws the
original frames in the same order.

The host probe reverses the order of 12 faces from two models that share
the same quad data. Without the tags, the large-frame matcher reported
300 matches out of 300, but a corner moving from x=66 to x=72 went to
x=36 in the extra frame. With the tags it went to x=69. All corners
passed in both the 32-draw and 300-draw cases. The probe also swaps two
six-panel uprights and checks their shared edges during a turn.

On 2027-01-01, a temporary diagnostic build ran the two matching rules
on the same frame pairs on Vita. The walk followed the path near the
bridge in area 96, with the Vita view, 2x resolution, Reduce wobble and
anti-aliasing. It alternated down-left and up-right twice, 710 ms per
leg. The 30 FPS run added no frames. At 60 FPS, in the 60 moving
midpoints accepted by both rules, the new rule paired 3,864 of 3,868
tagged scenery draws. Of those 3,864, the old rule missed 661 and
paired 13 with a different face. This affected 42 of the 60 midpoints.
One corner went to x=564.3 instead of x=546.1. The counts include
off-screen geometry. They measure draw positions, not visible flickers.

The first v0.9 tree fix without the diagnostic repeated the walk at 30 and 60 FPS.
The game ran at 30 FPS. The output log showed 30 FPS in the first run
and 58–60 FPS in the repeat at 60. Matching averaged 2.39 ms in each
of the two 150-frame samples around that repeat. Random encounters were
off for the comparison and restored to 25% afterward. The save and
settings matched the backups byte for byte. No new crash dump appeared.

The fence beside the bridge still flickered with that first fix. A second
trace placed `MapCell_DrawWalls` panels (kind `0x42`) along the fence.
The first fix covered individual static quads, upright panels and models
but left walls to the search by draw order. A second diagnostic compared
that search with record matching for the remaining map geometry. Near
the fence this group comprised 11 wall panels, two diagonal walls and
one animated quad. With encounters off, the same four 710 ms legs gave
66 moving midpoints accepted by both rules. Record matching paired all
924 draws. The previous rule missed 176 and paired 38 with the wrong
face. These totals include off-screen draws. Neither diagnostic is in
the VPK.

The 00.90 release with record matching ran through camp and the world
map to the bridge. At the fence, four passes with the same inputs gave
56–60, 44–45, 30 and 58–60 FPS at settings of 60, 45, 30 and 60.
The game ran at 30 FPS during those passes. The two 150-frame samples
that included movement in the first pass averaged 2.44 and 2.55 ms
for matching. The world map also had stretches at 30 FPS output with
60 selected. The save and settings matched the backups from the start
of the fence test, with encounters off. No new crash dump appeared.

### Stationary menu pieces

On the German field menu, with the cursor on **Objekte**, the bottom
edge of **Zeit** and the label could jump for one intermediate frame.
`Menu_DrawPlayTime` draws two dots for half of each second. When the
dots return, two more draws precede the repeated pieces of the border.
The Vita matcher used the first similar draw within four slots, starting
at the same position in the list. This could pair one piece with its
neighbour even when both were stationary.

When the command count changes or earlier draws no longer line up,
the matcher now looks for the same position within that search. It
keeps the first candidate if none is stationary. For an aligned list
the original order still wins, so a window can slide by a full tile.
The host test adds and removes both dots, checks the stationary pieces
and checks the midpoint of two different slides.

On 2027-01-01 a diagnostic build compared the two rules on the same
Vita frames at 60 FPS, in Vita view at 2×. With the cursor on **Objekte**,
40 consecutive returns of the dots changed the draw count from 384 to
386. Each time, the previous rule moved 12 border pieces and one glyph
for one intermediate frame. The lower edge moved 16 pixels to the right
and the glyph at (456, 72) moved 24 pixels to the right. With the new
rule all 13 stayed in place on all 40 frames. At 45 FPS, the same
comparison caught nine more jumps with the previous rule and none with
the new one. At 30 FPS the renderer added no frames. The player also
confirmed the improvement on the device.

### Cell sprites during camera movement

The stones in area 96 use `Sprite_Draw`. Each sprite already has an
object ID and a screen position. The large-frame matcher used to look
for that ID only within four draws of its old slot, and only on the same
texture. Depth sorting can move a stone past a row of terrain. If the
matcher missed the stone, the extra frame showed it at its destination
while the ground was still halfway there.

The Vita renderer now indexes the previous frame's cell sprites by
object ID. It moves the current pose by half the change in the object's
screen position, even when the sprite changes texture. This also covers
moving props and actors. A new sprite or a jump past the movement limit
keeps its current position. If the game reassigns party slots after a
battle, the matcher checks for another sprite at both exchanged positions
and leaves the figures in place. The host probe covers these cases and
two props with the same texture.

On 2027-01-01 a temporary Vita build compared both searches on the same
frames at the 60 FPS setting, with encounters off. Near the bushes past
the bridge in area 96, the walk alternated down-left and up-right twice,
740 ms each way. A visible stone changed draw order by up to 55 slots.
In 75 moving frame pairs accepted by both searches, the previous search
missed the stone 28 times, each time outside its four-slot range. The
object lookup put the stone at the expected midpoint in all 75 pairs.
This comparison measured the sprite position before rasterization.

The 00.90 release without the diagnostic repeated the four legs at
60, 45, 30 and 60 FPS. The last seven output samples per run were
57–60, 44–46, 30 and 58–60 FPS. Game logic stayed at 30 ticks per
second. The save and settings matched their backups after the test.
No new crash dump appeared.

### Full-screen shades in the expanded view (2027-01-02)

In chapter 1, `Scena01_Scene08` sets counter 2 to 3 and changes to
area 23. The area setup calls `PlaceEffect(0x11)` for the mountain
cabin. `EffectKind11_DrawShade` used a black quad from y=0 to 320.
The Vita view starts at y=-16. Other effects used tiles from y=0 to
240, so they also missed the bottom 16 rows.

An isolated Vita test recorded the cabin quad and `BattleLoss_DrawBlack`
tile at startup. It drew each over white with a fixed blend and read the
framebuffer. It compared the old edges, the exact view bounds and the
corrected edges using the same vertices. This tested coverage without
replaying the chapter or changing the save. Encounters were off.

| Uncovered pixels | Old edges | View bounds | Corrected |
|---|---:|---:|---:|
| Cabin shade, 480 × 272 | 7,680 | 0 | 0 |
| Cabin shade, 960 × 544 | 31,680 | 960 | 0 |
| Black tile, 480 × 272 | 15,360 | 0 | 0 |
| Black tile, 960 × 544 | 61,440 | 960 | 0 |

At 2×, the vertex shader's half-pixel offset placed the top edge on
the first row of samples. The GPU excluded that row. The fills now
start one native pixel above the view and keep their bottom edges.
The ARM overlay probe checks the packet bounds, the y=120 join of
two-part gradients and the unchanged partial gradient of effect `0x12`.
