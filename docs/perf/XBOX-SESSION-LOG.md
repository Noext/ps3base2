# Xbox — sessions du 12/12/2026 (log consolidé, aucun run)

## Témoin posix
`witness-1950` (md5 `078a9bb5…`) : 20:30 KO 400, puis 20:34:47 lancé, 20:35:13 app vivante pid 2156 ; `smoke-203426/ps3base.log` l.1 `build: id witness-1950`, l.2 `settings: applied`. **GCC 14-posix validée** (smoke rc=3 : `\r` en fin de build-id, restauration non prouvée). Crashes win32 : sans `libwinpthread-1.dll`, KERNEL32 88, `TlsAlloc`/`*ConditionVariable` vs posix sain KERNEL32 77 (BOOT/BUILD-RECIPE-FORENSICS).

## Sessions precreate-ab (ordre BA : B, puis A=`c36ba73b` unversioned)

| Horaire | Candidate | Verdict | Raison |
|---|---|---|---|
| 20:37:59–20:44:20 | `chunk800-1807` | rejeté | apparié −4,51 %, 64 % à 3 vb ; script : `shader_dumped_walk=3`, pipelines 100→107 non plat |
| 20:44:53–20:51:30 | `interleave-1720` | rejeté | apparié −4,27 %, 76 % à 3 vb ; script : walk=3, 103→111 non plat |
| 20:52:12–20:59:14 | `pollless-1927` | indécis | apparié (`--match-draws 10`) +6,64 %, 8 paires ; brut **comparable=false** (draws/flip 1291 vs 1088) ; script rejeté (walk=2, 96→107) ; sans `frames.bin` |

% chunk/interleave : cross-check de session ; seuls les `launch-*.log` subsistent (logs écrasés par pollless).

## Biais d'ordre
Chunk et interleave ≈ −4 % en BA : hypothèse warm-up favorisant la 2ᵉ manche — non prouvée (pollless non comparable). Contrôle **A/A** (`witness-1950` vs `c36ba73b`) avant tout verdict. Ensuite **ABA/ABBA** (ABBA défaut) et draws/flip ≤10 %.

## File
NAS `_candidates/gta/` (ls) : witness, chunk800, interleave, pollless, precreate-*, asyncpipe-1931, fifoaffinity-1918, putspin-2015, etc. Après forge/LEGO (QUEUE-ORDER) : precreate-probe-2021 → statememo (non déposée) → putspin → fifoaffinity. **Une GTA, une LEGO**.
