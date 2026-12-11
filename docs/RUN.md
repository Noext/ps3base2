# Running the game

## The command

Paths below are placeholders: `$REPO` is this checkout, `$DISC` is the folder
holding the disc you mounted (the one with `PS3_GAME/` in it).

```
cd "$REPO"

DISPLAY=:0 \
XDG_RUNTIME_DIR=/run/user/$(id -u) \
PS3BASE_DISC_DIR="$DISC" \
PS3BASE_LOG=info \
PS3BASE_DUMP_FRAMES=200 \
PS3BASE_FRAME_DIR=/tmp/frames \
./build/ps3base --no-launcher
```

`--no-launcher` skips the settings window and boots the disc directly. Drop it
to get the launcher (which is where the disc folder is picked and saved).

## Environment, and the two that must NOT be set

| Variable | Meaning |
|---|---|
| `PS3BASE_DISC_DIR` | Host path of the mounted disc. Without it every `/dev_bdvd` path resolves to `/PS3_GAME/...` and the title finds none of its files. |
| `PS3BASE_LOG` | `error`, `warn`, `info`, `debug`, `trace`. `info` is what the measurements in this repository were taken with. |
| `PS3BASE_DUMP_FRAMES` | Write every Nth presented buffer to disk. See *Looking at a frame*. |
| `PS3BASE_FRAME_DIR` | Where those frames go. Default `frames`. |
| `PS3BASE_BENCH_EVENTS` | Append structured JSONL events (boot stages and successful presents) to this path. Unset means no file and no per-frame I/O. |
| `PS3BASE_BENCH_EVENTS_EVERY` | Sample present events: `N` writes only ordinals that are multiples of `N`. Default (and `0`/`1`) writes every successful present. |
| `GOWA_PRESENT_SNAP` | Capture the presented image every N seconds. See *Present snapshots*. |
| `GOWA_PRESENT_SNAP_NAMES` | `present` (or `counter`) names captures `present_<ordinal>.ppm` instead of `present_<seconds>.ppm`. |
| `DISPLAY`, `XDG_RUNTIME_DIR` | Needed for a window and for the Vulkan loader. Use the real `/run/user/<uid>`, not a scratch directory. |

**Do not set `VK_ICD_FILENAMES`.** Without it the runtime picks the machine's
GPU (here: NVIDIA RTX 4060). Forcing `lvp_icd.json` selects lavapipe, the
software Vulkan implementation, and the run behaves differently.

**Do not set `GOWA_HEADLESS`.** It disables the Vulkan presenter, so the guest
display buffer is never written back and every dumped frame is black. A black
frame under this variable means "no renderer", not "nothing drawn".

## Looking at a frame

`PS3BASE_DUMP_FRAMES=200` writes a `.ppm` per 200th flip, from the exact buffer
the swapchain is fed: `LOCAL_BASE + offset`, `pitch` bytes per row, XRGB8888
big-endian. Each dump logs how many pixels were non-black:

```
frame: flip 0 1280x720 nonblack 0/921600 (0.00%)
```

Under `GOWA_HEADLESS` that number is always zero, for the reason above.

## Structured bench events

`PS3BASE_BENCH_EVENTS=/tmp/run.jsonl` appends one JSON object per line and
flushes each line, so the file is readable while the run is alive and after a
kill. Nothing is written when the variable is unset.

```
{"v":1,"t":"stage","ts_ns":412345678,"stage":"gpu"}
{"v":1,"t":"present","ts_ns":512345678,"n":1,"img":0,"frame":2}
```

`stage` records generic boot landmarks (`boot`, `trace`, `hooks`, `gpu`,
`presenter_ready`, `vm`, `images`, `main_thread`, `run`, `exit`).
`present` is written after `vkQueuePresentKHR` accepted the image (including
`VK_SUBOPTIMAL_KHR`): `n` is the monotonic present ordinal, not the guest flip
count, `img` is the swapchain image index and `frame` is the presenter frame
serial. Events never carry a title path, disc id, seed or licence text.

`PS3BASE_BENCH_EVENTS_EVERY=30` keeps every 30th present event while the
in-process ordinal keeps counting every present; the getter
`gpu::presented_count()` always reports the unsampled total.

## Present snapshots

`GOWA_PRESENT_SNAP=<seconds>` copies the composed swapchain image (after the
OSD is drawn) to `GOWA_SNAP_DIR` (default `.`) as a `.ppm`. With
`GOWA_PRESENT_SNAP_NAMES=present` the file is named after the present ordinal,
`present_0000123.ppm`, instead of elapsed time. The copy is flushed right after
the present submission completes, so the last capture is on disk even when the
process is killed immediately afterwards.

