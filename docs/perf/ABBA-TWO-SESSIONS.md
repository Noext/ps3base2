# ABBA en deux sessions (budget superviseur ≤ 10 min)

> **Obsolète (12/12, décision superviseur)** : l'ABBA se fait désormais en
> **une seule session de 16 min** (budget 960 s, réserve ≈240 s/manche,
> nav plafonnée 120 s), jamais découpée. Voir `VERDICT-PAR-IMAGE.md` et
> `xbox-fair-ab-session.sh` (ABBA une session, `WALK_SCHED_FIXE=1`).
> Le découpage ci-dessous n'est plus appliqué.

## Pourquoi

- Manche ≈ 4 min (boot + nav + 60 s de marche + restauration) ; l'A/A du
  12/12 (2 manches) a duré 8 min 09 s. Un ABBA en une session ≈ 16 min >
  budget superviseur ≤ 10 min/session : impossible.
- Bruit apparié A/A mesuré **+4,75 %** (IC95 −2,13 → +6,29,
  `AA-NOISE-2026-12-12.md`) : le seuil ±2 % est inutilisable, l'ABBA
  encadré est obligatoire, seuil de gain ≥ 5 % apparié.

## Découpage — ordre chronologique global A1 B1 B2 A2

| Session | Manches | Enchaînement |
|---|---|---|
| S1 | A1, puis B1 | prise de verrou → A1 → restauration prouvée → B1 → restauration → `free` |
| S2 | B2, puis A2 | **immédiatement après le `free`** de S1 (reprise du verrou, sans pause) : B2 → restauration → A2 |

Invariants, identiques pour les 4 manches : même `vpad`
`ly-@0.20:62`, même fenêtre de marche
`[t_ly+5,20 s ; t_ly+62,20 s]` (57 s effective), même ordre de
navigation (`NAV_SECONDS`, mêmes étapes), même sauvegarde restaurée,
même purge de cache prouvée avant chaque manche, captures t0/t30/t60.

Ne jamais inverser sessions ni manches : S2 = B2 **puis** A2 (tout autre
ordre casse l'encadrement central A…A). Étiquettes figées : A1/B1 en S1,
B2/A2 en S2.

## Calcul du verdict

`tools/xbox_ab_crosscheck.py` est en lecture seule et `--paired` ne prend
que **2 logs** : les 4 logs se traitent en 4 runs appariés
(`--match-draws 10` : paires de chunks de 5 s à draws/flip ≤ 10 % ;
référence A toujours en 1er argument, indépendamment de l'ordre
chronologique) :

```sh
python3 tools/xbox_ab_crosscheck.py --paired A1.log B1.log --match-draws 10 --bootstrap 1000 --out s1.json
python3 tools/xbox_ab_crosscheck.py --paired A2.log B2.log --match-draws 10 --bootstrap 1000 --out s2.json
# dérives (build-ids égaux => verdict_crosscheck « invalide » attendu : lire les deltas, pas le verdict)
python3 tools/xbox_ab_crosscheck.py --paired A1.log A2.log --match-draws 10
python3 tools/xbox_ab_crosscheck.py --paired B1.log B2.log --match-draws 10
```

Notations (`match_draws.fps_a/fps_b` : fps pondérés par durée sur les
paires retenues de la session) : fA1, fB1 (S1), fA2, fB2 (S2).

```
Ā = (fA1+fA2)/2 ;  B̄ = (fB1+fB2)/2 ;  Δ% = 100·(B̄−Ā)/Ā
Δ1% = 100·(fB1−fA1)/fA1 ;  Δ2% = 100·(fB2−fA2)/fA2   (cohérence : même signe exigé)
dA% = 100·(fA2−fA1)/fA1 ;  dB% = 100·(fB2−fB1)/fB1   (dérives, à croiser avec match_draws.fps_pct des runs dérive)
```

IC bootstrap : `bootstrap95.fps_weighted.ci95` de S1 et de S2
(percentile 2,5/97,5, rééchantillonnage des lignes de flips, graine fixe
de l'outil ; il porte sur le fps pondéré brut — l'outil ne bootstrape
pas l'apparié). Exiger 0 ∉ IC1 ∩ IC2, même signe que Δ.

Concaténation brute **interdite** : `analyse()` ancre la fenêtre sur le
*dernier* marqueur `ly-` du log — `cat A1.log A2.log` ne mesurerait
qu'A2 (compteurs cumulés remis à zéro par manche en prime).

⚠ `verdict_crosscheck`/`verdict_matched` de l'outil seuillent à ±2 % :
obsolète face au bruit de 4,75 %. Ne jamais conclure dessus ; appliquer
le gabarit ci-dessous.

## Pièges

- **Purge** : avant *chaque* manche, y compris B2 en tête de S2
  (shader_cache/pipeplan/spv, preuve `purge.log` relue, manche refaite
  si incomplète). Une purge sautée entre sessions = B2 sur cache chaud
  étranger.
- **Chauffe** : A2, dernière manche, est la plus chaude ; ABBA compense
  en moyenne (A aux extrémités, B au centre) sans supprimer une dérive
  monotone — d'où le garde-fou |dérive| ≤ 4 %.
- **Ordre** : écrit ci-dessus, non négociable ; les noms de dossiers
  `A1/B1/B2/A2` doivent refléter l'ordre réel d'exécution.
- **Restauration inter-sessions** : le `free` n'est émis qu'après
  restauration prouvée (md5 relu en flux, aucun `Grove.exe` restant).
  S2 ne démarre que sur cette preuve ; sinon mesure invalide.
- **Archivage** : les 4 logs ensemble, dans un même dossier
  `sessions/<date>-abba/{A1,B1,B2,A2}/` (+ `purge.log`, `nav.log`,
  `share-md5.txt`, captures). Un log manquant ⇒ pas de pooled ⇒ invalide.
- 0 paire appariée, `DEVICE LOST` ou crash ⇒ **invalide**, jamais neutre.

## Gabarit de décision

Conditions communes « gain/perte » : spreads appariés ≥ 1 paire/session,
aucun crash/`DEVICE LOST`, restauration prouvée partout.

| Verdict | Conditions (toutes requises) |
|---|---|
| **gain prouvé** | Δ ≥ +5 % apparié pooled ET 0 ∉ IC95(S1) ∩ IC95(S2), même signe que Δ, Δ1/Δ2 de même signe ET \|dA\|, \|dB\| ≤ 4 % ET draws/flip ≤ 12 % |
| **perte prouvée** | Δ ≤ −5 % apparié pooled, mêmes conditions (IC, dérives, draws/flip) |
| **neutre** | \|Δ\| < 5 % ou IC ∋ 0 (avec \|dA\|, \|dB\| ≤ 4 % et draws/flip ≤ 12 %) |
| **invalide** | \|dA\| > 4 % ou \|dB\| > 4 %, ou draws/flip > 12 %, ou 0 paire appariée, crash/`DEVICE LOST`, restauration non prouvée, log manquant, ordre inversé |
