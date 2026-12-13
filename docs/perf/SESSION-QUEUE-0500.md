# SESSION-QUEUE-0500 — file ordonnée des sessions (aucun run, aucune console)

Ordre d’espérance solo (ms/img, non cumulées), bras A unique : `frames-hist-2332` (`fbb1c43f067fded4ce823aa051a0584a`/63591936). `mirror-lite` d’abord : s’il s’effondre comme `unifone` (2,41→0 mesuré), le cumul retombe à ≲8 ms, jalon perdu. Une session à la fois, dans l’ordre.

## Protocole commun (nouveau `SESSION-PROTOCOL-V2`)

- **Détaché** : `xbox-session-detached.sh --owner gta` (`setsid nohup`, suivi `xbox-session-follow.sh`) ; jamais de shell attaché >10 min.
- **Cadre** : `WALK_SCHED='ly-@0.20:25'` (fenêtre 20 s), `CHARGE_BAND=1000` (garde `draws/flip` 1083 ±15 % à ~10 s ; post-manche ±10 %, hors bande ⇒ invalide), `--probe frames-hist`, md5/taille/build-id B relus en flux ; `--dry-run` d’abord.
- **Durées** : ABBA 960 = 16 min max ; BA 480 = 8 min, `mirror-lite` seul (gain ≫ seuil). Jamais plus de 16 min.
- **Verdict — deux chiffres ajustés @1000** : `% ≥3 vb` **et** `% ≥4 vb` (`xbox-load-adjusted.py --reference-load 1000`, Δ Newcombe ; 6,1 pts BA / 4,3 pts ABBA ; `|A1−A2|≤5 pts` sinon invalide) + `Δ draw ms`. `≥4 vb` = garde-fou. Restauration `c36ba73b` prouvée (exit 3 = arrêt), `free` relu.
- **Tour** : GTA seulement après `free` autre équipe ou ≥300 s libre ; refus exit 2 = arrêt, aucun override/retry.

À ne pas reproduire : BA sur levier <2 ms ; vb brut ou niveaux inter-sessions ; fenêtre >20 s.

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=<md5-B> B_SIZE=<size-B> EXPECT_B_ID=<build-id> WALK_SCHED='ly-@0.20:25' CHARGE_BAND=1000 BUDGET=<960|480> ./scripts/xbox-session-detached.sh --owner gta --tag <tag> ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order <ABBA|BA> 'smb:_candidates/gta/<build-id>.dll' <build-id>
```

## File (espérance décroissante, lancer dans cet ordre)

| # | Levier / build-id (md5, taille) | Espérance | Ordre / budget | Verdict attendu — ≥3 vb / ≥4 vb ajustés @1000 (A ≈33 % / ≈2 %) | Rejet |
|---|---|---:|---|---|---|
| 1 | `mirror-lite-hist-<n>` (en build, bac `gta-mirror-lite-hist-0403`) — md5/taille à compléter au dépôt | 7,7–8,5 ms | BA / 480 | ≥3 ≈3–6 % (Δ −27…−30 pts), ≥4 ≈1 % ; Δdraw −7,7…−8,5 ms IC<0, `hash_hits>0`, captures identiques | `hash_hits=0` (inactif), pixel divergent, `DEVICE_LOST`, charge hors bande |
| 2 | `ringmap-<n>` (en build, bac à créer) — md5/taille au dépôt | 1,5–2,5 ms | ABBA / 960 | ≥3 ≈29–31 % (Δ −2,4…−4,0 pts, sous seuil → conclure en Δdraw −1,5…−2,5 ms, IC<0), ≥4 ≈2 % inchangé | compteur levier absent, pixel divergent, `DEVICE_LOST`, charge hors bande |
| 3 | `drawbatch-0329` (`352d46967cc4a4e7f22adf782fd23430`, 63601152) | 0,5–2 ms (inconnu) | ABBA / 960 | ≥3 ≈30–32 % (Δ −0,8…−3,2 pts), ≥4 ≈2 % ; Δdraw −0,5…−2 ms | `merged=0` / refus « BG cache off » massif, pixel divergent |
| 4 | `ringbatch-hist-0428` (`eec5047b062a2e24dbfed7baa591a1fd`, 63589376) | ≈1,5 ms | ABBA / 960 | ≥3 ≈30,6 % (Δ ≈−2,4 pts → ms/draw), ≥4 ≈2 % | `ringbatch:` absent, pixel divergent, crash de désynchro |
| 5 | `vslots2-hist-0334` (`d9cc4881f063712fde6fd7942fee2634`, 63595008) | ≈1,5 ms (1,47) | ABBA / 960 | ≥3 ≈30,6 %, ≥4 ≈2 % ; Δdraw ≈−1,5 ms | `vslots2:` absent / `sauves=0`, pixel ≠0 |
| 6 | `texmemo2-hist-0322` (`29eef997bff37169c464c244bf90b050`, 63594496) | ≈1,2 ms (1,24) | ABBA / 960 | ≥3 ≈31 %, ≥4 ≈2 % ; Δdraw ≈−1,2 ms | `saved=0`, pixel divergent (texture périmée) |
| 7 | `bindmemo-hist-0327` (`a46e52947b2e5ac0feefe3b212ffac29`, 63592960) | ≈0,4 ms | ABBA / 960 | ≥3 ≈32,4 % (Δ ≈−0,6 pt : vb muet, seul Δdraw conclut), ≥4 ≈2 % | compteurs `bindmemo` absents/0 |
| 8 | `counterbatch-0320` (`c6c22db99251204440be5239baa4d170`, 63591424) | inconnu — session faite, invalide | ABBA / 960 (re-test) | à re-mesurer ; attendu Δ <0 si levier réel, garde-fou `|A1−A2|≤5` | dérive >5 pts (invalide à nouveau), charge hors bande |
| 9 | `drawgroups-fix` (en build, étude) | — | mesure seule | n/a : prouver comptes `wclip` + fenêtre complète, pas de verdict vb | `d_unk>50 %` ⇒ distance non concluante |
| 10 | `smallcull` (en build, étude) | — | aucune session | n/a : retrait seulement si hors-frustum prouvé géométriquement | marge taille seule (59,6 %) ≠ preuve d’invisibilité ; lancement interdit sans preuve |

Sources : `BUILDS-STATUS.md`, `SESSION-PROTOCOL-V2.md`, `STACK-PROJECTION.md` (~1,6 pt/ms).
