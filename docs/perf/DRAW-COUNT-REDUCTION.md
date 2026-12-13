# Réduction du nombre de draws — levier image identique ?

Fenêtre marche `ly-` +5,2→+62,2 s, 20 manches uniques (md5), n=26 959 :
`draws`/image moy. 1061, méd. 1044, p99 1453. Cherche du retirable **sans changer l'image**.

**Per-draw absent des archives.** `frames.bin`/`frametimeline.csv` = totaux/image seulement ;
`frameprof.csv` vide (45/45) ; **0 ligne** `drawgroups:`/`slowdraw:` dans tous les logs.
Invisibles, doublons exacts, ≤4 sommets, UI : **non mesurables**, ni prouvés ni exclus.
Agrégats (21 manches, 46,52 M draws) : `skipped` 4068 (**0,009 %**), déjà retirés par le code
(scissor vide/topologie/plage) ; 86,0 sommets/draw ne borne pas la part ≤4.

**Conclusion.** Aucune catégorie image-identique ≥10–20 % démontrable : arbitrage visuel requis
(LOD-cull −10…−25 % estimé, étude seule, accord Maxime). Réouverture : session sonde
`drawgroups-0152` (mesure seule) ; si dégénérés ≥10 % prouvés, `frustumcull` (skip avant bind ;
blend/cible principale/prepass jamais filtrés ; `PS3BASE_FRUSTUMCULL=0`).

| Catégorie | Part | Image identique ? |
|---|---:|---|
| Skippés code | 0,009 % | oui, déjà retirés |
| Images ≤700 draws | 2,40 % des images | n/a scène |
| Invisibles/dégénérés | n/a non mesuré | non démontrable |
| Doublons exacts | n/a non mesuré | non démontrable |
| ≤4 sommets / v1<16 | n/a (moy. 86,0) | non, LOD visuel |
| UI/passes redondants | n/a non mesuré | non démontrable |
| **Total prouvé** | **≈0,01 %** | **visuel requis** |
