# FINISHGATE-LIVE-SESSION — `finishgate-live-0040`, bascule en vol ABAB caméra fixe (préparation, aucun run)

`finishgate-live-0040` (md5 `bf4298216749cd69ff129b7187c8892f`, 63 594 496 o)
est la seule candidate à bascule en vol dont le paquet NAS est scellé et
vérifié en flux (§1). `xbox-live-phases.py` sait produire le verdict par
phase (§3). Cette page prépare **une** session : commande exacte (§2),
preuve attendue par phase (§3), invalidations (§4), limite caméra fixe
(§5), garde-fous (§6). Aucun run, aucune console, aucun verrou pour la
préparer (dry-run §2 uniquement).

## 1. Paquet relu en flux (NAS, aucune copie locale)

Relu le 2026-12-13 en flux SMB (`get … /dev/stdout`, jamais en fichier
durable >50 Mo sur noext) :

| artefact | md5 (flux) | taille | source |
|---|---|---|---|
| `_candidates/gta/finishgate-live-0040.dll` | `bf4298216749cd69ff129b7187c8892f` ✔ | 63 594 496 o ✔ | JSON `finishgate-live-0040.json` + relecture flux conforme |
| `_candidates/gta/finishgate-live-0040.json` | — | 5 464 o | préflight gta **OK** (12 DLL, K77, wgpu 51, delta PE 0) |
| restauration `c36ba73b` (locale) | `c36ba73beeb2ce327c031a3249c4a6ff` | 69 076 418 o | figés du script ; relus par le dry-run |

JSON : `build_id=finishgate-live-0040`, branche `perf/finishgate-live`
(commit `98c823a1` sur `097624bb` sur `d5182f37` = `perf/finishgate-fix`
+ histogramme portable), sentinelle `finishgate_off`, `aucun_run: true`.

Chaînes binaires (comptées en flux, ASCII/UTF-16LE) :

- `finishgate_off` ×1 ✔ — sentinelle `LocalState\finishgate_off`
  (présence = off = cycle de chunk historique ; absence = on = Finish
  de chunk gaté), relue toutes les 60 frames dans `present_frame()`
  (`finishgate_live_tick`, frontière de trame, jamais en milieu de chunk) ;
- `finishgate live:` ×2 ✔ — format réel :
  `finishgate live: mode=%s frame=%llu waits=%llu chunk=%llu frame_finish=%llu`
  (+ ligne boot `finishgate live: boot mode=%s …`) ;
- `sessionframes` ×3 ASCII + ×1 UTF-16LE ✔ et `GOWA_FRAMES_HIST` ×3 + ×1 ✔
  — sonde histogramme par image armable des deux côtés
  (`--probe frames-hist`, §2) ; `PS3BASE_LOCAL_STATE` présent (chemin
  LocalState publié par `uwp_entry`, requis pour lire la sentinelle).

**Écart à connaître avant le run — `waits50`/`wait_ms_max` absents de
0040.** Les chaînes `finishgate-mech:`, `waits50`, `wait_ms_max` sont à
**0 hit** dans `finishgate-live-0040.dll` : la sonde buckets
`fa38f721` (`perf/spikestack1`, lignes `finishgate-mech: waits5=…
waits50=… wait_ms_avg=… wait_ms_max=…`) n'est **pas** dans ce paquet
(0040 = `perf/finishgate-live` `9e7704d0`, qui expose seulement les
cumuls `waits/chunk/frame_finish` sur les bascules + l'histogramme
`frames.bin`). Conséquence : les compteurs de mécanisme par phase de
cette session sont les **buckets d'attente `framebudget wait_ms` si
présents, sinon la distribution des gaps `frames.bin`/`rsx: flip`**
(≥5/10/20/50 ms, `xbox-live-phases.py`) — pas les lignes
`finishgate-mech:`. Si l'on exige `waits50`/`wait_ms_max` littéraux,
resceller un paquet combiné live+mech (nouveau build-id) avant le run ;
ne pas attendre ces lignes de 0040.

