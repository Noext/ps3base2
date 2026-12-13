# WAIT-DECISION-TREE — brancher dès les chiffres `framebudget` (aucun run)

**Entrée.** Images appariées ≥50 ms, fenêtre `ly-` (|Δ`total_ms`| ≤5 ms, `draws` ±10 %) : vérifier `draw_ms+submit_ms+wait_ms == total_ms` (`top1_ms ⊆ draw_ms`, `top1≤top5≤draw`). Part de chaque poste dans l'excédent `total_ms−33,4 ms`. **Dominant** = ≥1,5× le suivant, ≥3 paires ; sinon mixte/aucun. Contrôle faussé ⇒ aucune branche.

**Prémisse `STALL-TIMING` (`4224751e`, fenêtre de marche `ly-` +5,2→+62,2 s, n=1 187 — pas le log entier 4 173).** Les ≥4 vb ne sont **pas du travail** : 318/1 187 images (26,8 % de la marche ; B entier 359/4 173 = 8,6 % dilué boot/menus), draw médian 24,3 ms = 3 vb (24,5 ms), submit 0,59 ≈ 0,62 ms, top1 12,1 ms des deux côtés, anti-corrélation lag1 −0,30 (runs ≤3, P(≥4|≥4)=0,05), aucune périodicité, aucun événement corrélé (`ρ(wait,·)≤0,22`). Distribution marche complète : vb=1 83 (7,0 %), vb=2 439 (37,0 %), vb=3 347 (**29,2 %, franchissement draw**), vb=4 206 (17,4 %), vb=5 97 (8,2 %), vb=6–11 16 (1,3 %) ; total moyen 48,0 ms. L'image est prête et attend le tick suivant : la branche `wait` cherche **pourquoi le tick est manqué**, pas « ce qui coûte ». En marche, attente (26,8 %) ≈ draw (29,2 %) en nombre, et l'attente porte les images les plus visibles.

```text
images ≥50 ms appariées, somme vérifiée
├─ wait_ms dominant → tick manqué (image prête, pas du travail) — ordre des discriminateurs
│  ├─ 1. nopace-2342 (attente de grille supprimée) — BA ≤480 s — ⚠ captures obligatoires
│  │    REJETÉ (session 03:02–03:08, NOPACE-RESULT.md) : waits=0, ≥3 vb 24,2 %→61,3 %
│  │    (Δ +37,1 pts [33,6 ; 40,4]), ≥4 vb 1,7 %→2,5 % ⇒ la grille n'est pas la cause,
│  │    elle aligne sur 2 vb ; la famille précision d'attente est disculpée
│  ├─ 2. fifoprio (réveil du thread FIFO) — session mécanisme, BA ≤480 s — ⛔ paquet absent
│  │    accuse : idle_sleeps élevé sur les ≥50 ms, wait corrélé
│  │    succès : idle_sleeps↓ et wait_ms↓ · disculpé si idle_sleeps≈0/inchangé
│  ├─ 3. presentmode-0012 (swapchain, captures t0/t30/t60 obligatoires) — BA ≤480 s
│  │    accuse : present_wait_us≈wait_ms ⇒ la swapchain fait rater le tick
│  │    succès : present_wait_us↓, wait_ms↓ · disculpé si present_wait_us≈0/got≠requested expliqué
│  │    (fifospin-2304 écarté : inopérant par construction ; sans objet vu le rejet nopace)
│  └─ 4. gridanchor-0011 / timeres-2345 (précision/dérive du réveil) — BA ≤480 s
│       DISCULPÉE : grille déjà précise <1 ms et nopace (grille supprimée) dégrade
│       ⇒ ne pas courir ; priorité au corps du draw/record
├─ submit_ms dominant
│  ├─ submitbatch2-2126 (soumission groupée, P2 pixel avant verdict) — BA ≤480 s
│  │    accuse : submits/trame élevé, submit_span grand
│  │    succès : submits/trame→~1, submit_span↓, submit_ms↓, wbuf/wgen stables
│  └─ profondeur de file (chunk/ring, session mécanisme dédiée) — BA ≤480 s
│       compteurs submit/submit_span, wbuf, wgen
│       succès : submit_ms↓ sans wbuf↑ (sinon simple déplacement)
├─ top1_ms dominant (un draw unique très long, top1≈draw_ms)
│  ├─ slowdraw-2324, bras unique sonde ≤480 s + scripts/slowdraw_report.py
│  │    cibler pipe/chunk, units, verts, idx · succès : top1_ms↓ = draw_ms↓
│  └─ drawgroups (mesure seule, bins v/d et *_us par classe) — même session
│       succès : classe fautive nommée, top1_ms↓ sur cette classe
├─ draw_ms réparti (top1 petit, accumulation par draw)
│  ├─ unifone-2206/-hist-2332 : reserves≈1/draw, directes=0, µs/draw↓
│  ├─ texmemo2-2134 : texmemo saved↑ / emitted↓
│  └─ bindmemo-2142 : bindmemo skipped↑ / emitted↓
│       ⚠ DRAWS-MODEL (gap≈16,0 ms+24,8 µs·draws, R²=0,09) : le gain µs/draw
│          seul ne résorbe pas le corps ≥50 ms — levier secondaire.
└─ aucun dominant / somme≠total / framebudget sparse <80 %
    → cause hors compteurs : sonde supplémentaire avant tout levier
      (timers-2205 timers agg, gpustamp-2212 gpu_ms, vblanksync-2316 GVBS1)
```

