# STOREFAST-AUDIT — `rsv::store_range` (`b907af23`)

Lu dans le binaire `storefast-1810` (base `76ae9448`), la branche `perf/storefast`
étant absente du dépôt. Chemin rapide : CAS `ver|64`, copie, publication `ver+128`
si octets changés, `watch_note` si changés.

- **Rapide** : 4/8/16 octets, alignés à leur taille (jamais à cheval), ligne non
  déjà marquée, `GOWA_RSV_FAST ≠ "0"`. Le reste (1/2 octets, non aligné, >16,
  multi-lignes, ligne marquée) prend le chemin historique verrouillé. Octets
  identiques : pas de bump.
- **Kill-switch** : `GOWA_RSV_FAST=0` saute vers le code historique inchangé ; le
  spin de `mark_line` est inerte.
- **Risque** : `mark_line` fait test→load→store non atomique sous verrou de
  groupe. Un CAS rapide entre le load et le store donne deux propriétaires du
  marquage : un bump pour deux stores, bit 64 levé pendant que l'autre copie. Un
  `snapshot` (lwarx/GETLLAR) peut lire une ligne déchirée à version stable ;
  `commit_if` peut valider un PUTLLC dont la fusion est ensuite écrasée (update
  perdu silencieux).

Le run ne tranchera pas : symptôme = divergence rare, pas de lwarx rouge ; gel si
64 reste armé.

**Verdict : risqué** (course fast/slow sur une même ligne). Correctif : CAS dans
`mark_line`.
