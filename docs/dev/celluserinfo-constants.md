# cellUserInfo: two constants were far larger than the console values

## What was measured

`cellUserInfo.cpp` had `kUsernameSize = 128` and `kUserMax = 64`. The console values are
64 and 16 (RPCS3 `cellUserInfo.h`, read-only reference: `CELL_USERINFO_USERNAME_SIZE = 64`,
`CELL_USERINFO_USER_MAX = 16`).

That made the handler write past the caller's buffer in two places:

| handler | write | caller buffer | overflow |
|---|---|---|---|
| `cellUserInfoGetList` | 64 ids x 4 = 256 B | `CellUserInfoUserList` = 16 x 4 = 64 B | **192 B** |
| `cellUserInfoGetStat` | 4 + 128 = 132 B | `CellUserInfoUserStat` = 4 + 64 = 68 B | **64 B** |

## What was refuted

Neither overflow can be seen at runtime on this title: `cellUserInfo` is cited **zero times**
in the lifted tree. It stayed latent for exactly the reason the citation ranking exists to
expose -- a handler nobody calls is never exercised.

I also thought the same oversized constants were copied into other HLE modules. They were
not: `grep` for `name[128]` and `= 128` turned up unrelated alignment constants in
`cellFiber.cpp` and `cellSync2.cpp`.

## What proves it

`tests/celluserinfo_bounds.cpp` gives the handler a buffer of exactly the documented size
with a canary after it, and checks the canary is intact:

```
ok: 8 checks
```

Reverting the constants fails 3 of 8:

```
FAIL: GetList writes no more than USER_MAX ids (64 bytes)
FAIL: GetStat writes no more than 68 bytes
FAIL: GetStat refuses an id past USER_MAX
FAILED 3 of 8 checks
```

## The handler source is included, not linked

`hle::find` lives in `ppu_runtime.cpp`, which defines the dispatch table and drags in the
whole world. The test defines the fifteen-line registry itself and
`#include "hle/cellUserInfo.cpp"`, so it exercises the real handler rather than a copy.
`cellfiber_contract` does the same.

## Consequence

Neither overflow is reachable on this title, so this is a latent fix -- the fourth of that
kind in this session. It is still worth fixing: a handler that writes 192 bytes past a
caller buffer is a real bug that would corrupt whatever follows the structure, and it would
be invisible until a title that does call `cellUserInfoGetList` hit it.