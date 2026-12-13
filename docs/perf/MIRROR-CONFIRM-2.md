# MIRROR-CONFIRM-2 — confirmation `mirror-lite` (seconde session, verdict Δgap)

Remplace `MIRROR-CONFIRM.md` : même session, nouveau juge. `mirror-lite` est
prouvé en draw sur une session (−4,6±1,0 µs/draw, `MIRROR-LITE-FINAL` ;
Δdraw −4,29 ms, Δgap −1,95 ms, ratio 0,46, `GAP-VS-DRAW`). La confirmation
se juge désormais en **Δgap apparié** (`GAP-VS-DRAW`), pas en ms de draw.

## 1. Pré-vol relu en flux (aucun run, aucune console)

`python3 scripts/xbox-nas-verify.py mirror-lite-hist-0452 frames-hist-2332`
→ **ARMABLE**, exit 0. Flux SMB seul (`smbclient get … /dev/stdout`), aucun
serveur HTTP, rien copié localement.

| | A | B |
|---|---|---|
| Build-id | `frames-hist-2332` | `mirror-lite-hist-0452` |
| md5 relu | `fbb1c43f067fded4ce823aa051a0584a` | `e9844786ee6b70f277859a64b62103d0` |
| Taille | 63 591 936 o | 63 610 368 o |
| Sentinelles | SF+, GOWA+, ARM+ | SF+, GOWA+, ARM+ |
| Compteurs | 1/1 | 3/3, dont `mirrorlite:` (ascii 1) |

## 2. Commande ABBA détachée

Console libre ≥300 s après `free` (tour, `SESSION-PROTOCOL-V2`) ; détaché
via `xbox-session-detached.sh` (`DETACHED-SESSIONS`), ~16 min.

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

## 3. Critère de confirmation (dans cet ordre)

1. **(a)** Δgap apparié ±10 % **≤ −1,5 ms** et IC95 (bootstrap-blocs,
   `xbox-gap-verdict.py`) **excluant 0**.
2. **(b)** Δ≥3 vb apparié **< 0 pt**.
3. **(c)** Δ≥4 vb apparié **non dégradé** (≤ 0 pt toléré à l'IC près).
4. **(d)** Mécanisme : `mirrorlite:` présent dans les logs B ;
   `hash_hit_pct` ≈ 99 %.
5. **(e)** Restauration `c36ba73b` prouvée après session, `DEVICE_LOST=0`
   sur toutes les manches.

Les cinq conditions remplies → **`confirmé`**.

## 4. Ce qu'on ne refait pas / ce qui change le verdict

Pas de re-mesure `pipecache`, pas d'isolation des lots — déjà clos
(`MIRROR-CONFIRM.md` §3, inchangé).

**Δgap IC incluant 0 malgré un Δdraw négatif** → le levier est **réel en
draw mais sans effet gap** : verdict documenté comme tel, pas « gain ».
C'est le cas `finishgate` de `GAP-VS-DRAW` (draw −6,6 ms, gap +4,1 ms) ;
l'outil émet l'avertissement explicite dans ce cas.

## 5. Commande de verdict

```sh
./scripts/xbox-session-verdict.sh <session>   # fenêtre, vb, charge, µs/draw
python3 scripts/xbox-gap-verdict.py <session> # Δgap/Δdraw/Δ≥3/Δ≥4 appariés ±10 %
```

`xbox-window-check` avant tout verdict ; jamais de conclusion sur p50 ni
sur un cumul non fenêtré (`xbox-session-verdict.sh` en-tête).
