# SLOT-PLAN-0800 — file des 4 prochains créneaux (aucun run)

**État NAS** (`xbox-nas-verify.py`, flux SMB, file `XBOX-TEST-QUEUE`) : présents `mirror-lite-hist-0452` (`e9844786…`), `frustumcull-sentinel-0555` (`2833144e…`), `winlite-0651` (`41babff2…`), `drawbatch-fix-0525` (`03e08663…`) ; **absents** `spikestack3-0554` (copie locale `9ccd1043…`, 63 637 504 o) et `ringmap-fix-0638`.

**Priorité.** Le coût-seul est clos comme voie jalon (`GAP-VS-DRAW` : `mirror-lite` Δdraw −4,29 ms → Δgap −1,95 ms, ratio 0,46) ; variance/présentation devient la piste principale. Tout verdict ci-dessous se rend en **Δgap apparié ±10 % de draws** (IC95 bootstrap-blocs) et en **Δ≥3 vb / Δ≥4 vb appariés** — jamais en ms de draw.

**Pré-contrôles (tous les créneaux, sinon NO-GO)** : `pre-session-smoke.sh --dll <DLL>` exit 0 ; md5 relu en flux stable et égal à l'attendu ; console libre ≥300 s après `free` ; `python3 scripts/xbox-nas-verify.py <id>` ARMABLE (exit 0). Aucun retry aveugle : un échec s'analyse (cause : md5, charge, fenêtre, sentinelle) avant toute relance unique.

| # | Levier | Question | Durée | Verdict (Δgap apparié ±10 %) | Si échec |
|---|---|---|---|---|---|
| 1 | `mirror-lite-hist-0452` | L'acquis Δgap ≈ −2 ms se confirme-t-il en 2ᵉ session ? | ≥12 min (ABBA 960) | Confirmé : Δgap IC95<0 (attendu ≈ −2 ms), Δ≥3 vb<0, Δ≥4 vb non dégradé | Non confirmé : hypothèse, pas de base pour empiler ; rejouer seulement cause identifiée |
| 2 | `spikestack3-0554` dès dépôt NAS réel | La pile `pipecache`+`mirror-lite` est-elle additive **en gap** ? | ≥12 min (ABBA 960) | Additif : Δgap IC95<0 et \|Δgap pile\| ≥ \|Δgap mirror\| (créneau 1), Δ≥3 vb<0, Δ≥4 vb non dégradé | Absente : créneau sauté, aucun substitut local ; non-additif : pile abandonnée, mirror seul conservé |
| 3 | `frustumcull-guards` manche ON (`frustumcull-sentinel-0555`) | Quel `skipped/tested` ? Seul levier réduisant le **nombre** de draws | 10 min (`--only on`) | `skipped/tested` ≥10 % = vivant → campagne, verdict final Δgap apparié ±10 %<0, Δ≥3 vb<0, Δ≥4 vb non dégradé ; <10 % = abandon | `tested=0` = invalide : diagnostic sentinelle `mode=ON`, relance unique ; pixel divergent = rejet |
| 4 | `PRESENT-STALL` (à bâtir) | Les stalls `flip_wait` expliquent-ils le gap résiduel (variance) ? | ≥12 min (ABBA 960) | Δgap IC95<0, Δ≥3 vb<0, Δ≥4 vb<0, compteurs `flip_wait` en baisse | Pas de DLL : attente ; Δgap ≥0 ou `flip_wait` inchangé = rejeté |

## Commandes exactes

Créneau 1 :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=e9844786ee6b70f277859a64b62103d0 B_SIZE=63610368 EXPECT_B_ID=mirror-lite-hist-0452 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag mirror-lite ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/mirror-lite-hist-0452.dll' mirror-lite-hist-0452
```

Créneau 2 (mêmes A/réglages ; B seulement après `xbox-nas-verify.py spikestack3-0554` ARMABLE) :

```sh
cd /root/Dev/ps3/xbox-proof && A_SRC='smb:_candidates/gta/frames-hist-2332.dll' A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 B_MD5=9ccd1043548d0f8531ce74cc7c1a6e49 B_SIZE=63637504 EXPECT_B_ID=spikestack3-0554 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 BUDGET=960 ./scripts/xbox-session-detached.sh --owner gta --tag spikestack3 ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order ABBA 'smb:_candidates/gta/spikestack3-0554.dll' spikestack3-0554
```

Créneau 3 :

```sh
cd /root/Dev/ps3/xbox-proof && CAND_MD5=2833144e6ba611cd5991b4d891470203 CAND_SIZE=63596032 EXPECT_ID=frustumcull-sentinel-0555 BUDGET=600 ./scripts/xbox-session-detached.sh --owner gta --tag frustumcull-guards-only /root/Dev/ps3/moteur/ps3base2/scripts/xbox-pixel-campaign.sh --levier frustumcull --mode presence --only on --count 200 --interval 0.2 'smb:_candidates/gta/frustumcull-sentinel-0555.dll' frustumcull-sentinel-0555
```

Créneau 4 : même patron ABBA que le créneau 2, `B_MD5`/`B_SIZE`/`EXPECT_B_ID`/`--tag present-stall` remplis au dépôt NAS du levier bâti.

## Ce qu'on n'essaie plus

- Leviers de coût purs sans effet gap (`finishgate`, `counterbatch`, `unifone`, `nopace`, `vslots2`, `gridanchor`) : Δdraw réel, Δgap nul ou inverse (`GAP-VS-DRAW`).
- `residprobes` en prod : sonde gatée OFF par défaut, mesure seule.
- `ringmap-fix-0638` / `drawbatch-fix-0525` avant validation complète (absente du NAS / crash historique `drawbatch-0329`).
- `stageu-lite` empilé sur `mirror-lite` : déjà inclus (`STAGEU-OVERLAP`).
