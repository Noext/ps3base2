# DRAWGROUPS-FIX-SESSION — session de mesure `drawgroups-fix-0514` (préparation, aucun run)

Sonde de mesure seule (temps CPU par classe de taille, **distance retirée**) sur
`perf/drawgroups` @`c6152d3c` — voir `VARIANT-DRAWGROUPS-FIX.md`. Cette fiche
scelle le paquet et la commande ; elle ne lance rien et ne contacte aucune
console. Canonique : ce fichier dans `drawgroups-wt` (branche
`perf/drawgroups`) ; copie identique sous `moteur/docs/perf/`.

## Paquet vérifié en flux (2026-12-13, NAS `_candidates/gta/`)

- DLL : md5 `ec7ef90dc73bd67834dde3caf1802612`, 63 593 472 o — relu en flux
  NAS (`smbclient get … /dev/stdout`), identique au JSON NAS (`md5`/`taille`)
  et à la copie locale. **Ne pas utiliser `b66a078e…`** (annonce d'un autre
  agent, contredite par le flux ; `VARIANT-DRAWGROUPS-FIX.md` §Build livré
  corrigé en conséquence). JSON NAS : md5
  `d75eae906e6251e0d44ff685fe8f30f3`, 3 858 o.
- Chaînes (`scripts/xbox-hist-verify.py 'smb:_candidates/gta/drawgroups-fix-0514.dll'`
  en flux, compteurs exigés) : `drawgroups: v1=` ×1, `vus1`..`vus5` ×1,
  `done_us`/`skipped_us`/`total_us` ×1, `sessionframes` ×3 ASCII,
  `GOWA_FRAMES_HIST` ×3, `sessionframes armed` ×2 → **ARMABLE (exit 0)**.
  Marqueurs distance `d_lt1=`/`d_unk` ×0 : retrait confirmé dans le binaire.
- Bras A `frames-hist-2332` relu en flux : md5
  `fbb1c43f067fded4ce823aa051a0584a`, 63 591 936 o (conforme à son JSON NAS).

## Commande de session (détaché, BA 480, fenêtre 20 s — sur autorisation du superviseur)

`--dry-run` d'abord, puis lancement détaché (protocoles
`SESSION-PROTOCOL-V2` / `SESSION-QUEUE-0500` #9, mesure seule) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=ec7ef90dc73bd67834dde3caf1802612 B_SIZE=63593472 EXPECT_B_ID=drawgroups-fix-0514 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=480 ./scripts/xbox-session-detached.sh --owner gta --tag drawgroups-fix ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA 'smb:_candidates/gta/drawgroups-fix-0514.dll' drawgroups-fix-0514
```

BA 480 = ordre BA, budget 480 s ; fenêtre 20 s = `ly-@0.20:25`
([t_inj+5,20 ; t_inj+25,20]) ; garde charge 1000. Suivi :
`xbox-session-follow.sh`. Le verdict vblanks de la session fair n'est pas le
critère ici (mesure seule, aucun levier de rendu).

## Ce que la session doit montrer (manches B, `ps3base.log`, fenêtre 60 `present()`)

Ligne : `drawgroups: v1=.. v5=.. draws=.. vus1=.. vus5=.. done=.. done_us=.. skipped=.. skipped_us=.. total_us=..`

1. **Cohérence temps** : Σ`vus1..vus5` = `total_us` (= `done_us`+`skipped_us`)
   fenêtre par fenêtre — plus de temps en `unk` (critère du correctif sur
   0152, où `dus_unk` absorbait tout).
2. **Cohérence nombre** : `draws` = Σ`v1..v5` = `done`+`skipped`.
3. Contrôles : `draws` ≈ `g_stats.draws` de la fenêtre ; `total_us` ≈ temps
   draw CPU (`renderer per frame`). Lecture :
   `python3 scripts/xbox-drawgroups.py <ps3base.log>`.

## Ce que ça tranche — critère

Part du temps des draws <64 sommets (v1+v2) : `(vus1+vus2)/total_us`.

- **≥ 50 %** : la piste « petits draws » reste ouverte — le coût fixe/draw
  pèse le temps ; un culling image identique des petits draws rendrait
  ~cette part (sous preuve géométrique `frustumcull`, jamais sur la taille
  seule).
- **< 50 %** : piste fermée — les petits draws dominent en nombre mais pas
  en temps ; le coût fixe/draw ne rend pas le temps de `draw()`.

## Distance : inexistante — aucune conclusion « hors-champ »

Le bloc distance VP 264 est retiré du code (`rsx_renderer.cpp`, commentaire
l. 3326-3334 : constantes VP nulles, `w=0`, `d_unk` 100 % sur 0152) et absent
du binaire (×0 ci-dessus). **Aucune conclusion « hors-champ » ne pourra venir
de cette sonde.** Seul `frustumcull` (test géométrique bbox clip, build
séparé `frustumcull-0515`, `PS3BASE_FRUSTUMCULL=1`) pourra prouver du
hors-frustum. Taille seule ≠ invisibilité.
