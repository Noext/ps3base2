# FRUSTUMCULL-SESSION — séquence deux sessions `frustumcull-0515` (aucun run ici)

Préparation uniquement : aucun run, aucune console dans ce document.
Artefact : `_candidates/gta/frustumcull-0515.dll` (63 596 032 o, md5
`2f2982911176caf9d75465edd9cd7da7`, relu en flux, taille/md5 conformes
à `frustumcull-0515.json`). **OFF par défaut** : sans
`PS3BASE_FRUSTUMCULL=1`, chemin historique octet pour octet, aucun
compteur. Conditions du superviseur : microcode VP reconnu
(`vp.pos_slot`/`pos_matrix`, DP4/MOV par lane, jamais « slot 0 »),
gardes d'état (`skipped_state`/`vp_nonaffine`, jamais cullé), preuve
200 images, OFF par défaut. Voir `VARIANT-FRUSTUMCULL.md`.

## 1. Pré-contrôles binaires (flux, avant toute session)

Relecture en flux de la DLL déposée (aucune copie locale >50 Mo) :
`frustumcull:` ×1 avec format complet
`frustumcull: tested=%llu skipped=%llu skipped_state=%llu vp_nonaffine=%llu us=%llu planes=x+:%llu x-:%llu y+:%llu y-:%llu z+:%llu z-:%llu` ;
`PS3BASE_FRUSTUMCULL` ×1 ; `sessionframes` ×3 ;
`GOWA_FRAMES_HIST` ×3 ; `sessionframes armed` ×2 ;
`frustumcull-0515` ×1. Sonde armable :
`xbox-hist-verify.py --counters frustumcull:,PS3BASE_FRUSTUMCULL`
→ `ARMABLE` attendu.

**Point de vigilance `env.txt` (vérifié en flux et en source)** : la
DLL ne contient **aucune** chaîne `env.txt` (0 occurrence ASCII et
UTF-16LE) et `runtime/src/platform/uwp_entry.cpp:517` énonce
« runtime never reads env.txt ». Le runtime arme la sonde par la
sentinelle seule (`LocalState\sessionframes` → `GOWA_FRAMES_HIST=1`
en interne) ; aucun lecteur `env.txt` n'existe pour
`PS3BASE_FRUSTUMCULL` dans ce build. La procédure §2 pousse donc la
variable exactement comme prescrit (`env.txt` relu avant lancement),
**mais** la manche ON n'est valide que si le garde-fou log §3
confirme `tested>0` : si la variable n'atteint pas le processus,
le log reste muet et la manche est **invalide** (ON supposé, OFF
réel) — ne pas conclure. C'est ce contrôle qui rend le protocole
falsifiable malgré l'absence de lecteur `env.txt`.

## 2. Séquence en deux sessions (même DLL, même seed, même trajet)

Même build `frustumcull-0515`, même seed, même trajet piloté
(départ, entrées, durée identiques), deux sessions distinctes.
Chaque manche dépose et relit **avant lancement** : sentinelle
`LocalState\sessionframes`, `GOWA_FRAMES_HIST=1`, puis — manche ON
uniquement — `PS3BASE_FRUSTUMCULL=1` dans `env.txt` (même mécanisme
de dépôt `env.txt` que la sonde frames-hist : fichier déposé en
LocalState, relu par le script de session avant lancement). Captures
via le mécanisme de dump du runtime (`PS3BASE_DUMP_FRAMES`/
`PS3BASE_FRAME_DIR`), ≥200 images marquées par série, appariées par
nom avec `--pairs`.

- **(a) OFF (référence)** : `PS3BASE_FRUSTUMCULL` absent (ou `=0`) —
  aucun compteur `frustumcull:` émis. Captures de référence au même
  endroit ; `frames.bin` GFRM1 + `frametimeline-summary.txt`
  (distribution `% ≥3 vb`/`% ≥4 vb` de référence).
