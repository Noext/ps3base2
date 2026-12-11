# Identities, not behaviour

Each file here registers one guest image name (`game::Profile::name()`), and
that is the whole contract. The runtime treats every title the same way, like
the console does: one loader, one LV2, one VFS, one RSX, one SPU.

A profile may not carry:

- `address_hooks()` — a console has no per-title patch list; a watchpoint is an
  operator diagnostic (`PS3BASE_GAME_HOOKS` / the blackbox spec in
  `runtime/src/hooks.cpp`);
- `install_spu_natives()` — handwritten rewrites of a title's jobs are lift
  artefacts, selected by `PS3BASE_SPU_NATIVES` and by their own code;
- `install_ppu_shims()` — a shim a title needs belongs in the shared LV2/HLE;
- `self_path()` — argv[0] follows the SFO of the image that was loaded;
- any environment variable that changes rendering, logging or pacing for one
  title. Those are common settings: `ps3base.log`-level options in
  `runtime/src/settings.cpp`, or a sentinel file in `LocalState` (the FPS
  counter, the GPU probe).

If a title needs a fix, the runtime is wrong for every title: fix it generically.

Two checks enforce this:

- `tools/check_no_game_conditions.py` (ctest `check_no_game_conditions`) fails on
  a game name, title id, `PS3BASE_PROFILE_*` macro or hard-coded image anywhere
  in `runtime/src` outside this directory;
- the UWP block of `CMakeLists.txt` fails the configure if a file in this
  directory grows one of the forbidden overrides.
