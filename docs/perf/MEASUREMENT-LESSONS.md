# MEASUREMENT-LESSONS — leçons de la nuit

## Quatre pièges

1. **Charge.** Même DLL : `≥3 vb` 24 % → 58 % entre sessions ; `≥3 vb ∝ draws/image`
   (r = 0,97 ; ≈0,15–0,20 pt/draw). Composition, pas bruit.
2. **Ordre BA.** A/A 23:12 : **+9,5 % fps** à code égal, manche B gagnante. Les IC
   ne corrigent pas ce biais systématique.
3. **Équité.** Seuils sur la durée totale (±10 %/2 %), pas la fenêtre demandée
   (20 s) : `counterbatch` (+20,5 %) et `pipecache` invalidées à tort, fenêtres
   20 s comparables (n = 393/471).
4. **Sondes vides.** `d_unk = 100 %`, `dus_unk`, `finishgate-mech` absent (0 ligne),
   `fifospin spins=sleeps=0 ×71` (code mort) : vérifier le compteur dans le
   binaire avant de conclure.

## Règles

- **Charge** : verdict sur `≥3/≥4 vb` ajustés @1000 draws/img (950–1200) ou
  ms/draw, jamais le brut inter-sessions.
- **Ordre** : ABBA intra-session ou symétrisation ; `|A1−A2| ≤ 5 pts`, sinon invalide.
- **Fenêtre** : 20 s demandée (`ly-@0.20:25`), ≥300 images/manche ; span signalé,
  non rejetant.
- **Compteurs** : présence dans la DLL, lignes émises, couverture appariée ≥ 50 %.

## Méta

Un levier « rejeté » peut être **non mesuré**. Distinguer : **rejeté** (exercé,
Δ défavorable), **non concluant** (sous seuil ou IC ∋ 0, à refaire), **invalide**
(source/fenêtre/compteur absent).

## Suite

Chaque session donne un Δ interprétable même avortée : fenêtres comparables
(20 s, ≥300 images), sources identiques (DLL de référence, vb gap/log),
compteur prouvé avant run. Abort documenté > verdict sur du vide.
