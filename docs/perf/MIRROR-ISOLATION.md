# MIRROR-ISOLATION — quel allègement rapporte sur Xbox ?

Variables en `static const bool` au 1er draw (`wgpu_backend.cpp:116-124`), jamais relues : pas de bascule intra-session. Sans rebuild, 1 combinaison = 1 lancement. `PS3BASE_MIRROR_LITE` et `_COUNTERS` restent ON (`mirrorlite:`), `_DUMMY/_CLOCKS/_MISC` constants. Séquence additive, manches courtes (3–5 fenêtres de 5000 draws), même script/charge, H0 répété en fin.

Ordre `_BGKEY/_BE/_STAGEU/_PROBES` :
`H0=0000 H1=1000 H2=1100 H3=1110 H4=1111` (+H0 bis)

Chaque pas : Δ µs/draw (p50/avg `mirrorlite:`) vs manche précédente.

- `_BGKEY` : `hash_hit_pct` élevé = clé hachée qui matche.
- `_PROBES` : `candidates/draws` ≈1 = branche prise, + Δ du pas.
- `_BE` : `memo_hits` témoin (doit rester stable) + Δ résiduel.
- `_STAGEU` : Δ µs/draw résiduel + colonne `stageu` timeline.

- Δ<0 net, indicateur vert ⇒ garder ; H4 doit retrouver le gain total.
- Indicateur rouge (`hash_hit_pct` faible, `memo_hits`≈0, `candidates≪draws`) ⇒ corriger, retester une fois, sinon abandon (`=0`).
- Δ≈0, indicateur vert ⇒ gain absorbé (D3D12) ⇒ abandonner le lot.
- ΣΔ≪total ⇒ interaction : contre-épreuve « tout ON sauf un » sur le lot suspect.
- µs/draw↓, Δ draw≈0 (`stageu`/submit↑) ⇒ temps déplacé : corriger l'aval.

Repli : `PS3BASE_MIRROR_LITE=0` = historique exact `76ae9448`.
