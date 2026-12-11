# sys_fs_access answered a probe with a lie

## What was wrong

`sys_fs_access` returned `CELL_OK` unconditionally. It takes a path and an access
mode and is the guest's way of asking "can I open this?". Answering OK for a path
that does not exist tells the caller the file is there and readable. The caller
then skips the branch that handles a missing file and goes straight to the open,
which fails -- so the failure surfaces far from its cause, which is exactly what
the repository's "never a fake success" rule exists to prevent.

## What was measured

Scanned all 548 HLE/LV2 handlers for the shapes of fake success:

- handlers returning `RET_OK` with guest out-pointers they never write: **0**.
- handlers whose body is one or two statements ending in `OK`: **16**, read
  individually.

Of the 16, all but `sys_fs_access` are legitimate no-ops: register/unregister
pairs that carry no state, RSX device open/close whose effect the port does not
model, `sys_spu_initialize` which validates its argument then has nothing to do.
`sys_fs_access` was the one that lied: it has a real question to answer and
answered it wrong.

## What proves the fix

Built with `-fsanitize=address,undefined`; `fs_fcntl_e0000017` passes. The game
itself never calls `sys_fs_access` on this title (measured: 0 calls in a 85 s
run), so the fix is invisible to Grove Street -- 24.52 fps on RADV, zero errors,
identical to before. It matters for any title that probes for a save file or an
optional asset before opening it.

Behaviour now: `ENOENT` when the resolved path does not exist, `EACCES` when the
caller asks for write access (the VFS is read-only), `OK` otherwise. The access
bits are the POSIX values, which the guest uses too.
