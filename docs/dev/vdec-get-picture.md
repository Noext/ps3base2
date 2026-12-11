# cellVdecGetPicture: a fake success, an unchecked range, a truncated length

## What was wrong

Three defects in the four lines that copy a decoded frame to the guest:

1. **`buf == 0` returned `CELL_OK` having delivered nothing.** The copy was skipped and the caller was told
   the picture had been delivered. That is the fake success this repository forbids.
2. **`buf + n` was never checked.** A destination near the top of the guest window with a large frame
   writes past 4 GiB, and neither `vm::host_write` nor `pgw::write` bounds-checks.
3. **`n` is a `size_t` but `pgw::write` takes `uint32_t`**, so a frame larger than 4 GiB truncated the
   length and copied the wrong number of bytes.

Found by the audit that ranks handler files by reference citations and reads the ones with zero:
`cellVdec.cpp` has 11 handlers and 0 citations.

## What was measured

A probe printed all three: `n=19600000000 -> pgw::write size=2420130816 TRUNCATED`, `buf=0xffffff00 n=4096 ->
end=0x100000f00 (past 4 GiB: YES)`, and `buf=0 -> the picture is dropped and CELL_OK is returned`.

## What proves the fix

`tests/vdec_get_picture.cpp` encodes each shape OLD and FIXED, plus a real 1080p frame and a zero-length copy
that must still pass: **0 failures**.

Full suite **62/62 (100%)**; `check-tests.sh` clean at 62 registered. Game unchanged: **24.54 fps** on RADV,
zero errors.
