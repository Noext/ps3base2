# _sys_prx_get_module_id_by_name answered "not found" for everything

## What was wrong

The handler returned `0x8001112E` unconditionally and never wrote the output id. It did not consult the
registry it already maintains: a module that **was** loaded still reported as missing, and the caller's
output pointer was never written.

Found by continuing the audit that found the `load_module_list` defect: `prx.cpp` cites zero references,
so each handler in it was read in full.

## What was fixed

- `lv2::get_object_by_name(name, id_out, obj_out)` added to the object registry (`object.h`/`object.cpp`),
  returning the registry key as the id, because `Object` does not store its own id.
- The handler now searches by the name the guest passes, which `load()` stores in `Prx::name` (the file
  name, e.g. `libsysutil.sprx`). Found: writes the id and returns `CELL_OK`. Not found: keeps the
  not-found code as before.

## What was measured

- `tests/prx_get_module_id.cpp`: a registered name is found and the id is the registry key; an
  unregistered name is not found; the match is exact, not a prefix. **0 failures** against the real
  registry, not a mock.
- Full suite **58/58 (100%)**; `check-tests.sh` clean at 58 registered; `ninja` clean.
- Game unchanged: 24.48 fps on RADV, zero errors. This title never calls the syscall (0 hits in 85 s),
  so the fix is latent, like `sys_fs_access`.

## What is deliberately NOT claimed

The SCE value `0x8001112E` is named `CELL_PRX_ERROR_NOT_STARTED` in this file but was used here as
"not found". This checkout has no reference that settles which meaning is correct, so the fix keeps the
value and names the inconsistency in a comment rather than guessing a different code. Marked
**ASSUMPTION**: the guest passes the bare file name, as `load()` stores it.
