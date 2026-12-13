# DRAWGROUPS-VERDICT — comment on conclura sur les draws retirables image identique

Outil : `scripts/xbox-drawgroups.py` (session `drawgroups-0152`, mesure seule).
Aucun run effectué pour ce verdict ; lecture seule d'un log existant.

## Question

La session `drawgroups-0152` doit dire si des draws sont retirables **sans
changer l'image** (dégénérés, hors frustum, doublons). Réponse courte : la sonde
`drawgroups:` ne prouve directement **ni** dégénéré, **ni** hors frustum, **ni**
doublon — elle ne classe que par taille (`v1..v5`, `vcount`) et par proxy de
distance clip-space (`w` du 1er sommet : `d_lt1/d_1_10/d_10_100/d_gt100/d_unk`),
avec temps CPU par tranche (`vus*`, `dus_*`, `total_us`, fenêtre de 60
`present()`). Tout « retirable image identique » est donc **inféré**, jamais
compté. La sortie dédiée de l'outil s'appelle en conséquence « candidats au
retrait image identique », avec avertissement obligatoire.

## Ce que l'outil rapporte (et ce qui est exact vs estimé)

| Grandeur | Nature | Lecture |
|---|---|---|
| Parts par taille `v1..v5` (+ `vus*`) | **exacte** (marge sonde) | nombre, %, µs, % temps, µs/draw, gain ms/image |
| Parts par distance `d_*` (+ `dus_*`) | **exacte** tant que `d_unk ≤ 50 %` | idem |
| Petits `v1+v2` seuls | **exacte** (marge taille) | candidat n°1 : petitesse seule |
| Lointains `d_gt100` seuls | **exacte** si distance concluante | candidat n°2 : éloignement seul |
| Jonction petit∩lointain (`v1+v2 ∩ d_10_100/d_gt100`) | **estimation** (marges seules, bornes de Fréchet + indépendance) | jamais un comptage |
| `draws=` de la sonde | **piège connu** : vaut le total µs (`rsx_renderer.cpp:3361`) | le nombre de draws est toujours recalculé depuis `v1+…+v5` |

Avertissement imprimé par l'outil dès qu'on parle de candidats (markdown et
JSON, champ `candidats_retrait_image_identique.avertissement`) :

> « petit + lointain » est une **ESTIMATION, pas une preuve d'invisibilité** —
> un petit draw lointain peut rester visible ; la sonde ne prouve ni dégénéré,
> ni hors frustum, ni doublon.

## Garde-fou distance (déjà dans l'outil, vérifié)

Si `d_unk > 50 %` des draws agrégés **ou** si plus de la moitié des fenêtres
retenues dépassent 50 % `d_unk`, la dimension distance est déclarée **NON
CONCLUANTE** : ni la marge `d_gt100`, ni la jonction petit+lointain ne
concluent. La marge taille (`v1+v2`) reste lisible — c'est une marge indépendante
du proxy clip-space — mais elle ne dit rien sur l'éloignement.

## Règle de décision (à appliquer sur fenêtres stables, hors boot)

1. **≥ 10 % de draws candidats** (marge `v1+v2`, ou `d_gt100` si concluant) →
   **variante `frustumcull` proposée** : skip avant bind des seuls draws prouvés
   hors frustum par test géométrique explicite (blend / cible principale /
   prepass jamais filtrés — cf. `DRAW-COUNT-REDUCTION.md` ;
   `PS3BASE_FRUSTUMCULL=0` = retour historique). La proposition ne vaut pas
   preuve : la variante doit démontrer, sur captures A/B, une image identique
   **et** le gain projeté (ms/image imprimé par l'outil).
2. **< 10 % de draws candidats**, ou distance non concluante sans marge taille
   ≥ 10 % → **aucun levier image identique de ce côté** : ne pas poursuivre le
   retrait de draws sur ce proxy ; tout gain ultérieur relève d'un arbitrage
   visuel (LOD / fréquence réduite) ou d'une autre sonde (aire écran).
3. **Distance non concluante mais marge `v1+v2` ≥ 10 %** (cas du log réel ci-
   dessous) → lire comme « beaucoup de petits draws, éloignement inconnu » :
   frustumcull ne se justifie que par une mesure hors-frustum directe, pas par
   le proxy `w`. Ne jamais conclure « lointains » sur un `d_unk` majoritaire.

## Application au log réel (session terminée, bras B `drawgroups-0152`)

Source : copie md5-identique du log de session (53 fenêtres `drawgroups:`,
0 ligne illisible, cohérence `Σvus = Σdus = total_us` vérifiée) :

```sh
python3 scripts/xbox-drawgroups.py ps3base-B.log [--json] [--skip-windows N]
```

Résultats agrégés (53 fenêtres × 60 = 3180 images, 1 628 071 draws,
14,608 ms/image de temps de draw) :

- **Distance non concluante** : `d_unk` = **100,0 %** des draws (53/53 fenêtres
  > 50 %) ; `d_gt100` = 0 partout. Le proxy clip-space est inopérant sur ce
  build (`w ≤ 0` / non fini / VP nulles systématiques) : **aucune** conclusion
  par éloignement.
- **Marge taille exacte** : `v1+v2` = 969 643 draws (**59,6 %**), 50,3 % du temps
  CPU de draw, gain projeté **7,345 ms/image** si supprimés. Le seuil de 10 %
  est donc franchi **sur la marge taille seule** — petitesse massive, mais
  preuve d'invisibilité nulle : un draw <64 sommets peut couvrir l'écran.
- **Jonction petit+lointain** : bornes [0 ; 0], estimation 0 — artefact du
  `d_unk` total, à ignorer (non concluant, pas « zéro lointain »).

**Conclusion de ce log** : pas de levier « petit + lointain » démontrable sur
ce proxy. Si un levier image identique est cherché, il faudra une mesure
directe du hors-frustum (test géométrique) ou de l'aire écran — pas la distance
`w`. Le bras A (`frames-hist-2332`, 0 fenêtre `drawgroups:`) donne `n/a` propre,
sans traceback : l'outil tolère l'absence.

## Tests

```sh
python3 scripts/test_xbox_drawgroups.py   # 31 cas synthétiques, 0 échec
```

Profils : A petits lointains dominants (jonction bornée vérifiée), B gros
proches (`v5` dominant, candidats < seuil), C `d_unk` = 70 % (non concluant,
candidats toujours imprimés avec avertissement).
