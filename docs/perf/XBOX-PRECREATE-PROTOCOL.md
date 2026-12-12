# Xbox — session warm-cache pré-création (protocole prêt, non exécuté)

**Statut : prêt à lancer quand la console sera libre, AUCUN run fait.**
Script : `/root/Dev/ps3/xbox-proof/scripts/xbox-warmcache-ab-session.sh`
(864 l., commit local `8ee8981`). Complète `EXEC-PLAN.md` : même A, même
fenêtre, mais **chaque bras = purge → l1 amorce (non mesurée) → l2 chaud
(mesuré)**, car `precreate_at_load` ne voit que le plan/mots écrits par un
run précédent de B (purger chaque manche annule le levier).

## 1. Candidates vérifiées sur NAS le 12/12 (flux `smbclient`, md5 relu)

Partage `xbox-dev/_candidates/gta/` (JSON lus en flux) :

| build-id | taille (o) | md5 relu == JSON | contenu |
|---|---|---|---|
| `precreate-1711d` | 63 588 864 | `e1e2d7680966483fb318ad24f877b9f1` = JSON | levier seul sur `76ae9448` (`wgpu_backend.cpp`), pré-vol OK, **sans sonde** |
| `precreate-probe-2021` | 63 601 664 | `3395c7362078aae876d88ba1ad8d9538` = JSON | levier + sonde `sessionframes` (`frames.bin` + `frametimeline.csv`, `GOWA_SLOW_FRAME_MS=0`), commit `cbca494d` |

À écarter d'avance : `precreate-1711b`/`1711c` absentes du NAS (cf.
`EXEC-PLAN.md`). `1711d` est le B « prod » (sondes OFF) ; la probe est le
B « instrumenté » — **choisir l'un, ne pas mélanger les bras**.

## 2. Commande exacte (console libre, verrou `free`, autorisation)

```sh
# Pré-contrôles seuls (aucun contact console/SMB) — d'abord :
/root/Dev/ps3/xbox-proof/scripts/xbox-warmcache-ab-session.sh --dry-run \
  smb:_candidates/gta/precreate-1711d.dll warmcache-1711d

# Session réelle (ABBA : A1 B1 B2 A2, verdict sur A2-l2 vs B2-l2) :
B_MD5=e1e2d7680966483fb318ad24f877b9f1 B_SIZE=63588864 EXPECT_B_ID=precreate-1711d \
WALK_SCHED='ly-@0.20:62' \
  /root/Dev/ps3/xbox-proof/scripts/xbox-warmcache-ab-session.sh \
  --order ABBA smb:_candidates/gta/precreate-1711d.dll warmcache-1711d
```

Variante probe (histogramme sonde des deux côtés exigé, sinon repli log —
voir §4) : `B_MD5=3395c7362078aae876d88ba1ad8d9538 B_SIZE=63601664
EXPECT_B_ID=precreate-probe-2021`, source
`smb:_candidates/gta/precreate-probe-2021.dll`, tag `warmcache-probe`;
déposer au préalable la sentinelle `LocalState\sessionframes` (le script
la retire avant chaque lancement, il ne la pose pas).

Constantes figées : A=`c36ba73b` (`md5 c36ba73beeb2ce327c031a3249c4a6ff`,
69 076 418 o, build-id `unversioned`) ; même `vpad` figé partout
(`WALK_SCHED='ly-@0.20:62'`, fenêtre `ly-`+5,20 s → +62,20 s) ; budget
≤600 s/bloc, `NAV_SECONDS=240`, `MATCH_DRAWS=10`. Codes : 2=pré-contrôle,
3=restauration KO, 4=verdict invalide.

## 3. Par bloc (dans une seule prise de verrou `flock -n` fd 9)

1. **Purge prouvée** de `shader_cache/wgpu-pipeplan.bin|.tmp` et
   `wgpu-words.bin` (relecture vide exigée dans `purge.log`).
2. **Déploiement unique** de la DLL du bras (flux NAS→jeu), md5+taille
   relus en flux avant l1.
3. **l1 amorce** (non mesurée) : nav `cross@` jusqu'à `draws>1M` +
   `flips>2000`, marche 60 s, captures t0/t30/t60 — écrit plan/mots.