**Sessions (une session, sans ABBA).** Gabarit mécanisme, `--dry-run` d'abord, md5 complet relu en flux depuis le JSON NAS, taille du `dir`, `BUDGET=480` (BA, 2 manches ≈380–480 s, plafond 16 min) ; remplacer `<id>` par la feuille :

```sh
B_MD5=<md5_JSON> B_SIZE=<dir> EXPECT_B_ID=<id> scripts/xbox-fair-ab-session.sh --order BA smb:_candidates/gta/<id>.dll <tag>
```

Succès **mécanisme** = le compteur de la feuille bouge sur les images ≥50 ms dans le sens prédit, en une session (ni fps ni `spikes/min` seuls). Bras unique sonde pour `slowdraw`/`drawgroups`.

**Seuils de bruit (`REFERENCE-BAND` `190e3368`, n=4 frames).** 1 paire : |Δmoy| ≤4,6 ms, |Δp99| ≤25,7 ms, |Δp99,9| ≤91 ms = bruit ; spikes hors ÷1,75/×1,75 (ABBA ÷1,49). **Le max n'est jamais un critère** — référence contemporaine obligatoire (A `frames-hist`, ABBA), sans elle la session est invalide.

**Écart à signaler.** Le gap moyen de la fenêtre de marche `STALL-TIMING` est 48,0 ms, contre 42,12 ± 1,67 ms sur les quatre manches de référence : +5,88 ms, hors bande ±4,6 ms. Scène de marche contenue ou build différent ? Non tranché — ne pas lire un Δ de levier sur cette fenêtre sans le rappeler.

**Tour console (`TURN-RULES`).** Nouvelle session GTA seulement si autre équipe a rendu `free` depuis, ou console libre ≥5 min. Jamais d'override (`console-turn-override` supprimé), jamais de retry/boucle ni de rafle : verrou pris = arrêt propre (exit 2, tracé).

**Fidélité (bloquant).** Aucune piste ne retire, saute ou fusionne un draw sans accord explicite de Maxime : `draws`/image, ordre et pixels inchangés (preuve P0/P1/P2 selon la classe). Tout gain par suppression est rejeté, pas un levier.

**Aucun poste dominant.** Ne forcer aucune branche : la cause est hors des compteurs actuels. Ajouter la sonde supplémentaire ci-dessus, revérifier la jointure, puis seulement rouvrir l'arbre.

**Reste inexpliqué.** Les stalls à ≥4 vb en marche (318/1 187 = 26,8 % de la fenêtre `ly-` ; 359/4 173 = 8,6 % sur B entier, individuels 14,9–141,4 ms) et l'absence de cause événementielle : ni `SLOWCREATE`, ni `shader dumped`, ni uploads, ni `fs: open` ne prédisent le tick raté. La famille attente est en grande partie disculpée (`nopace` rejeté, grille précise <1 ms) : ne restent côté attente, non testés, que `presentmode` (swapchain) et `fifoprio` (réveil). Priorité au corps du `draw`/`record`.
