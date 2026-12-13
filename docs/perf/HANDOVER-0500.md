⚠ SNAPSHOT DATÉ — ne pas utiliser comme état courant ; voir STATE-0800.md / DELIVERABLE-V2.md
# HANDOVER-0500 — passation perf Xbox (2026-12-13, aucun run)

## 1. Objectif

30 fps sans spike = ≤2 vb/image. Cible : `≥3 vb ≈ 0` (33 % à 1000 draws/image, 53 % à 1150). Jalon `0 ≥4 vb` : garde-fou, jamais objectif.

## 2. Établi

`≥3 vb` suit la **charge** (`≈ −103 + 0,136 × draws/image`, r=0,89). σ à charge fixée **6,8 pts**. Fenêtre **20 s**. Biais d'ordre mesuré. `draw` 24,6 ms, `record` 17,7, **mirror 15,3 ms (82 %)**, seul rendu Xbox.

## 3. Prouvé / rejeté / fermé

`pipecache` prouvé (max 581→180, Δgap −1,83 ms) — chiffre rétracté le 13/12 — voir PIPECACHE-REVISED.md. `finishgate`, `nopace` rejetés ; `unifone` nul. Bundles/command buffers rejouables **fermés**. `statememo` inopérant par construction.

## 4. En cours

`mirror-lite` (7,7–8,5 ms, build, bac `gta-mirror-lite-hist-0403`) ; `ringmap` (1,5–2,5, build relancé) ; `drawgroups-fix` (distance+temps/classe) ; `smallcull` désactivé ; `drawbatch`/`counterbatch` bâtis ; `frustumcull` faisabilité.

## 5. Commandes

Détaché seul, une session, `--dry-run` d'abord. Fenêtre `ly-@0.20:25` = `[t_inj+5,20 ; t_inj+25,20]`. Garde charge 1083 ±15 % ~10 s, post ±10 % (hors bande = invalide). A = `frames-hist-2332` (`fbb1c43f067fded4ce823aa051a0584a`/63591936).

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=<md5-B> B_SIZE=<size-B> EXPECT_B_ID=<build-id> WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag <tag> ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/<build-id>.dll' <build-id>
```

6 ARMABLE (`B_MD5`/`B_SIZE`) : `counterbatch-0320` `c6c22db99251204440be5239baa4d170`/63591424 ; `drawbatch-0329` `352d46967cc4a4e7f22adf782fd23430`/63601152 ; `ringbatch-hist-0428` `eec5047b062a2e24dbfed7baa591a1fd`/63589376 ; `vslots2-hist-0334` `d9cc4881f063712fde6fd7942fee2634`/63595008 ; `texmemo2-hist-0322` `29eef997bff37169c464c244bf90b050`/63594496 ; `bindmemo-hist-0327` `a46e52947b2e5ac0feefe3b212ffac29`/63592960.

Verdict sur ajustés @1000 (jamais bruts) : `xbox-verdict-all`, `xbox-load-adjusted --reference-load 1000`, `xbox-vb-dist --match-draws`, + `Δ draw ms`. Tour libre ou ≥300 s ; refus exit 2 = arrêt.

## 6. Pièges

Charge non contrôlée = verdict invalide. Fenêtre 20 s : équité en correction, vérifier le protocole. `aa-noise.json` en `biais-suspect`. Ne jamais empiler un levier non mesuré.
