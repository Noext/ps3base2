# PROTO-PROTOCOL — verdict joué d'un prototype d'architecture

Le prochain run GTA joué est un **prototype d'architecture** (`encthread` ou
`methodfast`, cf. QUEUE-GTA-ARCH-ONLY.md). Le verdict repose sur ce que Maxime
**voit** à la manette, pas sur un pourcentage. Ce protocole fixe, à l'avance,
ce qu'on lit dans le log, les seuils, et la preuve d'image identique. Aucun run
n'est ni lancé ni armé par ce document.

## 1. Ce qu'on lit — `ps3base.log` uniquement

Le CSV `frametimeline` est **périmé** (incident INCIDENT-FRAMETIMELINE.md :
md5 identique entre runs, mtime hors fenêtre). Il est refusé par défaut ;
`scripts/xbox-log-metrics.py` le refuse sauf gardes fraîcheur + md5 distinct.
Toute métrique ci-dessous vient du log seul, via ce script :

- **`vb/flip` moyen et médian** des blocs `flips=N vblanks/flip=X`
  (sonde 5 s, `rsx.cpp`) + nombre de blocs. Le médian est la référence
  anti-outliers ; la moyenne sert de contrôle.
- **`worst` médian / p90 / max** des blocs `flip N (buffer B) worst X ms,
  >50ms A, >100ms C` (un bloc par 60 flips, valeurs **par bloc**, jamais
  sommées entre blocs comme un total).
- **Cumuls `>50 ms` / `>100 ms`** : somme des champs des blocs. Ce sont des
  **comptages d'intervalles** (>50 ms, >100 ms), pas des durées.
- **`drawprof2`** : moyennes `before mirror` / `mirror` (µs/draw, fenêtre tous
  les 1200 draws) — contrôle de coût, jamais verdict seul.
- **Compteurs du prototype** : `encthread:` / `methodprof:` / `methodfast:`
  s'ils sont présents (sinon « n/a », jamais estimé). `methodfast:` n'est pas
  encore émis par le code (`perf/method-throughput` n'émet que `methodprof:`,
  `PS3BASE_METHODFAST=0` est la seule optimisation ciblée prévue) : lire
  `methodprof:` + l'état du kill-switch, et noter `methodfast: n/a` tant que
  l'émission n'existe pas.

**Gels** (ce que Maxime ressent) : un **gel** = une ligne de bloc dont
`worst > 500 ms`. Le nombre de gels et le **cumul de gel** = somme des `worst`
de ces lignes (durées réelles, en ms). À défaut de ligne `worst` exploitable,
`pic500=` de la ligne `fps_overlay` (absente des 3 runs joués : 0 ligne).

## 2. Base — les trois runs joués (13/12, logs `logs/baseline-joue/`)

Recomposé depuis les logs seuls (`xbox-log-metrics.py` + comptage des gels) ;
conforme à BASELINE-JOUE.md, précisé sur les gels :

| Run joué | vb/flip moy / méd (25 blocs) | worst méd / p90 / max (ms) | >50 / >100 ms (cumul) | gels >500 ms : n, cumul | drawprof2 before / mirror (µs) |
|---|---|---|---|---|---|
| mirror-vb2-0902 | 2,74 / 2,59 | 41,1 / 710 / 2 556 | 174 / 44 | **10**, 12 274 ms | 11,0 / 57,1 |
| mirrorwin-0816 | 2,85 / 2,33 | 53,9 / 547 / 2 544 | 195 / 46 | **7**, 9 328 ms | 10,1 / 47,2 |
| mirrorpipepre-0822 | 3,00 / 2,54 | 58,3 / 598 / 2 636 | 219 / 50 | **8**, 9 825 ms | 9,8 / 47,0 |

Lecture : ≈21 fps (1000 / (vb/flip-médian × 16,67 ms) ≈ 21–24 ; moyenne
≈20–22), **≥8 gels >500 ms** (7–10 selon le run), **cumul de gel ≈10 s**
(9,3–12,3 s), pire gel ≈2,5 s (2 544–2 636 ms). Les trois runs sont
**indiscernables** : aucun micro-levier n'a bougé quoi que ce soit de
perceptible. C'est cette base-là qui juge le prototype.

## 3. Seuils de décision (pré-enregistrés, aucun ajustement après coup)

Comparaison : prototype joué vs la **médiane des trois runs joués**
(8 gels, cumul ≈9 825 ms, vb/flip médian-poolé ≈2,54 → ≈23,6 fps ; on retient
« ≈21 fps » comme ordre de grandeur de la base).

