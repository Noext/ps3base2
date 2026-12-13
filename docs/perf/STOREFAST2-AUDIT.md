# STOREFAST2 — audit du CAS de `mark_line` (`94624c1e`)

**Verdict : sûr.** Résidu : attente sans borne dure, jamais de marque orpheline.

- **CAS avant copie** : oui. `mark_line` (1/2/4/8/16, non alignés, multi-lignes) et le chemin rapide de `store_range` prennent la marque par CAS depuis une version non marquée, avant `cw::block_store`/`memcpy` ; le succès acq_rel ordonne la copie.
- **Marque non écrasable** : tout autre écrivain doit voir `v & 64 == 0` et CASer la valeur entière ; seul le propriétaire publie `saved`/`saved+128`. Le test-puis-store a disparu : plus de marque armée sans propriétaire, le gel `flips=1` de 1810 devient impossible.
- **Progression** : un store rapide ne tente le CAS qu'une fois puis se replie sur le verrou de groupe du lent ; concurrents bornés, le CAS gagne. `spin_wait` : pause, yield, sommeil 1 ms. Famine théorique si une ligne est martelée sans relâche : `mark_cas_fail` élevé, frame longue, jamais un gel définitif.
- **GOWA_RSV_FAST=0** : les cinq instructions d'origine sont identiques (diff vérifié) ; aucun CAS, `mark_cas_fail` jamais incrémenté, ligne `rsvfast:` non émise.
- **Périmètre** : un fichier, 47+/17−, `mark_line` et compteurs seulement ; stores 1/2 octets, non alignés, multi-lignes inchangés (ils héritent du CAS).
