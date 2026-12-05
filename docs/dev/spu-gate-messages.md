# The SPU gates named a directory but not the file

## What was wrong

Two CMake gates refuse to configure when a title's generated SPU sources are absent. Both messages said what
to *do* without saying what the check *looks for*:

- `CMakeLists.txt:83` -- "A title with no SPU natives can still build: create the stamp with an empty file to
  say so explicitly." The file it tests is `${PS3BASE_SPU_NATIVE_GEN_DIR}/generated.txt`.
- `CMakeLists.txt:254` -- "SPU AOT sources not found in ... Run: python tools/setup.py". The file it tests is
  `${GOWA_SPU_GENERATED_DIR}/spu_registry.cpp`.

## Why it matters

Measured, not supposed: I had to build this title from scratch, read the first message, guessed `.no-spu`, and
lost **two configure attempts** before reading the CMake source to find the real name. A player with no SPU
code -- which is every player of this title, since it ships no SPU images and imports no `cellSpurs` -- hits
exactly this wall on first build.

## What was fixed

Both messages now name the file and print a command that can be pasted:

```
  mkdir -p ${PS3BASE_SPU_NATIVE_GEN_DIR} && : > ${PS3BASE_SPU_NATIVE_GEN_DIR}/generated.txt
```

## What proves it

Each gate was triggered deliberately with an empty directory and the new text observed:

- gate 1, `PS3BASE_SPU_NATIVE_GEN_DIR=/tmp/emptyspu` -> prints the `mkdir -p ... && : > .../generated.txt` line.
- gate 2, a dir holding only `generated.txt` -> prints the `spu_registry.cpp` line.

A normal clean build is unaffected: `cfg=0`, `build=0`, **64/64 tests pass**.

## What this is not

Not a logic fix. The gates were right; only their instructions were incomplete. Recorded as a documentation
defect so it is not counted among the code defects.
