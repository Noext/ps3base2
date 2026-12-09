# recomp/lift-rs -- the PPU lift in Rust, on every core

`tools/static_seeds.py` and `recomp/ppu/codegen.py` were the slowest part of a
port. On Ratchet & Clank 2 the lift took **100 s** on a 16-core machine with the
CPU nearly idle, because it is one Python process walking nine images one after
another, image by image and function by function. `recomp/lift-rs` is the same
two tools in Rust, with the same command lines and the same output files, using
all the cores.

The criterion is not "it looks the same". It is: **every generated file has the
same md5 as the Python's**, on three games, and a difference is a bug in the
port -- never an improvement. The Python is still the reference; nothing is
deleted.

## Command lines

Two entry points, chosen by `argv[1]` (a flag means the seeds tool, a path means
the code generator):

    # tools/static_seeds.py
    lift-rs --elf <image.elf> [--out <seeds.txt>] [--name <name>] [--json]
            [--tables] [--code-addresses]

    # recomp/ppu/codegen.py
    lift-rs <images.json> <nid_db.json> <out_dir> [chunk_bytes]

Nothing else differs: the same environment knobs are honoured
(`PS3BASE_STATIC_SEEDS`, `PS3BASE_NO_AUTO_TABLES`, `PS3BASE_TABLE_RULES`), the
same seed files are read from the same places, and the same files are written
(`<image>_NNN.cpp`, `funcs.h`, `table.cpp`, `layout.txt`, and the seed files).
`boost/target` and `Cargo.lock` aside, the crate has **no dependencies**, so a
build needs no network.

## Build

    $ cd recomp/lift-rs && cargo build --release
    $ install -m755 target/release/lift-rs recomp/lift-rs/lift-rs

The binary must live under `recomp/`, at most five directories below it (the
built binary under `target/release/` qualifies). It finds `recomp/landmarks.txt`
-- which `codegen.py` locates from its own file -- by walking up from its own
path. A copy outside `recomp/` still runs but has no landmarks, prints a warning
on stderr, and would produce a `table.cpp` without the landmark table: that is a
difference, so keep the binary where the crate is.

## Wiring a template's lift.sh

Two lines change, nothing else:

    # before
    python3 "$PS3BASE/tools/static_seeds.py" --elf "$elf" --name "$n" --out "$out"
    python3 "$PS3BASE/recomp/ppu/codegen.py" "$manifest" "$nid_db" "$LIFT/ppu"

    # after
    "$LIFT_RS" --elf "$elf" --name "$n" --out "$out"
    "$LIFT_RS" "$manifest" "$nid_db" "$LIFT/ppu"

with `LIFT_RS="$PS3BASE/recomp/lift-rs/target/release/lift-rs"`.

## What is parallel

`std::thread`, one scoped pool per phase, results collected in input order so the
output cannot depend on scheduling:

* every entry of each discovery round (`explore`), the largest single pool of
  work: 175,811 function explorations on Ratchet & Clank 2;
* the island scan of the whole text segment, chunked, with the run merge
  sequential (a run is a fact about consecutive words);
* the `covered` union, built in parallel over functions and OR-ed;
* `looks_like_function` over the islands;
* the emission of every function body, per output file.