- **Succès** — l'un des deux, **et** Maxime ne voit aucune différence d'image
  (§5) :
  - **au moins 2 gels en moins et ≥1 s de gel cumulé en moins**
    (n ≤ 6 **et** cumul ≤ 8 825 ms), **ou**
  - **fps moyen ≥ +3** vs la base (≈21 → **≥24 fps**), lu sur le `vb/flip`
    moyen des blocs (contrôle : le médian ne doit pas dégrader).
  Le ressenti de Maxime tranche en cas de désaccord avec les chiffres :
  s'il ne voit rien changer, ce n'est pas un succès, même si un seuil est
  formellement touché.
- **Échec** — pas de différence perceptible : gels, cumul, fps et ressenti
  dans le bruit de la base (même ordre : 7–10 gels, ≈10 s, ≈21 fps), ou
  ressenti « pareil » de Maxime sans seuil atteint. Un échec se conclut
  « aucun effet perceptible », jamais « effet faible mais réel ».
- **Invalide** — run **non joué** (écran de réglages, aucun trajet ; cf.
  RUNS-NON-PILOTES.md : seuls les compteurs de mécanisme y valent), ou
  **`DEVICE_LOST`** présent dans le log, ou manche sans blocs
  `flips=`/`worst` exploitables. Un run invalide ne conclut rien, ni dans un
  sens ni dans l'autre ; il est refait, pas interprété.

## 4. Consigne pour Maxime

**Faire** (le même trajet que les trois runs de base) :

1. Même départ, même spawn, même première minute à pied.
2. Avancer à pied sur le même itinéraire, puis monter en voiture et conduire
   le même trajet, même durée (~2 min de jeu utile, 25 blocs `vb/flip` visés).
3. Ne pas chercher à « tester » le prototype : jouer comme d'habitude.

**Regarder** — les à-coups, pas le compteur fps :

- Compter mentalement les **gels** (image figée > ~0,5 s) : combien, et
  « ça a duré longtemps ? » (~1 s, ~2 s). C'est le critère principal.
- Noter les **saccades** en conduite (accélérations, virages) : plus fluide,
  pareil, ou pire ?
- Signaler **toute différence d'image** (objets manquants, textures, scintillement)
  — un prototype d'architecture ne doit rien changer à l'image.
- Le chiffre fps à l'écran ne sert à rien pour le verdict : seul le ressenti
  « moins de gels / plus fluide » compte, confirmé ou non par le log après coup.

## 5. Prouver l'image identique (prototype d'architecture)

Un prototype d'architecture doit produire la **même image**, au pixel près.
Preuve exigée avant tout verdict de succès :

- **Même DLL**, kill-switch ON/OFF : `PS3BASE_ENCODE_THREAD=0` (encthread) ou
  bascule `PS3BASE_METHODFAST` (methodfast) sur **le même binaire** — jamais
  deux DLL différentes. La manche OFF est le témoin de la même session.
- **Captures comparées** : même seed, même trajet, captures appariées par
  index, **égalité stricte bit à bit** (octets égaux, ou pixels décodés égaux
  si l'encodage diffère ; un pixel différent suffit à déclarer divergent —
  cf. PIXEL-PROOF.md, pas de PSNR).
  - **≥200 paires** si la cadence de capture le permet (ex. RenderDoc
    `PS3BASE_RDCAPTURE`, un déclencheur unique par flip) : verdict
    « image identique » seulement à ≥200 paires zéro écart.
  - Sinon (cadence insuffisante) : **captures t0 / t30 / t60** (départ,
    mi-parcours, fin de trajet) **+ absence de différence visible** déclarée
    par Maxime en jouant. Verdict alors limité : « aucune différence visible
    sur t0/t30/t60 », **pas** « image identique prouvée » — et le succès du §3
    reste conditionné à cette absence de différence visible.
- `<200 paires` sans t0/t30/t60 couverts = **preuve insuffisante** : on ne
  conclut ni « identique » ni « divergent », on refait la capture.

## Références

- `docs/perf/BASELINE-JOUE.md` — table des 3 runs joués (vb/flip, worst, >50/>100, drawprof2).
- `docs/perf/INCIDENT-FRAMETIMELINE.md` — CSV périmé, log seul fait foi.
- `docs/perf/QUEUE-GTA-ARCH-ONLY.md` — file GTA : prototypes d'architecture uniquement.
- `docs/perf/RUNS-NON-PILOTES.md` — un run non joué ne mesure pas la conduite.
- `docs/perf/PIXEL-PROOF.md` — égalité stricte, ≥200 paires, pas de PSNR.
- `scripts/xbox-log-metrics.py` — extraction log-seul (vb/flip, worst, cumuls, drawprof2, `encthread:`/`methodprof:`).