## Judging a run

**Do not grep for "crash".** The string appears on every line of a stack dump,
so a single event produces a dozen matching lines and looks like a dozen
crashes. Judge mechanically:

- **Alive**: the process reaches the timeout (exit 124) and the flip counter
  increased. A run is productive even when it is killed by the timeout.
- **Crashed**: the process ended early with a signal (139 for SIGSEGV, 134 for
  SIGABRT) or a non-zero code.

Count real events, never matches:

```
grep -ac 'crash: signal' log      # events, one line each
grep -a  'rsx: flip' log | tail -1
```

Some `crash: signal` lines are **repaired** page faults: `watch_fault` handles
them and execution continues. They are not failures. The reliable signals of a
dead run are the exit code and a flip count that stops rising.

## Generated files

| Path | Needed? | Notes |
|---|---|---|
| `shader_cache/*.spv` | no | Compiled shaders, keyed by hash. Regenerated on demand. |
| `shader_cache/pipelines.bin` | no | Vulkan pipeline cache. Regenerated. |
| `out/ppu`, `out/gen` | **yes** | Lifted guest code. Produced by `tools/setup.py`; the CMake configure fails with a message if missing. |
| `fw/4.91/reloc/*.elf` | **yes** | Relocated firmware modules, including `libspurs_jq`. Same generator. |
| `bin/mc/mc.elf` | **yes** | The decrypted disc executable. |
| `frames/`, `*.ppm` | no | Frame dumps. |
| `spu_*.ls` | no | SPU local-store dumps from a crash capture. |

Deleting the shader cache is safe. Deleting `out/`, `fw/` or `bin/` requires
re-running `tools/setup.py`.

## Building: never trust an incremental tree

```
cd "$REPO"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build -j 8 --target ps3base
```

`-j 8` is a hard cap: this machine is shared and higher values make it
unusable for anything else.

**If the binary crashes and a fresh tree does not, the tree was stale.** This is
not hypothetical: a `build/` tree carried through dozens of edits, reverts and
re-applies produced a binary that segfaulted 5 times out of 5 in
`std::ostream::sentry`, while the same commit built into a clean tree ran to
the timeout 5 times out of 5 with 661-841 flips each. Nothing in the source
differed. The stale tree had a binary roughly a third of the correct size, which
is the tell:

```
90862096  build/ps3base      # stale: mixed objects and headers
263547760 build/ps3base      # clean
```

Before investigating a crash, do `rm -rf build` and rebuild. The sanitizer
builds (`build-asan`, `build-ubsan`, `build-tsan`) are configured separately
and are only for locating a fault, never for judging a run.

## Verified alive

The five-run check that a change has not broken anything:

```
for i in 1 2 3 4 5; do
  DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/$UID \
  PS3BASE_DISC_DIR="$DISC" PS3BASE_LOG=info \
  timeout 50 ./build/ps3base --no-launcher > /tmp/r$i.log 2>&1
  echo "run $i exit=$? $(grep -a 'rsx: flip' /tmp/r$i.log | tail -1 | grep -oE 'flip [0-9]+')"
done
```

Five `exit=124` with a rising flip count is a pass.

## Driving the menus without a keyboard

The runtime polls SDL for the pad, and `SDL_GetKeyboardFocus()` does not return
our window under Xvfb or a bare WM. Synthetic X key events therefore never reach
`cellPadGetData`, which is why navigating by `xdotool key` is unreliable: the
selection appears to drift and the same menu is re-entered.

Two mechanisms inject at the pad frame instead, independent of the window:

```
GOWA_AUTOPAD='cross@44:0.4,cross@54:0.4,...'   # fixed timeline, brittle
PS3BASE_INPUT_CMD=/tmp/icmd                     # one command per file write
```

`PS3BASE_INPUT_CMD` is the reliable one: the runtime reads the file at the next
frame, holds the button for about four frames by default, and never truncates
the file. It consumes complete lines with a persistent offset, so a writer may
append one line per trigger while the title is already running (this is what
`tools/bench/scenario.py` does). A line without a trailing newline is left for
the next read; a partial append therefore cannot become a press. Write a button
name into the file and nothing else:

```bash
rm -f /tmp/icmd; touch /tmp/icmd
echo cross > /tmp/icmd     # Cross / "X Select"
echo down  > /tmp/icmd     # d-pad
echo up    > /tmp/icmd
echo circle > /tmp/icmd    # Circle / "Back"
echo start > /tmp/icmd
```

`>` and `>>` both work: a line appended to the queue is consumed once, in order.
Optional numbers after the name are the hold and the gap in **milliseconds**
(defaults 66 ms and 1000 ms, converted to 60 Hz pad polls):