- **(b) ON** : `PS3BASE_FRUSTUMCULL=1` poussé par `env.txt` pour
  cette manche seulement (retiré/réinitialisé avant toute autre
  manche). Captures au **même endroit**, même trajet ; compteurs
  `frustumcull:` attendus dans `ps3base.log`.

Ordre recommandé : OFF d'abord (référence intacte), puis ON ;
restauration `c36ba73b` après chaque manche prouvée par md5 en flux
(rupture ⇒ arrêt, exit 3 du script de session). `--dry-run` d'abord
(pré-contrôles seuls), puis lancement superviseur. Budget indicatif :
2 manches, format BA historique 480 s (`VARIANT-FRUSTUMCULL.md`).

## 3. Vérification que la variable est active (garde-fou log)

Dans `ps3base.log` de la manche ON, par fenêtre de 60 presents :

```
frustumcull: tested=N skipped=N skipped_state=N vp_nonaffine=N us=N planes=x+:.. x-:.. y+:.. y-:.. z+:.. z-:..
```

- `tested>0` (non nul, lignes répétées) ⇒ `PS3BASE_FRUSTUMCULL=1`
  réellement actif. C'est la **preuve d'activation** de la manche ON.
- Aucune ligne, ou `tested=0` partout ⇒ variable non reçue (cf. §1 :
  ce build ne lit pas `env.txt`) ⇒ manche ON **invalide**, recommencer
  par le canal d'environnement réel de la console ; ne comparer
  aucune image.
- Manche OFF : aucune ligne `frustumcull:` — toute ligne en OFF
  invalide la référence (variable résiduelle).

## 4. Critères de la session

1. **`skipped>0`** : le filtre agit réellement (des draws hors
   frustum existent et sont rejetés). `skipped=0` avec `tested>0`
   ⇒ cull inopérant sur ce trajet (invalideur de gain, pas échec de
   preuve).
2. **`skipped_state` et `vp_nonaffine` rapportés** (valeurs, pas
   seulement présents) : dominants ⇒ gardes d'état / VP non affine
   absorbent l'essentiel — levier bloqué avant tout gain, à lever
   dans un build ultérieur.
3. **`us` faible** : `us/tested` = coût du test par draw testé ;
   doit rester très inférieur au coût moyen d'un draw évité
   (`Δ draw ms` cohérent avec `skipped × coût moyen`).
4. **`preuve OK` sur 200 paires** :
   `xbox-pixel-proof.py --pairs DIR_ON DIR_OFF` — égalité stricte
   bit à bit (octets égaux, ou pixels décodés égaux si l'encodage
   diffère), zéro tolérance, jamais PSNR. Verdicts : `preuve OK`
   (exit 0), `divergent` (exit 1, un pixel différent suffit),
   `preuve insuffisante` (exit 2, <200 paires/manquante/
   indécodable — ne rien conclure). ≥200 paires exigées.
5. **`% ≥3 vb` / `% ≥4 vb` ajustés avant/après** (`frames.bin`,
   ajustement chargé comparé, `LOAD-ADJUSTED`) + Δ draw ms par
   image : baisse attendue cohérente avec `skipped`.

Invalidateurs : `sessionframes armed` absent, `frames.bin` absent
ou `hist_source=log-averaged`, fenêtre effective divergente >10 %,
build-id mismatch, `frustumcull:` absent/`tested=0` en ON (cf. §3),
`DEVICE LOST`/crash.

## 5. Règle d'activation

**Sans `preuve OK` sur 200 paires, aucun passage en défaut.** Image
identique par construction (tous les sommets indexés du même côté
d'un plan, `w>0`) ne suffit pas : seul `preuve OK` autorise à passer
le cull par défaut à ON dans un build ultérieur. Tant qu'il n'existe
pas, `PS3BASE_FRUSTUMCULL` reste OFF par défaut et la DLL ne cull
que sur demande explicite `=1`. Kill-switch : `PS3BASE_FRUSTUMCULL=0`
(historique octet pour octet).
