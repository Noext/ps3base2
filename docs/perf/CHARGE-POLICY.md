# CHARGE-POLICY — charge : avertir tôt, ajuster après, rejeter seulement si inajustable

Base : `CHARGE-CALIBRATION.md` (`baf51a23`, 25 manches archivées). Aucun
indicateur disponible à ~10 s ne sépare les régimes BAS/HAUT :
ρ(`draws/flip` court, tardif) = 0,22 (interpolé 0,12 ; `draws/image`
précoce 0,03), bandes courtes entièrement recouvrantes (BAS méd 1000,
HAUT méd 1042). Les régimes ne divergent qu'à 15–25 s. Toute garde
précoce sur la charge rejetterait du normal sans rien trier.

## 1. Garde précoce (~10 s) : détecter une casse, jamais trier la charge

- `draws/flip` aligné (`counters` × `rsx: flip`, log partiel), centre
  1050 ±25 % = [788, 1313] (`CHARGE_DPF`/`CHARGE_BAND_PCT`, défauts du
  script) : 0/25 faux rejets sur archivées (court normal max 1167).
- Hors bande ⇒ avertissement journalisé + `charge-early-warn.txt`,
  manche **poursuivie** jusqu'à la fin de fenêtre. Pas de `die()`, pas
  de budget rendu pour charge, plus de `charge-reject.txt`.
- Source absente (<2 flips exploitables) ⇒ alarme « pas de preuve ≠
  hors bande », continuation (inchangé).
- La garde ne sert qu'à signaler le grossier (gel, casse) ; une casse
  franche reste attrapée par les contrôles existants : nav (monde
  atteint), totaux fin de manche, `DEVICE LOST`/crash au verdict —
  pas par un seuil de charge précoce.

## 2. Après la manche : ajuster, ne pas rejeter

- Le tri se fait après la manche, sur `draws/image` **tardif** (≥20 s,
  `frames.bin`, sinon `game clear`).
- Verdict sur les **ajustés** : `brut + pente·(1000 − charge tardive)`
  via `xbox-load-adjusted.py --reference-load 1000` (Δ Newcombe sur
  ajustés, jamais sur bruts entre sessions).
- Charge extrême mais dans le domaine ⇒ avertissement seulement
  (« extrême vs régime visé — manche ajustée @1000 »), la manche compte.

## 3. Domaine de validité de l'ajustement

- `LOAD-CURVE` : ajustement valide pour `draws/image` tardif ∈
  **[950, 1200]** (ancres observées : BAS ≈999, HAUT ≈1154 ; droite
  ≈ −103 + 0,136 × charge, r = 0,89). À l'intérieur, la projection @1000
  interpole la droite estimée ; au-delà, elle extrapole.
- Hors domaine (<950 ou >1200) : ajustement refusé — le Δ ajusté est
  `indéterminée`. Seule une comparaison **appariée** à charge égale
  (couverture suffisante) reste lisible, à titre non concluant seul.
  Dans le script de session : marqueur `charge-post-warn.txt` ⇒ verdict
  équité invalide (jamais d'abort en manche).

## 4. Rejet — uniquement si l'ajustement est impossible

On ne rejette que si l'ajustement est impossible :

- pas de `frames.bin` exploitable (ni charge tardive ni vb par image) :
  Δ ajusté indéterminé (`xbox-load-adjusted.py`, exit 3) ;
- charge tardive hors [950, 1200] (§3) ;
- < 300 images fenêtrées (le script refuse dur <100 poolées/bras ;
  ≥300/bras exigé pour un verdict opposable).

Cas de rejet : verdict invalide/indéterminé explicite — jamais un Δ
brut présenté comme concluant remplacement de l'ajusté manquant.

## 5. Risque — l'ajustement est un modèle

Pente 0,136 pt/draw, σ 6,8 pts à charge fixée : l'ajusté projette
chaque manche sur une droite estimée. Un levier qui déplace lui-même
la charge (plus/moins de draws par image) est partiellement absorbé
par la correction. Quand la couverture appariée existe (paires à même
charge), **l'appariement prime** : il mesure, l'ajustement suppose.
L'ajusté ne sert que là où l'appariement est indisponible, et son IC95
inclut l'incertitude de pente.

## 6. Messages du script (`xbox-fair-ab-session.sh`)

- Précoce hors [788, 1313] : `CHARGE HORS BANDE (draws/flip x,±%) —
  avertissement, manche poursuivie (charge non mesurable à ~10 s, tri
  post-manche sur draws/image tardif)` + `charge-early-warn.txt`.
- Post-manche dans [950, 1200] : `charge post-manche OK : draws/image
  tardif=x ∈ [950, 1200] — manche ajustée @1000` ; extrême vs
  `CHARGE_BAND` (±10 %) ⇒ même ligne préfixée « extrême », avertissement.
- Post-manche hors domaine : `CHARGE POST-MANCHE HORS DOMAINE
  (draws/image tardif x ∉ [950, 1200]) — ajustement impossible, manche
  à invalider` + `charge-post-warn.txt`.
- Source post ≠ `frames.bin` : avertissement « ajustement impossible
  sans frames.bin », manche conservée.

Remplace le rejet précoce de `CHARGE-GUARD.md` / `CHARGE-GUARD-FIX.md`
(historique). Voir aussi `LOAD-ADJUSTED.md`, `SESSION-PROTOCOL-V2.md` §3–4.
