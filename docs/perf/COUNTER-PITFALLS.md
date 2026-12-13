# COUNTER-PITFALLS — pièges compteurs

**Règle.** Avant de conclure : vérifier dans le code la **granularité** (unité/seuil) et la **fenêtre** (n, bloc, reset/cumul), la présence en DLL et les lignes émises. Non prouvé = invalide.

| Compteur | Cru → vrai | Parade / contrôle |
|---|---|---|
| `p50` mirrorlite | Fenêtre 5000 → **64 derniers draws** (`ml_samples[64]`) ; 4→18, `avg` stable. | Seul Δ`avg` incrémental (+IC95) conclut. |
| `draws=` drawgroups | Nombre de draws → **total µs** (`rsx_renderer.cpp:3361`). | Recalculer Σ`v1..v5`, vs `g_stats.draws`. |
| `d_unk=100 %` | Distance classée → slot 0 constant, `w=0` : tout inconnu. | `>50 %` ⇒ non concluant, jamais « 0 lointain ». |
| `dus_unk` | Temps par classe → absorbait tout (0152). | Exiger Σ`dus_*`=`total_us` ; unk dominant ⇒ invalide. |
| `>50ms` | Cumul session → **par bloc de 60 flips, reset**. | Sommer tous les blocs ; dernier bloc seul interdit. |
| `hist_total=23` | Histogramme fenêtre → **partiel**, 23 ≪ ≥300 flips. | Exiger `hist_total`=flips fenêtre, sinon `frames.bin`. |
| `finishgate-mech` | Buckets émis → **0 ligne**, absent de `988f1ec2`. | Chaînes DLL en flux avant run ; 0 hit ⇒ non prouvé. |
| `fifospin spins=0` | Actif → **0×71**, code mort (fps-unlock). | Exiger émis **et >0** en manche ; 0 ⇒ invalide. |
