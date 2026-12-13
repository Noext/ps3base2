# VERDICT-AUDIT — l'arbitre, ce qui est exact et ce qui ne l'était pas

`scripts/xbox-verdict.py`. Correctif `a9c133c5`, preuve
`python3 scripts/test_xbox_verdict.py` : **39 cas, 0 échec**. Tout tableau de
« bande » antérieur à `a9c133c5` est faux ; les p50 bruts, eux, restent valides
(voir plus bas).

## Trois défauts, corrigés

**1. La bande se sélectionnait sur une moyenne, pas par image.** Le cumul
`drawprof2` était échantillonné puis moyenné sur des fenêtres de 8 intervalles :
900 / 1 300 draws alternés donnaient 1 100, donc **100 % des fenêtres retenues
alors qu'aucune image n'était dans la bande**. Corrigé : `draws_i = cum(t_i) −
cum(t_{i−1})` par image, sélection image par image, interpolation du cumul à
chaque `submit(frame)`.

**2. `kept_pct` mélangeait fenêtres et images.** Le pourcentage affiché ne
disait pas sur quoi il portait ; une fenêtre de 8 images comptait comme une
retenue. Corrigé : `kept_win_pct` et `kept_img_pct` séparés, le second seul fait
foi (rétention minimale **20 %**).

**3. `prepare` prenait le premier dépôt, pas le plus récent.** Premier
`ps3base.xml` / `ps3base.log` du dossier au lieu du dernier : deux runs du même
dossier se mélangeaient (n=13 334 / p50=20 ms au lieu de 3 334 / 30 ms).
Corrigé : `newest_artifact` retient le plus récent, un seul journal par run.

Et un quatrième, plus vicieux : **une capture sans OSD donnait « bande vide »
donc un verdict OK sur un écran noir**. Corrigé : capture sans OSD ⇒ **KO**,
bande invalide ; `draws` absent ⇒ bande ignorée + avertissement.

## Ce qui était déjà exact — et le reste

**Exact.** Cadence identique à un recalcul indépendant sur 4 journaux
(n = 4 257, 4 340, 4 348, 4 119 ; p50, p95, ≥50/min, ≥60/min à **0,0 %**,
tolérance 1 %) ; fenêtre = 180 s avant la dernière soumission ; 7 variantes
d'espacement et de tid acceptées, `exit` exclu. `draws` **est** cumulatif depuis
le boot (1200, 2400, …) et l'outil le différencie : pas de piège cumul/bande.
OSD : dernière capture, bande y336-365 sur 15 captures, 20 952–22 032 px ;
seuil 500 = 2,4 % d'une ligne.

**Conséquence de lecture.** L'extraction des intervalles étant exacte à 0,0 %,
les **p50 bruts restent valides** — c'est la sélection par contenu qui était
fausse. Un p50 mesuré avant `a9c133c5` se cite tel quel ; une ligne « p50 en
bande » ou « % gardé » antérieure ne se cite pas.

**`content_band` par `getattr`** (AttributeError dans `xbox-abab.py`), code 1
rendu : l'outil échoue visiblement au lieu de renvoyer un verdict.
