# GOWA_VBLANK_HZ: a measurement knob for the field rate

## Why it exists

`vblank_thread` synthesised a fixed 16 683 333 ns period (59.94 Hz, the console's NTSC field rate, and what
`cellVideoOutGetState` reports as flag 0x0001). This title is the European build, and several unverified
reports say San Andreas runs at 25 fps in PAL 50 Hz, so the question "is the frame rate set by the field
rate?" could not be answered without being able to change it.

## What it does

`GOWA_VBLANK_HZ=<hz>` sets the period to `1e9/hz`. Unset, or outside 20..240, the period is the console's
16683333 ns exactly as before. It is a measurement knob, not a behaviour change.

## What it measured

| vblank | in-game fps |
|---|---|
| 50 Hz | **24.91** |
| 59.94 Hz (default) | **24.90** |
| 120 Hz | **24.90** |

**The field rate has no effect on the frame rate.** The PAL 50 Hz theory is refuted: it is not the display
that gives 25 fps, it is the game.

Supporting measurement: with the sleep floor removed (`GOWA_USLEEP_MIN=1`) the rate is 24.91 against 24.87,
so the 200 us main-thread sleep is a wait, not a limiter. And 24.90 measured against a 25.00 target is a
0.4% difference -- a timer's error, not a hardware limit.

## What it proves about the objective

The title paces itself at 25 fps. Reaching 60 would need the game to ask for 60, which means changing its
code -- forbidden by this repository's rules. The port's own fps-unlock cannot do it either: it is keyed to
another game's addresses and never engages here.