4. **l2 chaud, seul mesuré**, **sans purge ni redéploiement** entre l1/l2.
5. **Restauration `c36ba73b` prouvée** (md5 relu en flux) après chaque
   bloc + trap EXIT ; Grove étranger refusé, `frameprof.csv`/
   `critpath.bin` présents = manche contaminée.

## 4. Critères de verdict (l2 primaires A2 vs B2)

- **Levier exercé** : ligne `precreate: N pipelines created at load`
  avec **N ≥ 1** en B-l2 (absent/0 = invalide, exit 4).
- **0 `SLOWCREATE`** (shader **et** pipeline) **et 0 `shader dumped`**
  pendant la marche B-l2 (fenêtre `ly-`+5,20→+62,20 s) ; sinon rejeté.
- **`pipelines (created)` plat** dès le menu en B-l2
  (`walk_first == walk_last`) ; sinon rejeté.
- **Histogramme ≥50 ms en baisse** en B vs A (part % sur la fenêtre) et
  `max_frame_ms` B < A : sonde `frames.bin`/`frametimeline.csv` si
  présente des deux côtés, sinon intervalles flip du log (repli log).
- **fps apparié ≥ seuil A/A** : `xbox_ab_crosscheck.py --paired
  --match-draws 10` (apparie draws/flip) ; `fps_pct ≤ −2 %` = rejeté,
  `|Δ| ≤ seuil` = neutre — **le seuil A/A (session 0 de `EXEC-PLAN.md`,
  `fair-session-aa/aa-noise.json`) est à produire avant de trancher** ;
  à titre de garde-fou le script rejette tout `fps_pct ≤ −2 %`.
- **Restauration prouvée** : partage final `c36ba73b` (md5 relu) +
  aucun Grove restant ; sinon exit 3, ne pas relancer.
- Verdicts du script : `adopte` (hist ≥50 ↓ **et** max ↓, compteurs
  propres), `neutre` (compteurs propres, pas de gain), `rejete`,
  `invalide` (exit 4 : build-id identiques, levier non exercé, fps
  apparié indisponible).

## 5. Manques et points à confirmer AVANT le lancement

- **Sonde `frames.bin`** : présente **seulement** dans
  `precreate-probe-2021` (chaîne `sessionframes armed` vérifiée dans la
  DLL). Avec `precreate-1711d` (prod, sans sonde), l'histogramme retombe
  sur les intervalles flip du log — acceptable mais moins fin. Si on
  veut l'histogramme sonde : lancer la probe **et** déposer la sentinelle
  `sessionframes` (le script ferme la sonde avant chaque lancement, il
  ne l'arme pas). `frames_report.py` est trouvé dans
  `/root/Dev/ps3/artifacts/perf-draws-tools/` (le script y cherche).
- **Build-id « unversioned »** : A affiche `unversioned` (attendu,
  `EXPECT_A_ID` figé). Les deux B contiennent leur chaîne
  (`precreate-1711d` / `precreate-probe-2021`, vérifié en flux) — mais
  l'extracteur de pré-vol a déjà lu « unversioned » sur d'autres
  candidates (`EXEC-PLAN.md`). **Smoke-test recommandé avant A/B** :
  `scripts/xbox-boot-smoke.sh` sur B seul ; si le log affiche
  `build: id unversioned`, B = invalide d'avance (exit 4), ne pas lancer.
- **Session 0 A/A manquante** : `fair-session-aa/aa-noise.json` absent —
  le seuil de significativité du fps apparié n'est pas encore figé ;
  le verdict « adopté » du script reste provisoire tant que la session 0
  n'a pas tourné.
- **Répétition** : 1 session ABBA = 4 blocs × 2 lancements = 8 boots ;
  prévoir ~80 min de console. Archiver (`mv`) le dossier
  `warmcache-session-<tag>/` avant la suivante (le script réécrit le sien).

Interdits inchangés : aucun `http.server`, aucun fichier >50 Mo dans
`/tmp`, transferts en flux `smbclient`/`curl` uniquement. Ne lancer que
sur autorisation du superviseur.