## 2. Commande exacte (une session, budget 900 s)

```bash
cd /root/Dev/ps3/moteur/ps3base2
LIVE_MD5=bf4298216749cd69ff129b7187c8892f \
LIVE_SIZE=63594496 \
BUDGET=900 \
scripts/xbox-live-ab-session.sh --probe frames-hist \
  --phases off:60,on:60,off:60,on:60 \
  smb:_candidates/gta/finishgate-live-0040.dll finishgate-live-0040
```

- `--phases off:60,on:60,off:60,on:60` (ABAB) : alternance stricte,
  sentinelle `finishgate_off` déposée avant lancement (off dès le boot),
  retirée/déposée en vol à chaque bascule ; latence DLL ≤60 frames (≈2 s
  à 30 fps) ; chaque bascule prouvée par `finishgate live: mode=…` ;
- `--probe frames-hist` : sentinelle `LocalState\sessionframes` +
  `env.txt GOWA_FRAMES_HIST=1` déposés/relus avant lancement ;
  `frametimeline.csv`/`frames.bin`/`frametimeline-summary.txt` récupérés
  depuis `LocalState\session` ; preuve exigée `sessionframes armed`
  dans `LocalState\session\ps3base.log`, sinon INVALIDE (code 4) —
  histogramme `log-averaged` interdit comme preuve ;
- caméra fixe : `vpad.txt` vide déposé et relu après la nav
  (`draws>1M` + `flips>2000`), aucune entrée ensuite ; captures
  `t0`/`t-phase-N-<mode>` aux frontières ;
- `BUDGET=900` obligatoire : `NAV(180) + phases(240) + réserve(180) =
  600 ≤ BUDGET` exigerait 600, mais le plafond utile retenu est 900
  (plafond dur du script) pour absorber déploiement/récupération ;
  avec le défaut `BUDGET=600` la somme tombe juste (`180+240+180=600`)
  et tout dépassement de nav fait refuser (exit 2) — prendre 900.

**Durée estimée : ≤900 s (15 min), dans le plafond ≤16 min.** Décompte :
déploiement NAS→jeu en flux + relecture md5 (~1–2 min), nav ≤180 s,
phases 4×60 s = 240 s, arrêt + récupération + restauration prouvée
(~1–3 min) ⇒ total typique ≈ 8–12 min, pire cas borné par `BUDGET=900`.

**Dry-run correspondant (sans contact) — preuve d'acceptation** :
même commande + `--dry-run` ajouté, exit 0, aucun contact console/SMB,
aucun verrou pris :

```text
DRY-RUN live A/B ABA (un démarrage) — aucun contact console/SMB, aucun verrou pris
  DLL : smb:_candidates/gta/finishgate-live-0040.dll (copie NAS->jeu en flux) md5 attendu=bf4298216749cd69ff129b7187c8892f size=63594496
  (chaînes sentinelle + live: non vérifiables localement pour une source smb — preuve exigée au log : lignes live: mode=)
  référence A : /root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll md5=c36ba73beeb2ce327c031a3249c4a6ff size=69076418 (restaurée et prouvée en fin de session)
  portail=https://192.168.100.6:11443 paquet=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe partage=//192.168.100.100/xbox-dev/gta-unif budget=900s nav=180s phases=off:60,on:60,off:60,on:60
  sentinelle : LocalState\finishgate_off (source: déduit de la source ; présence=off, absence=on ; créée dans LocalState par le portail, relue après chaque dépôt/retrait ; relecture DLL toutes les 60 frames ≈2 s)
  caméra fixe : vpad.txt vide déposé et relu après la nav, aucune entrée ensuite (captures t0/t-phase-*)
  validation post-session : séquence live == phases + ancre + ≥300 images/phase + 0 DEVICE LOST — sinon code 4
  SONDE frames-hist (--probe frames-hist) : sentinelle LocalState\sessionframes (vide) + env.txt GOWA_FRAMES_HIST=1 déposés et relus AVANT lancement ; preuve exigée en fin de session dans LocalState\session\ps3base.log : 'sessionframes armed' (sinon INVALIDE) ; récupérés : frametimeline.csv, frames.bin, frametimeline-summary.txt, ps3base-session.log ; histogramme log-averaged INTERDIT comme preuve ⇒ INVALIDE (code 4)
  sortie : /root/Dev/ps3/xbox-proof/live-session-finishgate-live-0040/  (rejouable hors console : --validate-only /root/Dev/ps3/xbox-proof/live-session-finishgate-live-0040)
EXIT=0
```

