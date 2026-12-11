# A hook flag set at an address nobody tests

## What was measured

`set_hook_flag()` reported success for every address inside an image text segment.
`hook_flag_for()` computes `(addr - text_lo) >> 2` and returns `&hook_flags[i][idx]`,
which is valid for ANY address in the segment, entry or not.

But the lifted code only TESTS the flag at a function entry -- one
`if (hook_flags[i][addr >> 2])` per function, 20082 of them across the tree. A hook
placed mid-function therefore sets a byte nobody reads.

Running with `PS3BASE_GAME_HOOKS=1` (the gate that enables the whole game-hook
system) and the new guard printed 30+ addresses, including all four entries of the
patch table at `hooks.cpp:656`:

| patch | address | containing function | offset |
|---|---|---|---|
| `skip_repeated_mip_eviction` | 0x39ea58 | `f_0039ea2c` | +0x2c |
| `wait_previous_edge_list_started` | 0x41c480 | `f_0041be68` | +0x618 |
| `fps_unlock_timestep` | 0x2d0258 | `f_002d01e8` | +0x70 |
| `restore_post_pass_keys` | 0x397540 | `f_003973d8` | +0x168 |

and the eight default blackbox addresses at `hooks.cpp:1456`.

## What was refuted

My first check used `addr >> 2` instead of `(addr - text_lo) >> 2` and reported the
flag absent for EVERYTHING, including a hook known to work (`0x19944`). That was my
formula being wrong, not evidence. With the right formula the distinction is clean:

| address | what it is | flag present |
|---|---|---|
| 0x19944 | a working hook | yes (0x25d1) |
| 0x2d01e8 | a function entry | yes (0xafffa) |
| 0x2d0258 | the fps_unlock patch | **no** |
| 0x39ea58 | the mip patch | **no** |
| 0x41c480 | the edge-list patch | **no** |
| 0x397540 | the post-pass patch | **no** |

## What proves it

`lv2::has_code_at()` is documented in `runtime/kernel.h` as keyed by function ENTRY.
`set_hook_flag()` now refuses an address without lifted code there and says so:

```
W hook: 0x002d0258 is not a function entry: hook flag NOT set, this hook could never fire
```

Verified: with the gate closed the guard is silent and the game runs unchanged (31
flips, 0 errors, 65/65 tests). With the gate open it names every dead hook instead of
setting a flag nothing reads.

## Consequence

Four features were silently doing nothing: repeated mip eviction was never skipped,
the previous edge list was never awaited, the fps unlock never ran (a probe in the
hook fired 0 times in 50 s), and post-pass keys were never restored. The first three
are optimisations, which is exactly why nobody noticed.

Note the second, independent reason they do nothing: `hooks.cpp:1450` returns early
unless `PS3BASE_GAME_HOOKS` is set, and it is not set by default. Both problems had to
be fixed before any of these patches could work.