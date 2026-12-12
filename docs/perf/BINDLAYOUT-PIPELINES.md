# bindlayout — churn pipelines : non observé

D3D12 (`blclean`, A=base76, B=blclean, ABBA, backend 4, 3 470 draws) :
`pipelines 68 (created 68)` à 5 000 et 10 000 draws, 3/3 runs A et B —
plateau après warm-up. Premières paires (vp,fp) identiques A/B.
p50 médian 14→7 µs, p95 35→20 µs.

Monde Linux (RADV) : A `created 21` dès 10 000 draws, stable à 600 000 ;
B `19` à 85 000, stable à 615 000. Drain pipeplan : 8 lignes A, 5 B ;
0 purge/rejet ; 1 écriture B (19 clés), 0 A.

Masques : plan B = 19 clés, 4 valeurs {0x10,0x30,0x800,0x810}, un masque
par (vs,fs) ; réflexion sur 24 SPIR-V monde : ≤5 valeurs dont 0.
Aucune paire identique hors masque (0/19 groupes) — code : cache par
hash de programme, fold pur du masque.

Création D3D12 ~120 ms médian (SLOWCREATE ≤16/run), payée en warm-up,
invisible en p95 de régime.

Reste : `sizeof(PipeKey)=96` des deux côtés (A : padding [92,96) ;
B : masque). Un plan A chargé par B rate le drain une fois, puis ajoute
les clés corrigées. Purger à l'upgrade.

**Verdict : risque non réalisé ; purger `wgpu-pipeplan.bin` au déploiement.**