```bash
echo 'cross 150 1200' >> /tmp/icmd   # hold 150 ms, then 1200 ms neutral
echo 'rx+ 100 200' >> /tmp/icmd      # right stick X at full positive
```

The consumption offset lives in the runtime process, so start each run with a
fresh file (as above, `rm -f` then `touch`); reusing one file replays the lines
that are already in it when a new process starts.

Available names are the table in `runtime/include/runtime/pad_commands.h`:
`select`, `start`, `up`, `down`, `left`, `right`, `triangle`, `circle`,
`cross`, `square`, `l1`, `r1`, `l2`, `r2`, `l3`, `r3`, plus the axes `rx+`,
`rx-`, `ry+`, `ry-`, `lx+`, `lx-`, `ly+`, `ly-`.

### Verified sequence to "Create New World"

Drive one command at a time and capture between each; the PSN dialogue can
reappear after "Play Game" and has to be closed again each time.

| screen | what is highlighted | command |
|---|---|---|
| TERMS OF USE | Accept | `cross` |
| autosave notice | OK | `cross` |
| main menu | Play Game | `cross` |
| "Online ID currently not online" | Connect to PSN | `down` then `cross` |
| Start Game / Join Game | Create New World | `cross` |
| world creation | World Name (text field) | `down` |
| world creation | Game Mode | `down` |
| world creation | Texture Packs | `down` |
| world creation | Difficulty | `down` |
| world creation | More Options | `down` |
| world creation | **Create New World** | `down`, then `cross` |

From World Name the button list is Name → Seed → Game Mode → Texture Packs →
Difficulty → More Options → Create New World. The list wraps, and a text field
that has focus swallows a `down`, so count the captures rather than the presses.

If the PSN dialogue is on screen when you expected the main menu, send
`down` + `cross` and continue; it does not block progress, it only costs a
round trip.

Validation is mechanical: the log then shows

```
savedata: UserAutoSave v 0x1 user 0 ...
savedata: write u0_BLES01976-OPTIONS/ICON0.PNG  size 0x100e4
savedata: write u0_BLES01976-OPTIONS/OPTVER     size 0x2
savedata: write u0_BLES01976-OPTIONS/OPTDATA    size 0x3cc
```

and the files exist under
`vfs/dev_hdd0/home/00000001/savedata/u0_BLES01976-OPTIONS/`.

## Known state at this commit

The text renders legibly (commit `b20cf58`). The main menu, the PSN dialogue,
Start Game, and the full world-creation screen are all reachable and driven by
`PS3BASE_INPUT_CMD`. Creating a world writes its save. The game's internal
server then faults storing through a null pointer; that is the current wall.


## Forced run (reach the world)

PS3BASE_FORCE is inert unless the variable is set, so a normal run is unchanged.
This is the recipe that gets past the server's 66 ms exit and into spawn-area
generation:

```bash
DISPLAY=:0 XDG_RUNTIME_DIR=/run/user/0 \
PS3BASE_DISC_DIR="$DISC" \
PS3BASE_LOG=info \
PS3BASE_FORCE="f216258=1" \
PS3BASE_INPUT_CMD=/tmp/live.txt \
timeout 1200 ./build/ps3base --no-launcher
```

`f216258=1` overrides r3 to 1 on return from the lifted function at 0x216258
(`f_00216258`), which is the byte read at `CellServer+593` that otherwise ends
the server loop after 66 ms. The list of active forcings and what each one
unblocks lives in `docs/forcings.md`; each is a debt to be replaced by the real
fix.

## One command (preferred)

`tools/run_world.sh <vfs-dir>` prepares and runs everything: clang
RelWithDebInfo build, `bin/`+`fw/` links, generated `out/` sources, a dedicated
VFS (seeded from the main one on first use), Xvfb with automatic restart and
game relaunch if it dies, the title itself, a capture every 30 s, and a
mechanical verdict.

```bash
cd "$REPO"
tools/run_world.sh vfs-N --seconds 900 --tag N
```

The verdict prints state (alive/crashed), exit code, crash count, flip count and
span, capture count and world save count. Exit 0 = alive at the budget, 1 =
crashed, 2 = environment failure.

**No forcing is passed by default.** `f216258=1` is a proven no-op now that the
real NP chain returns a signed-in identity (`force: APPLIED ... r3 0x1 -> 0x1`).
Use `--force SPEC` only to test one deliberately.

## Reaching the world (verified recipe)

`docs/world-on-main.png` is the proof, and it was taken with **no forcing**.

