# WAIT-DECISION-TREE — brancher dès les chiffres `framebudget` (aucun run)

**Entrée.** Images appariées ≥50 ms, fenêtre `ly-` (|Δ`total_ms`| ≤5 ms, `draws` ±10 %) : vérifier `draw_ms+submit_ms+wait_ms == total_ms` (`top1_ms ⊆ draw_ms`, `top1≤top5≤draw`). Part de chaque poste dans l'excédent `total_ms−33,4 ms`. **Dominant** = ≥1,5× le suivant, ≥3 paires ; sinon mixte/aucun. Contrôle faussé ⇒ aucune branche.

```text
images ≥50 ms appariées, somme vérifiée
├─ wait_ms dominant
│  ├─ fifoprio (priorité thread FIFO) — session mécanisme, BA ≤480 s
│  │    accuse : idle_sleeps élevé sur les ≥50 ms, wait corrélé
│  │    succès : idle_sleeps↓ et wait_ms↓ · disculpé si idle_sleeps≈0/inchangé
│  ├─ fifospin-2304 (spin borné, préflight rejoué) — BA ≤480 s
│  │    accuse : sleeps résiduels · succès : idle_sleeps→0, spins↑, wait_ms↓
│  │    disculpé si plus de sleeps mais wait inchangé (cause GPU/present)
│  ├─ gridanchor-0011 (dérive de grille) — BA ≤480 s
│  │    accuse : err_us p95/max≈wait_ms · succès : err_us↓ et wait_ms↓
│  │    disculpé si err_us déjà petit/inchangé
│  ├─ timeres-2345 (précision du réveil) — BA ≤480 s
│  │    accuse : wake_err_us p95/max grand · succès : wake_err_us↓ et wait_ms↓
│  │    disculpé si wake_err_us inchangé
│  └─ presentmode-0012 (swapchain, captures t0/t30/t60) — BA ≤480 s
│       accuse : present_wait_us≈wait_ms, got≠requested/images inattendues
│       succès : present_wait_us↓, wait_ms↓ · disculpé si present_wait_us≈0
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

**Fidélité (bloquant).** Aucune piste ne retire, saute ou fusionne un draw sans accord explicite de Maxime : `draws`/image, ordre et pixels inchangés (preuve P0/P1/P2 selon la classe). Tout gain par suppression est rejeté, pas un levier.

**Aucun poste dominant.** Ne forcer aucune branche : la cause est hors des compteurs actuels. Ajouter la sonde supplémentaire ci-dessus, revérifier la jointure, puis seulement rouvrir l'arbre.