Avertissement de tour au dry-run (13/12 01:32) : `tour dry-run
owner=gta dernier_detenteur=lego verdict=OK (tour échu)` — non bloquant
en dry-run ; au run réel la prise exige la ligne `free` (§6).

## 3. Ce que chaque phase doit prouver + verdict 3 lignes

Attribution image→phase par les lignes `finishgate live: mode=`
(fenêtre utile `[t_i+5, t_{i+1}-5)`, phase 1 ancrée au dépôt fixe ;
patron `live_extract` / `xbox-live-phases.py`). Par phase, lire :

- **bascule visible** : `finishgate live: mode=off|on frame=N waits=…
  chunk=… frame_finish=…` au temps nominal (±2 s de l'amorçage +
  durées cumulées) — preuve que le régime a réellement changé en vol,
  cumuls à l'appui ; séquence complète attendue
  `off → on → off → on` (+ amorçage boot `mode=off` toléré/retiré
  seulement si le compte colle aux 4 phases) ;
- **images** : `frames.bin` GFRM1 par image si la sonde est armée,
  sinon intervalles `rsx: flip` (blocs) ; ≥300 images par phase exigées ;
- **attentes** : buckets ≥5/10/20/50 ms (n et % des images de la phase)
  depuis `framebudget wait_ms=` si présent, sinon distribution des gaps ;
  en mécanisme finishgate, on-regime doit montrer **buckets ≥20/≥50 ↓**
  et `wait_ms` moyen/max ↓ vs off voisin (cumuls `waits=` de la ligne
  live en appui : incrément par phase, jamais le cumul brut) ;
- **queue** : p50/p95/p99/p99.9/max par phase (p99 sans `frames.bin` =
  `n/a`, jamais estimé).

Phases : `1-off` (sentinelle présente dès le boot, chauffe possible),
`2-on` (retrait), `3-off` (redépôt), `4-on` (retrait). Appariées
adjacentes `1/2`, `2/3`, `3/4` ; moyennes on/off sur phases valides.

Verdict superviseur — exactement 3 lignes (`xbox-live-phases.py
SESSION --phases off:60,on:60,off:60,on:60`, sortie par défaut) :

```text
spikes/min on vs off : on <X>/min vs off <Y>/min — Δ <d>/min (<r>%) [IC95 Δ/min <a>..<b>]
p99 on vs off : on <X> ms vs off <Y> ms — Δ <d> ms (<r>%) [IC95 Δms <a>..<b>]
conclusion : gain|perte|neutre|mitigé|indéterminée|partielle — …
```

Seuil : Δspikes/min ≤ −20 % → gain ; ≥ +20 % → perte ; sinon neutre ;
p99 contradictoire → mitigé ; bras sans donnée → indéterminée ; phase
exclue → partielle (motif listé). Rejouable hors console :
`scripts/xbox-live-ab-session.sh --validate-only <OUT>` (validation
script) puis `python3 scripts/xbox-live-phases.py <OUT>`.

## 4. Ce qui invalide (session à refaire, code 4 sauf mention contraire)

- **bascule non visible** : séquence `live: mode=` ≠
  `off,on,off,on` attendue, ou bascule hors ±2 s du début nominal, ou
  mode ≠ attendu → phase exclue (verdict partiel) ; séquence entière
  absente → session invalide. Cause probable : sentinelle non relue
  (`PS3BASE_LOCAL_STATE` absent) ou mauvaise DLL déployée ;