```bash
cd "$REPO"
tools/run_world.sh vfs-proof --seconds 1400 --tag proof
```

Then drive with `/tmp/run-world-proof/input.cmd`. **Screenshot after every press
and read it** -- the sequence below is what worked, but transitions shift by a
second or two between runs.

| # | press | what you should see |
|---|---|---|
| 1 | `cross` | TERMS OF USE -> Accept |
| 2 | `cross` | autosave dialog -> OK |
| 3 | `cross` | main menu (Play Game focused) |
| 4 | `cross` | Start Game panel, Create New World highlighted |
| 5 | `down` x6 then `cross` | new-world form, then generation starts |
| 6 | `cross` every ~20 s | **the autosave dialog recurs; each one eats a press** |
| 7 | -- | at ~410 s the world renders |

Between the form and the world there is no further choice to make: keep pressing
`cross` and watching. The world appears behind the last autosave dialog.

### Traps that cost runs

- **The autosave dialog recurs.** Once for the world save, then periodically in
  game. A blind fixed sequence desynchronises and parks on a dialog forever.
- **The cursor on the new-world form is on `Difficulty: Easy`, not on
  `Create New World`.** Pressing `cross` there toggles the difficulty.
- **`input.cmd` is consumed on read.** A press written during a transition can be
  lost. Write, wait, screenshot.
- **Never let two instances share `DISPLAY=:0`.** Both windows accept
  `xdotool ... | tail -1`, so a press can go to the wrong game. The script uses
  `setsid` and a process-group kill to prevent this; check
  `pgrep -c -f 'build/ps3base'` is 1 before blaming the emulator.

### Reading a run

```
state      : alive / crashed / environment failure
exit code  : 124 means the budget was reached (good), 139 is a segfault
crashes    : number of "crash: signal" lines
flips      : rsx frame flips -- if this is 0 the renderer never ran
flip span   : first -> last flip, so you can see when it stalled
world saves : GAMEDATA files in the VFS; 3+ means worlds are being written
```

### Known remaining defects

- Loading an existing world returns `-2` from the file callback after
  `METADATA` and `THUMB`, before `GAMEDATA`. `THUMB` is announced as
  `NORMALFILE` where RPCS3 uses a content type.
- `f_0064c044` crashes `(4J) Server` (`lr=0x64c0fc`) on long sessions: a
  corrupted linked-list pointer read as if it were a node.

## Measured corrections to this document

Two claims in this file were wrong and are retracted with measurement:

**"The keyboard focus guard is why `xdotool key` never reaches the game."**
Wrong. Under Xvfb with no window manager, `SDL_GetKeyboardFocus()` returns our
window immediately (`GetKeyboardFocus == our_window` at t=0.000), the guard at
`host_input.cpp:202` passes, and a press does reach `cellPadGetData`
(`pad: frame 2537 bytes 00 7c 40 00 80 80 80 80`, `b[2]=0x40` = D-pad down).

**The real cause: an X key press lasts too briefly to be sampled.**
`xdotool key` sends press and release within the same millisecond;
`poll_pad` reads `SDL_GetKeyboardState` once per frame at ~60 Hz, so a 0 ms
press falls between two polls and is never seen.

| Input | Frames where the pad was active |
|---|---|
| 10x `xdotool key Down` (0 ms press) | **6** -- about 90% lost |
| 10x `keydown`/`keyup` at 120 ms | **69** -- reliable |
| 10x `xdotool key Down` after the latch fix | **57** -- 10 of 10 seen |

`host::note_key` now latches a scancode for 5 frames on `SDL_EVENT_KEY_DOWN`, so
even a zero-length press is observed. `PS3BASE_ALLOW_UNFOCUSED_INPUT=1` lifts
the focus guard for a server with no window manager (the guard stays on by
default so a real desktop keeps normal behaviour).

**For scripts:** never `xdotool key X`; use
`xdotool keydown X; sleep 0.15; xdotool keyup X`.

## One display per run

`run_world.sh` derives a display from the VFS path and starts its own Xvfb
there; `--display :NN` overrides. Sharing `:0` between runs makes windows steal
each other's focus and pad input, and a capture can photograph another run's
game. Kill a run by its process group (`kill -9 -- -$GAME_PID`), never by image
name: `pkill -9 -x ps3base` kills every other agent's run too.

## Playability: what works, what does not

Driven entirely by real X events, no input file and no forcing
(`docs/playability-21/REPORT.md`):

| Action | State |
|---|---|
| movement | **works** |
| breaking a block | **works** (HUD confirms "R2 Mine") |
| inventory open | **works** (player model, armour slots, 9x3 grid) |
| placing a block | **works, in Survival** (`docs/playability-31/`) |