The island fixed point (`lift`'s `while True`) stays sequential: iteration k+1
needs iteration k's entries. What was made cheap is that each iteration no longer
walks all 1.9M instructions to recompute what became stale (`Function` caches its
instruction extent, so a round rejects almost every function in O(log |new|)).

## Measurements

Same machine, same minute, back to back: a Harbor 16-core LXC sandbox, 32 GB RAM,
load 13-20 from other tenants (recorded before every run). Python then Rust, same
inputs, same seeds.

| game | Python seeds | Python codegen | **Python total** | Rust seeds | Rust codegen | **Rust total** | ratio |
|---|---|---|---|---|---|---|---|
| Ratchet & Clank 2 (9 images) | 1.02 s | 99.14 s | **100.16 s** | 0.15 s | 4.33 s | **4.51 s** | 22x |
| Minecraft (9) | 0.88 s | 117.44 s | **118.32 s** | 0.09 s | 5.14 s | **5.23 s** | 23x |
| GTA San Andreas (9) | 0.92 s | 26.84 s | **27.76 s** | 0.05 s | 1.45 s | **1.52 s** | 18x |

`static_seeds` is 1% of the lift. The 100 s is the PPU code generator, and
cProfile on Ratchet & Clank 2 (237 s instrumented, 99 s real) says where:

| phase | cumulative | share | what it is |
|---|---|---|---|
| `discover` | 115.7 s | 49% | `explore` 96.2 s over 175,811 function explorations |
| `islands` | 22.2 s | 9% | 14 whole-text scans; the `covered` union is 65M set operations |
| `Emitter.function` | 95.4 s | 40% | `gen_insn` 64.6 s for 4.1M instructions |
| `static_seeds.py` | 1.0 s | 1% | nine images |

So the lift is half control flow and half text generation; the island scan is a
tenth.

The other steps, measured on the same machine:

| step | cost | note |
|---|---|---|
| `static_seeds.py`, 9 images | 1.02 s | 1% of the lift |
| `recomp/spu/codegen.py` | 0.096 s | no capture rounds, writes no file |
| `spu_blocks.py` | not run | only runs when `work/spu-captures` has rounds |
| `tools/jump_tables.py`, 9 images | 4.23 s | not part of lift.sh; 3.32 s for the title alone |

SPU is therefore not part of the 100 s, and jump_tables is 4% of the total and
outside the lift. What is left is the PPU lift, which is what this crate
replaces.

## The equivalence proof

The runnable form is `recomp/lift-rs/check-parity.sh <images.json> <nid_db.json>
<work_dir>`: it lifts with the Python, lifts with the Rust, and diffs the md5 of
every file. The `static_seeds` flags are checked the same way -- `--tables` on
libfs (918 seeds), `--code-addresses` on the Ratchet & Clank 2 EBOOT (28,584
seeds) and `--json` all produce identical files and identical stdout.

```
$ cd /workspace
$ LIFT=ps3base2/recomp/lift-rs/target/release/lift-rs
$ python3 bench.py rc2 ref-manifest            # python: seeds + codegen
  STEPS: seeds rc2=0.40 ... ppu codegen=99.14
  TOTAL 100.16s
$ python3 bench.py rc2-rs ref-manifest $LIFT   # rust: same two tools
  STEPS: seeds rc2=0.15 ... ppu codegen=4.33
  TOTAL 4.51s
$ python3 cmpdirs.py run/rc2 run/rc2-rs
A=run/rc2 files=209  B=run/rc2-rs files=209
IDENTICAL: 209 files, every md5 equal
```

and the same for `mc` (111 files) and `gta` (94 files). Each game was lifted
twice by the Rust on different runs and compared to itself as well: identical,
so the parallel schedule does not leak into the bytes.

```
$ cd recomp/lift-rs
$ ./check-parity.sh ../../recomp/images-gta.json ../../ref/nid_db.json /tmp/parity-gta
python 94 file(s), rust 94 file(s)
IDENTICAL: 94 files, every md5 equal
$ cargo test --release
test isa::tests::suffix_forms_match_isa_py ... ok
test isa::tests::binary_searched_tables_are_sorted ... ok
```

## The size of one file -- the first deliberate difference

Every file above that section is byte-identical to the Python's, and that is still
what `check-parity.sh` proves: it asks for `LIFT_RS_MAX_FILE_KB=0`, the Python's
own grouping. The grouping of functions into files is the one thing this lift now
does differently on purpose, because it costs build time.

`codegen.py` cuts by **guest address**: `(entry - text_lo) / 0x19000`, one file
per bucket. Nothing bounds the *emitted* size, so Ratchet & Clank 2 gets a
`rc2_001.cpp` of 2.53 MB whose largest function alone is 1.92 MB of C. Compiled on
its own that file costs 245 s; on 16 cores it is the critical path of the whole
build, which measured 325.4 s against 258 s of ideal parallel work.

`lift-rs` bounds the emitted size instead: `LIFT_RS_MAX_FILE_KB` (default **1024**,
`0` = the Python's grouping). Bodies are generated once, in address order, and
accumulated into a file until the next body would push it past the cap. A cut is
always **between two functions**, so:

* same functions, same bodies -- `check-repartition.sh` keys every function by its
  entry address and hashes it on its own text: 27 079 functions, every body md5
  equal, in both trees;
* different packing -- 197 files become 303, and the largest file is no longer a
  1.92 MB function plus thirty others. Measured on all three games: R&C 2 197 ->
  303 files and the largest 2.53 -> 2.20 MB, Minecraft 99 -> 131 and 3.11 ->
  2.27 MB, GTA SA 82 -> 118 and 1.83 -> 1.05 MB.

### Measured: R&C 2's lifted sources, same flags as CMake

The number that decides it is the critical path -- the one file the build cannot
finish without. Compiled alone on the same machine, back to back:

```
python grouping  rc2_001.cpp  2534832 bytes (one 1.92 MB function + 31 others)  245.9 s
cap 1 MB         rc2_003.cpp  1916699 bytes (the same function, alone)           241.8 s
```

**The repartition buys 4 s, not a minute.** The giant function is 97% of that
file's compile cost, so moving the other 31 functions out of it changes almost
nothing: the floor is the function.

Parallel builds, `-j16`, three groupings (the host is shared, so these carry the
load at the time -- recorded, and the noise shows):

```
[198 files]  wall 325.4 s (load 10.2)  sum 4122 s (258 s/core)  slowest rc2_001.cpp 325.4 s
[198 files]  wall 282.1 s (load 14.4)  sum 3697 s (231 s/core)  slowest rc2_001.cpp 282.1 s
[1149 files] wall 357.5 s (load 8.0)   sum 5691 s (356 s/core)  slowest rc2_010.cpp 258.7 s
[304 files]  wall 256.0 s (load 7.9)   sum 3899 s (244 s/core)  slowest rc2_003.cpp 256.0 s
```

What those say, with the noise taken out:

1. **A small cap certainly loses.** Every translation unit re-parses `funcs.h`
   (27 079 declarations) and `ppu/ops.h`, and an empty TU that includes both costs
   **1.65 s**. At 256 KB that is paid 1149 times: +1570 s of CPU (5691 against
   4122), more than the packing can ever save.
2. **A cap around 1 MB is a few seconds either way.** Its extra 106 translation
   units cost ~175 s of CPU (+11 s of wall on 16 cores) and its critical path is
   4 s shorter: a wash. The 325 -> 256 s above is the host, not the packing.
3. **The floor is one function.** `f_0005bb48_body` is 2.2 MB of C lifted from a
   single guest function and costs 242 s on its own. No cut *between* functions can
   split it, and 242 s is where this lever stops on 16 cores.

Going below it means cutting *inside* a function: the emitter already emits a
label per basic block, so a function could be cut at a label into a `_part`
continuation called by the previous part. That changes the code of that function,
which this milestone does not do -- and the 242 s above is the measurement that
says it is the only lever left.

Scope: the measurement compiles the lifted sources, which is the half the packing
touches. The runtime objects and the link are the same in both variants.

## Two Python behaviours that are the contract

Both cost a debugging session each, and both are the kind a port "fixes" by
accident:

1. **`analysis.islands` never flushes a run still open when the scan ends.** The
   loop simply stops, so a text tail no function reaches is *not* an island.
   Flushing it lifted 345 functions Minecraft's own lift does not contain.
2. **`Image.word` is handed negative offsets** by two detectors
   (`_register_is_table_base` and `table_dispatch_bctr` walk below the function
   entry), and Python then indexes the text slice from the END. Reproduced
   rather than clamped.

A third, in the data: the PS3 relocation entry is `>QHBBIQ`, so `r_type` is the
four-byte field at offset 12, not the byte at 11. Reading the byte at 11 dropped
15 of libfs's 482 seeds and looked like a plausible port.

## What this does not cover

* `recomp/spu/codegen.py` and `tools/spu_blocks.py` -- the SPU side. On a title
  with capture rounds it is a separate cost, measured at zero here.
* `tools/jump_tables.py`, `layout_for.py` and `prx_relocate.py` -- the firmware
  relocation step, which the template runs before the lift.
* Any change to the algorithm. The Rust reproduces the Python's fixed point, its
  traversal order and its file layout, including the parts that are slow.
