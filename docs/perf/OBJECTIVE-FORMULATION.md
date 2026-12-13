# OBJECTIVE-FORMULATION — objectif de Maxime, jalon intermédiaire

## Objectif (Maxime — à ne pas reformuler)

**30 fps SANS spike.** À 59,94 Hz, 30 fps stable = chaque image à 2 vb (33,4 ms) ; une image à 3 vb (50 ms) **est** un spike visible.

- **Objectif final = ≥3 vb ≈ 0 en marche** (aujourd'hui **56,0 %**).
- **Jalon intermédiaire autorisé = 0 image ≥4 vb** (aujourd'hui 26,8 %), présenté comme jalon, **jamais** comme objectif atteint.

## Règle de reporting

Chaque verdict donne les deux chiffres, `% ≥3 vb` et `% ≥4 vb`, avec la fenêtre et le n.

## Constat

Marche `ly-` +5,2→+62,2 s, n=1 187 : 37,0 % à 2 vb, 29,2 % à 3 vb (draw), 26,8 % à ≥4 vb (tick manqué) — soit **56,0 % à ≥3 vb**. À 2 vb : 34,4 ms > 33,37 ms ; l'objectif se lit en vb, pas en ms.

## Trois formulations — lecture technique

|Formulation|Aujourd'hui→cible|Implication|Levier|Atteignable ?|Statut|
|---|---|---|---|---|---|
|(a) 0 ≥4 vb|26,8 %→0|Attente supprimée|`nopace-hist`, `timeres`, `fifoprio`|Oui en principe, cause à nommer|**Jalon intermédiaire autorisé**|
|(b) ≥90 % ≤2 vb|44,0 %→≥90 %|Draw <26,5 ms|`pipecache` seul insuffisant ; `lodcull` à valider|Non|Lecture technique : laisse jusqu'à 10 % de spikes ≥3 vb|
|(c) 0 ≥3 vb / 60 s|56,0 %→0|Draw court **et** attente nulle|Les deux familles + coupe ~1049→~700 draws|Non|**Objectif final de Maxime**|

## Conséquence technique

L'objectif final impose de couper le corps du `draw` (**24,6 ms dont 17,7 de `record`**) : **`RECORD-BREAKDOWN` est la priorité**. Le jalon ≥4 vb (attente) ne suffit pas : à 0 ≥4 vb, les 29,2 % à 3 vb resteraient des spikes visibles.