Placing failed in **Creative** for a game reason, not an input reason: the broken
block vanishes and drops nothing, so the hotbar stays empty and L2 has nothing to
place. In **Survival** the broken block becomes a pickup that fills slot 1 and L2
becomes effective.

Verified sequence, keyboard only, no forcing:

```
z (terms) -> z (autosave) -> z (Play Game) -> z (Create New World)
-> Down x6, VERIFY the cursor is on Create New World -> z
-> ~250 s of generation -> Survival world (hearts, hunger, empty hotbar)
-> g (right stick down, aim at the ground)
-> hold 3 for 2.5 s   (R2 = mine) -> a one-block hole
-> i (left stick forward) 1.2 s -> walk onto the drop; dirt fills slot 1
-> g (look at the ground) -> 1 (L2) 0.4 s -> block placed, slot 1 empty
```

The HUD is the reliable indicator: it reads `L2 Place` when the hand holds a
block and `R2 Mine` when it is empty.

**Measured negative:** the D-pad does not change the selected hotbar slot in this
build (Right x3 and Left x3, the bytes arrive, the hotbar is identical to the
pixel), and there is no keyboard binding to choose a slot. Not blocking, because
a pickup lands in slot 1, which is already selected.

**Trap that costs runs:** without keyboard bindings for the right stick, the
camera cannot turn and L2/R2 have no target. A run was lost concluding "breaking
does not work" while the pad bytes were perfect. `R/F/T/G` now drive the right
stick.

**Two limits of this container, stated as limits:**

- **No GPU presentation without Xvfb.** The RTX 4060 does the rasterisation
  (`renderD128`, driver 590.48.01) but presentation goes through Xvfb: there is
  no `Xorg`, no `xinit`, and no way to present on DRM/KMS from here. In-game
  is ~24-30 fps.
- **No real gamepad.** No `/dev/input`, no `/dev/uinput`.
  `SDL_AttachVirtualJoystick` is present in the installed SDL3 headers and is the
  clean path later; both paths already converge in `fill()`.



## The autosave dialog can repeat indefinitely

A run can sit on the "This game has a level autosave feature" dialog and refuse
every press, however it is sent. Measured on a guard run: 11 queued pad commands
via `input.cmd` and 3 real `keydown`/`keyup` presses, all delivered (the pad
logged them), and the dialog stayed. `vm_map` never advanced, the list walk was
never reached, and `PS3BASE_LIST_GUARD` therefore logged no node.

What that means in practice: **a run is only useful once it is past this
dialog.** Check `grep -c 'sys_vm_memory_map ->'` -- zero means the world was
never created and any instrumentation downstream of the world is untested
regardless of what the verdict block says. The block reports flips and captures,
which stay healthy while the game loops in the front end.

Two things that did work when `input.cmd` did not: real keyboard events
(`xdotool keydown z; sleep 0.25; xdotool keyup z`) advanced past the dialog and
into the new-world form, and the pad path is the one that queues. If one path
stalls, try the other before concluding the emulator is stuck.

## The new-world form wraps

The option list on the new-world form **wraps**: going down past the last row
returns to the first (Bonus Chest -> back to Online Game). A fixed "Down x6"
therefore does not reliably land on `Create New World`; measured, the cursor
reaches it after **Down x2** from the form entry.

Screenshot between presses and count by twos rather than trusting a fixed
number. This is the same family of mistake as the recurring autosave dialog: a
blind fixed sequence desynchronises, and the screen then looks frozen when it is
only waiting on a different row.

## The new-world form: the Seed field swallows navigation

Measured repeatedly while driving a final validation run: after entering the
form, `Down` presses stop moving the selection and the cursor jumps back to the
**Seed** text field. The field takes keyboard focus and consumes the navigation
keys, so a press count that worked on one run does not work on the next.

What did work reliably in the same session, in order:

1. `z` four times to leave the front end.
2. On the form, `Down` five times, then **screenshot**: the cursor lands on
   `Difficulty`, not on `Create New World`.
3. `Down` twice more, then screenshot again -- if the cursor is back on `Seed`,
   the field has taken focus and the count must be restarted.

The robust approach is the one the autosave track ended up building:
`tools/drive_world.py <display> <game.log> [timeout] [shots-dir]`, which drives
by reading the screen rather than by counting presses, and reports
`WORLD-MAPPED` only when the log shows a world. Use it instead of hand-driving
when a run must reach the world reliably.

**Do not count presses as a contract.** Three separate tracks lost runs to
fixed press counts on this form (Down x6, Down x2, Down x5); the field focus and
the wrapping list make any fixed count unreliable.
