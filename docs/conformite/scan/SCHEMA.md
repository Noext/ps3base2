# Scan schema — `docs/conformite/scan/*.json`

Every reader sub-agent writes exactly one JSON file in this directory. The
inventory generator (`tools/conformite_map.py`) enumerates the names and NIDs
itself; these files add the **state** and the **notes** that a text scan cannot
decide. Do not repeat the full function list: only what is stub, absent, or
special.

Rules for the file:

- French notes, short. Technical terms stay in English (stub, HLE, LLE, NID).
- **No code.** No function body, no structure, no copied comment. A state and a
  sentence of behaviour. Constants and CELL_* codes are interface facts.
- Every file states the RPCS3 files it was read from, relative to
  `/root/Dev/ps3/refs/rpcs3`.
- `state` values, exactly these strings:

| state | meaning |
| --- | --- |
| `implemented` | a real body does the work |
| `stub` | registered, body only logs `TODO`/`UNIMPLEMENTED_FUNC`/returns a constant |
| `partial` | some branches are real, some return a placeholder |
| `absent` | declared/exported but no handler at all |

```json
{
  "family": "save",
  "rpcs3_files": ["rpcs3/Emu/Cell/Modules/cellSaveData.cpp"],
  "modules": {
    "cellSaveData": {
      "state": "implemented",
      "notes": "HLE complete: LIST/LOAD/SAVE/AUTO/ FIXED, callbacks via sysutil; see fiche 02."
    }
  },
  "stubs": [
    {"module": "cellSaveData", "name": "cellSaveDataDelete2", "why": "UNIMPLEMENTED_FUNC"}
  ],
  "absent": [
    {"module": "cellSaveData", "name": "cellSaveDataUtility2", "why": "declared, never registered"}
  ],
  "extra": "anything the assembler must not lose (PRX flags, LLE reasons, method ranges)"
}
```
