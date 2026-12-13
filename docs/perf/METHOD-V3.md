# METHOD-V3 — méthode consolidée

## 1. Session

Lancement détaché (`setsid nohup`, suivi court, jamais de shell attaché
>10 min). Fenêtre `ly-@0.20:25` (20 s), ≥300 images/manche. Charge à
~10 s : **avertissement seul** (1050 ±25 %, jamais de rejet, ρ=0,22).
Tri **post-manche** sur `draws/image` tardif.

## 2. Verdict

`% ≥3 vb`, `% ≥4 vb` **ajustés à 1000 draws/image**
(`xbox-load-adjusted.py`) ; `Δ draw`, `Δ µs/draw` ; pixel : **200 paires,
égalité stricte** (leviers visuels) ; **`DEVICE_LOST`=0**.
Seuils : **6,1 pts** simple, **4,3 pts** ABBA poolé, `|A1−A2|≤5 pts`.
Ajustement valide dans **[950, 1200]** seulement ; hors domaine, sans
`frames.bin` ou <300 images ⇒ invalide, jamais de Δ brut.

## 3. Tour

Libre **≥300 s après tout `free`**, aucun override ni retry (refus =
arrêt). Session ≤16 min, restauration `c36ba73b` prouvée.

## 4. Limites

`≥4 vb` plat (≈2 %, plancher) : aucune conclusion, garde-fou seul.
L'objectif `≥3 vb ≈ 0` exige un **changement d'architecture**, pas des
petits gains (≈1,6 pt/ms).

## 5. Historique des corrections

- **Ordre** : A/A à code égal −9,48 % fps ⇒ BA suspect ; ABBA
  intra-session annule l'effet de manche.
- **Charge** : le « bruit » 24–59 % suivait `draws/image` (r≈0,9) ;
  rejet précoce ⇒ faux rejets → avertissement + ajusté @1000
  (04:08 : 31,0 pts bruts → ≈1,7–7,8 ajustés : bruit).
- **Fenêtre** : rejet sur span >10 % invalidait `counterbatch-0320`
  (360/420, +20,5 % de span) → équité = fenêtre demandée, ≥300 images,
  span signalé non rejetant.
