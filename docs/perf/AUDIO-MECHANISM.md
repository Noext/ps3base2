# AUDIO-MECHANISM — ce qui est écarté, ce qui reste

**Écarté.** `add_data` (audio_hle.h:616) ne contient **aucune attente** : validation,
écriture dans `current_block`, retour ; seul partage avec la trame, `g_lock`, tenu ~10 µs
par période. Le mixage n'est pas le coût : 1876 blocs/5 s, 0 réveil tardif, 668 stale,
**identiques** hp-270/hp2-271 ; seule change `out.write` (cellAudio.cpp:128, `ok=false` →
retour immédiat). Pas de SRC chez nous : `AUTOCONVERTPCM` fait convertir par le **moteur**
(audiodg). Pas d'attente de tick : les intervalles de trame ON ne sont **pas quantifiés**
modulo 5,333 ms (10 classes plates, 707–817) — une attente aurait fait des bosses.

**Mécanisme : surcoût réparti, pas blocage.** Médiane 36,9 → 43,8 ms, moyenne 38,0 →
44,1 ms ; <34 ms inchangées (19,0 % → 13,6 %), bande 34–40 vidée (55,6 % → 13,6 %) au
profit de ≥40 (25,4 % → 72,8 %). +6,1 ms à 26 trames/s = **160 ms/s**, **0,85 ms par
période** : les trois appels WASAPI partagé (`GetCurrentPadding`/`GetBuffer`/
`ReleaseBuffer`) et audiodg qui les suit, à priorité MMCSS au-dessus de nos threads
`prio 2`, prennent ce temps au thread de trame.

**Ligne à ajouter** dans `Output::write` : `audio write: %llu appels, %llu us moy, %llu us
max, %llu ms/s`, dans la ligne `audio stats` existante. Coût : deux `QPC` par appel,
~11 µs/s. ≈160 ms/s → nos appels ; ≈3 ms/s → préemption audiodg.

**Levier minimal.** Grouper : 8 périodes mélangées, un `write` de 2048 frames toutes les
42,7 ms, tampon 100 ms inchangé. 187,5 → 23,4 envois/s, mêmes échantillons, +42 ms de
latence dans un budget déjà à 100 ms.
