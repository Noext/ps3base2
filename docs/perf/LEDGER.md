# LEDGER — grand livre de la nuit (12→13 déc.)

Δgap = B−A apparié, fenêtre marche `ly-` +5,2→+62,2 s. Décision : IC95 excluant 0 et |Δ| ≥ 1 ms/image (`MECHANISM-VERDICT.md`). Mesure : 📏 `frames.bin` GFRM1 par image · 📋 compteurs log · 📐 analyse fenêtrée · — aucune session. Sources : `FAMILY-STATUS.md`, `REPORT-NIGHT-20261213.md`, `ARTIFACTS-INDEX.md`.

**Objectif (Maxime, non reformulé)** : 30 fps sans spike — **≥3 vb ≈ 0 en marche** (aujourd'hui 56,0 %). **Jalon intermédiaire autorisé : 0 image ≥4 vb** (aujourd'hui 26,8 %), jamais présenté comme objectif atteint. Reporting : chaque verdict donne `% ≥3 vb` et `% ≥4 vb`, avec la fenêtre et le n (`OBJECTIVE-FORMULATION.md`).

| Levier | Famille | Statut | Preuve chiffrée | Reste à faire |
|---|---|---|---|---|
| `pipecache` | pipelines | prouvé | Δgap −1,83 ms [−3,19 ; −0,66] ; max 581→180 ms ; p99.9 172→139 ms 📏 | deux-boots `pipecache-disk-2350` : boot2 `loaded>0` exigé |
| `finishgate` | attente | rejeté | Δgap +4,06 ms [3,05 ; 5,02] (+10,2 %) ; spikes 77,9→141,3/min (+81 %) ; p99 66,85→69,65 ms 📋 | clos ; seule issue : variante N chunks (`finishgate-nth`, en attente) |
| `gridanchor` | attente | écarté (mesure invalide) | err p50 ≈300 µs, p95 ≈800 µs — grille <1 ms ; `k_resync` 27,8 % >10 % ; GVBS1 absent 📐 | ne pas relancer : réfaction exigerait GVBS1 apparié, sans objet (cause écartée) |
| `pollless` | draw | rejeté | 226 vs 48 spikes/min en session 📋 | clos, ne pas empiler ; `pollonce` (S6) sans objet |
| uploads / `texbudget` | uploads | rejeté — réfuté | 83–95 % des spikes sans upload ; r poolé +0,01 ; 0/880 attribuées 📏 | rien — famille close |
| `chunk800` | draw | rejeté | −4 % en session 📋 | rien ; `chunk1600`/`chunk0` prédits ≤, non testés |
| `interleave` / `vtxoffload` | draw | rejeté (provisoire) | doublon : une seule mesure ; rejet provisoire 📋 | retest seulement si session 0 invalide les BA |
| `lodcull` | draw | étude seule | gain estimé −10…−25 % draws ≈ −3…−8 ms ; requis −27…−35 % (médiane) 📐 | accord Maxime + captures t0/t30/t60 ; prototype figé, éteint par défaut |
| `timeres` (-hist) | attente | en attente | — aucune session | livrer paquet hist NAS (relu 02:30 : absent) ; critère `wake_err_us` p95/max |
| `fifospin` (-hist) | attente | écarté — inopérant par construction | session 0214 : 71× `spins=0 sleeps=0` 📋 (branche fps-unlock sort avant le spin `pending_flip`, `3533c6b7` ; `FIFOSPIN-NOOP.md`) | clos en l'état ; recâblage sans objet, famille attente-precision disculpée (cf. `nopace` rejeté) |
| `fifoprobe` | attente | en attente | — | sonde à créer : déscheduling thread FIFO vs ≥4 vb |
| `nopace` (-hist) | attente | rejeté | ≥3 vb 24,2 %→61,3 % (Δ +37,1 pts [33,6 ; 40,4], z=19,7) ; ≥4 vb 1,7 %→2,5 % ; `waits=0` confirmé (`NOPACE-RESULT.md`) 📏 | clos ; la grille aligne sur 2 vb, la supprimer dégrade |
| `fifoprio` | attente | en attente | — | build + dépôt NAS + sonde hist à porter ; prédiction `prio=15 set=ok` et ≥4 vb ↓ |
| `chunksmall` | draw | en attente | — | build + dépôt NAS (branche sur `dev` seulement au relu) ; ne pas lancer avant paquet |
| `finishgate-nth` | attente | en attente | — | balayage N=1-2-4-8 ; buckets vérifiés dans le binaire avant session ; reprise si Δgap IC95<0 et `waits50` ↓ |
| `spikestack2` | pile (a/e) | **prête** (session à lancer) | paquet relu en flux 13/12 : md5/taille/JSON conformes, `finishgate` 0 — voir `SPIKESTACK2-SESSION.md` | session BA `--probe frames-hist` budget 480 (plan + dry-run exit 0 ; aucun run encore) |

