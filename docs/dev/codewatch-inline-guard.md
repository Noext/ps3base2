# codewatch: the note_hit guard was a call on the hottest path

## What was wrong

`rsv::store_range` is the hottest path in the runtime -- 8 to 27 million calls per second, and 63% of the
main PPU thread's stack samples land in it. It called three codewatch hooks on every store:
`block_store`, `check_store` and `note_hit`.

`block_store` and `check_store` are inline and test their own flag first, so an unarmed run folds the test
away. **`note_hit` was an out-of-line function whose first act was to load `g_note_on` and return.** Every
guest store therefore paid a real function call plus an atomic load, in production, for a debug feature
that was off.

## What was measured

Profile of the main thread in game (`GOWA_PROFILE_PPU=MainThread`, depth 3): `cw::note_hit` was **9.2%** of
the samples -- the second-largest entry after libc's sleep.

CPU per frame for the PPU MainThread, measured over 600 frames with `/proc/<pid>/task/<tid>/stat`:

| | ticks / 600 frames | CPU per frame |
|---|---|---|
| before | 1153 | **19.22 ms** |
| after | 1010 | **16.83 ms** |

**12.4% less CPU per frame.**

## What proves the fix

- The frame rate is **unchanged**: 600 flips in the same 25 s window before and after, 24.0 fps. That is
  the prediction, not a disappointment -- the frame is not CPU-bound, so removing CPU work cannot move it.
  If the rate had changed, the measurement would have been wrong.
- `tests/` suite and the game both unchanged: 60/60, 24.4 fps on RADV, zero errors.

## What it means for 60 fps

CPU per frame is now **16.83 ms** against a 60 fps budget of 16.67 ms -- within 1% of fitting. But the
frame takes 40.98 ms of wall clock, so **24 ms of every frame is not CPU work at all**. The limiter is
elsewhere, and this fix, while real, does not address it.