- **<300 images par phase** (`flips_delta < 300`) : phase invalide —
  régime trop court ou fps effondré ; ne pas conclure sur la phase ;
- **dérive `off1`/`off2` >2 %** (moyenne ms/image) : `phase-1-off`
  rejetée comme chauffe (premier off), comparaison on/off excluant
  cette phase ; si les deux off valides divergent encore, verdict
  dégradé — ne pas moyenner à l'aveugle ;
- **`DEVICE LOST`** dans `ps3base.log` : session invalide, restauration
  `c36ba73b` exigée avant tout relancement ;
- sonde non armée (`sessionframes armed` absent ou `frames.bin` vide) :
  avec `--probe`, INVALIDE — pas de p99 par image, pas de preuve ;
- ancre `fixe-anchor.txt` absente, captures frontières manquantes,
  build-id ≠ `finishgate-live-0040` : invalide.

## 5. Limite — caméra fixe : cette session prouve le mécanisme, pas le gain en marche

Caméra fixe (`vpad.txt` vide, monde stable) : le streaming et les
pipelines disparaissent — spikes menu stable **0–15/min contre ×19 en
marche** (`LIVE-POWER` §3 : proxy menu, part >100 ms 28 % vs 3 % ;
draws/image ~1000 inchangés, cycles Finish/chunk préservés, streaming
supprimé). Donc :

- cette session **prouve le mécanisme de l'attente** en régime pur :
  bascule visible en vol + buckets d'attente ≥20/≥50 ms et `wait_ms`
  en baisse en `on` vs `off` voisin, dans le même démarrage (zéro
  bruit inter-boot 35–69 %) ;
- elle **ne prouve pas le gain en marche** (−29 % `spikes/min` prédit
  en marche : 16–40 paires de 60 s requises, `LIVE-POWER` §2) ni
  l'absence de régression streaming/pipelines, invisibles caméra fixe.

Compléter par : (a) répétition ABAB caméra fixe si le mécanisme est
positif mais faible (1 session ne tranche pas <20 %) ; (b) session en
marche (`vpad` piloté, fenêtre `ly-`) avec le même verdict par phase
une fois le mécanisme établi ; (c) verdict final de pile sur
`spikes/min` + p99.9/max en fenêtres longues (route déterministe,
`MECHANISM-PROTOCOL` §3) — jamais sur cette seule session fixe.

## 6. Garde-fous (le script les impose — ne pas les contourner)

- **verrou append-only** : `/root/Dev/ps3/console.lock` pris en
  `flock -n` fd9 par le script ; journal en `>>` — jamais de réécriture
  (intégrité vérifiée par snapshot taille+md5, alerte durable sinon) ;
- **tour + ligne `free`** : garde `xbox-turn-guard.sh` avant verrou ;
  la console doit être rendue — dernière ligne du journal en
  `free … (gta …)` avant prise (alternance lego/gta/forge) ;
- **porte d'entrée + restauration `c36ba73b`** : md5 du partage relu en
  flux exigé avant lancement ; référence locale
  `dll-gta-ref-c36ba73b.dll` (`c36ba73beeb2ce327c031a3249c4a6ff`,
  69 076 418 o) restaurée après la session + trap EXIT, prouvée par
  relecture md5 en flux ; exit 3 = restauration **non prouvée** ⇒ stop,
  restauration manuelle (en-tête du script), ne pas relancer ;
- **≤16 min** : `BUDGET=900` (15 min) ci-dessus, plafond dur 900 s —
  une session, un démarrage, un verrou ;
- flux seuls : déploiement NAS→jeu en flux, md5 relu en flux avant/
  après, rien >50 Mo sur noext, aucun `http.server` ; la DLL ne transite
  jamais par `/tmp`.

Préparation seule : aucun run, aucune console contactée, aucun verrou
pris (dry-run §2 uniquement).