## Ce qui a changé dans notre compréhension

Fenêtre de marche corrigée (n=1 187) : 37,0 % à 2 vb, 29,2 % à 3 vb (draw : 13,8→21,5 ms, attente ~21 ms inchangée), 26,8 % à ≥4 vb (image prête, tick manqué). Les 18 %/8,6 % du log entier diluaient boot/menus. Draw ≈ attente en nombre en marche ; l'attente domine en sévérité. Submit 0,1–0,8 ms, négligeable.

Bruit : |Δmoy| ≤ 4,6 ms sur le gap moyen = bande de référence (n=4). Cette fenêtre : 48,0 ms contre 42,12 ± 1,67 ms → +5,88 ms, hors bande (scène ou build, non tranché). Tout verdict le rappelle.

Critères : Δgap moyen + IC95 décide ; `spikes/min` secondaire (CV 35–55 % ; pipecache +5,5 %/min neutre malgré Δgap confirmé) ; max/p99.9 garde-fou de non-régression, jamais critère seul. Sans `frames.bin` apparié : session invalide. **Reporting : chaque verdict donne les deux chiffres, `% ≥3 vb` et `% ≥4 vb`, avec la fenêtre et le n** — le jalon (0 ≥4 vb) ne conclut jamais à objectif atteint : l'objectif reste ≥3 vb ≈ 0.

Fond : médiane ≈1049 draws/image vs ≈700 tenables à 33,4 ms ; leviers coût/draw cumulés 11,4 ms contre 122–500 ms requis. « 100 % ≤33,4 ms » infaisable sans retirer des draws.

## Questions ouvertes pour Maxime

1. **Budget visuel** — autorises-tu le pop visible d'un culling/LOD (queue : −44…−51 % de draws) ? Captures t0/t30/t60 avant tout run `lodcull`.
2. **Priorité** — famille attente en grande partie disculpée (`gridanchor` précise <1 ms, `nopace` rejeté qui dégrade +37,1 pts ≥3 vb) → couper le corps du `draw`/`record` (24,6 ms dont 17,7 de `record` ; médianes `frames.bin`/`frametimeline.csv` 13/12 sur `76ae9448`, `GUEST-TIME-LEDGER@b8bc7f92`) : **`RECORD-BREAKDOWN` est la priorité**. Côté attente ne restent, non testés, que `presentmode` (swapchain) et `fifoprio` (réveil). **Gains par levier `record`** : seuls `unifone` (2,30 µs/draw ≈2,41 ms/img), `texmemo2` (1,18 µs/draw ≈1,24 ms/img), `vslots2` (~1,40 µs/draw ≈1,47 ms/img) et `bindmemo` (0,36 µs/draw ≈0,38 ms/img) sont sourcés sur `76ae9448` (`DRAW-COST@ec0b1939`, bornes supérieures de poste, aucun levier testé) ; `statememo` **écarté (inopérant)** : offsets du ring strictement croissants par draw ⇒ `saved=0` par construction, le « 16,5 ms/img » était le total du `record` base76 mal attribué (cf. `STATEMEMO-DEAD.md`) ; `clearless` ≤0,5 ms/img vient de `RECORD-COMPOSITION@8bac65ae` (base76, bras non comparables) **à re-mesurer**, et `ringbatch`/`pipememo` n'ont aucune borne (cf. `RECORD-CLAIMS-AUDIT.md`). Leviers `record` viables : `unifone` (2,41), `vslots2` (1,47), `texmemo2` (1,24), `bindmemo` (0,38), `ringmap` (1,5–2,5, en build), `drawbatch`/`counterbatch` (en build).
