# Manifeste — pack de preuves session Xbox sonde critpath/ledger

Pack constitué le 2026-12-12T13:33+01:00 depuis
`/tmp/opencode/xbox-proof/probe-session-critpath-ledger/` (session du
12/12, 13:10:20–13:13:20). Aucun binaire, aucune donnée de jeu, aucune
clé/EBOOT : extraits de logs (≤200 lignes), captures réduites, résumé
JSON. `critpath.bin` (18 281 260 o) **non inclus**, résumé seul.

## DLL

| DLL | Taille (o) | MD5 (relu) |
|---|---|---|
| Sonde `probe-critpath-ledger.dll` (`/tmp/opencode/uwp-perfdraws/`) | 67 831 716 | `b03b49c68b281a64ad50c36bfe448643` |
| Référence `c36ba73b…` (`prev-ps3base_uwp.dll`, restaurée sur le partage) | 69 076 418 | `c36ba73beeb2ce327c031a3249c4a6ff` |

Sources md5 : `share-md5.txt` (sonde, avant restauration),
`prev-md5.txt` (référence) + recalcul local le 12/12 sur les deux
fichiers sources (conformes).

## Commandes de session (session.log, intégral dans `xbox-probe-session-extract.md`)

Script `/tmp/opencode/xbox-proof/probe-session.sh
/tmp/opencode/uwp-perfdraws/probe-critpath-ledger.dll critpath-ledger` :
verrou + csrf, refus si Grove actif, contrôle partage = `c36ba73b`,
sauvegarde référence, déploiement sonde (md5 relu sur le partage),
dépôt `fps_overlay=3`, `vpad.txt=ly-@0.20:62`, sentinelle `ledger`
(→ `PS3BASE_LEDGER_PROBE=1`), lancement `local.privategrove.unif` (pid
6036), navigation `cross` jusqu'au monde (draws 1 125 000, flips 2 761),
marche 62 s, captures t0/t30/t60, récupération `ps3base.log` +
`critpath.bin`, arrêt, restauration `c36ba73b` vérifiée, verrou rendu.
Fenêtre marche (log) : reload `ly-` t=86,697948 s, marche
[86,897948 ; 148,897948] s. Totaux fin : draws=2 790 000, flips=4 081 ;
0 crash/panic/fatal (grep log source).

## Restauration vérifiée

`13:13:14` et cleanup `13:13:20` : « c36ba73b restaurée: 69076418
octets md5=c36ba73bee… » (double passage idempotent, trap EXIT) ;
`13:13:08 aucun Grove.exe restant`, `processes.json` final : 0 « Grove » ;
`fin de session result=ok … restore=ok`, verrou rendu. Relecture SMB
indépendante (manifeste local d'origine) : partage = `c36ba73b…`,
69 076 418 o.

## Fichiers du pack (docs/perf/evidence/)

| Fichier | Taille (o) | Contenu / provenance |
|---|---|---|
| `xbox-probe-session-extract.md` | 3 363 | `session.log` intégral (52 lignes) |
| `xbox-probe-ps3base-extract.md` | 7 572 | 40 lignes extraites de `ps3base.log` (43 255 l., 6 182 529 o, md5 `c04ea8361ee058fced8ade7472740bcd`) : build id, critpath on, vpad ly-, ledger, bind_for detail/bind cost, counters, drawprof, drawprof2, renderer, vblank/flips, fifo, usleep, rsx flip — n° de ligne source cités |
| `xbox-probe-critpath-summary.json` | 2 994 | Résumé compteurs `critpath.bin` (CPATH3, 1,7455 GHz, 13 threads, 373 225 évén., syscall 369 129, flip 4 096, wait/job = 0 ; md5 bin `bbe2e9c5c8a89b94f6ebaf8c956f7bfa`, non embarqué) + stats fenêtre marche recalculées sur le log |
| `probe-t0.jpg` / `probe-t30.jpg` / `probe-t60.jpg` | 47 357 / 43 824 / 44 573 | `t{0,30,60}.png` sources (1920×1080 ; 1 850 513 / 1 304 744 / 1 318 091 o ; md5 `f5b26010…` / `61cae7f5…` / `2700da9b…`) réduits `convert -resize 640x -quality 80` → 640×360 < 200 Ko |

Mouvement (définition `gta-run.sh` : bas 12 % + haut-gauche 18 %×35 %
exclus, seuil |ΔRGB|>30, recalculé sur les PNG pleine résolution) :
t0→t30 **71,69 %** (1 214 121 / 1 693 632 px), t30→t60 **10,74 %**
(181 816 / 1 693 632 px) — marche confirmée, léger ralentissement fin.

## Cohérence avec les docs de synthèse (écarts signalés, non corrigés)

Vérifié contre `xbox-frame-lines.md` (réf. `c36ba73b` + base76),
`XBOX-FRAME-DECOMP.md` et `XBOX-FRAME-10LINES.md` (worktree
`perf-final`, branche `perf-draws-final`, HEAD `063498dd` au moment du
pack ; `origin/perf-draws` `be242a7f` contient la même section sonde,
ancêtre de HEAD — push fast-forward). Conformes : md5/timbres/
restauration, monde atteint, `ly-@0.20:62`, draw sonde médiane
31,31 ms (DECOMP « 31,2 ms »), mirror moy. 19,9 µs (19–22), before
7 µs constant, bind_for 5 µs/draw (uniform 2,3 + units 3,5 µs/draw en
delta fenêtre ; cumuls publiés uniform 2 / units 3), drawprof
pipeline ≈0 / bind+vert 1 µs / index 0 / tail-bind 6 µs, usleep
`0x57268` 757 éch. ×500×130 µs ≈49 s, 0 EV_WAIT/EV_JOB, frameprof.csv
vide.

Écarts relevés (sans correction dans ce pack) :

1. **Fenêtre usleep DECOMP** : « 757 appels ×500×130 µs ≈ 49 s/62 s,
   79 % ; sur 57 s : 82 % » mélange deux durées (62 s sonde vs 57 s
   fenêtre réf. 112,8–169,8). Le 757 est la fenêtre marche sonde
   [86,898 ; 148,898] ; 57 s est la fenêtre réf. — comparaison
   inter-session, pas une erreur de comptage.
2. **71,6 % / 34,73 ms/trame / 48,48 ms / 1 278 intervalles** (DECOMP,
   reprise 10LINES l.7) : issus d'un reparse RSX-thread de
   `critpath.bin` **non présent dans le pack** (`probe-report.txt`
   global donne trame 148 983 ms — bug parseur thread dit par DECOMP —
   et médiane flip globale 32,76 ms ; paliers globaux 1 vb 1521 /
   2 vb 1580 / 3 vb 823). Le reparse marche (médiane 46,52 ms ≈
   2,79 vb, cohérent vblank sonde médiane 2,83 vb/flip) n'est pas
   livré tel quel : chiffres DECOMP non reproductibles depuis les
   seuls extraits du pack, à croiser avec `critpath.bin` source.
3. **FPS sonde** : DECOMP « 20,63 fps / 48,48 ms (critpath) ; 21,4
   fps/46,7 ms (compteur flip) » ; recalcul log : segments
   `rsx: flip` moy. 21,44 fps, pondéré 20,875 fps (1 200 flips
   fenêtre), soit 47,9 ms — cohérent en ordre, définition différente
   du 46,7 ms (moyenne segments non pondérée).
4. **`xbox-frame-lines.md`** ne couvre que réf./base76 (fenêtres
   112,8–169,8 / 86,5–148,5) : aucune ligne sonde ; ses chiffres
   (draw 23,x, mirror 16–17 µs, 1 041 draws, FIFO 79,5 %, 2,3 vb/flip)
   sont ceux de la **référence**, pas de la sonde — pas de contradiction,
   mais ce pack est la seule preuve horodatée sonde ligne à ligne.
5. **10LINES l.3** « 82–86 % (logs) — 71,6 % critpath » : le 82–86 %
   est l'estimation échantillonnée réf./base76 (×500×130 µs) ; DECOMP
   la corrige elle-même pour la sonde (838 µs réels/appel →
   surestimation). Lire le 71,6 % comme la mesure fenêtre marche sonde.
6. **INDEX.md** du pack existant cite HEAD `b8d483f2` et une session
   optimisée « en cours » : périmé par rapport à `063498dd` — non
   réécrit ici (hors périmètre).

## Vérification

```sh
find docs/perf/evidence -type f -size +2M -print   # vide attendu
identify docs/perf/evidence/probe-t*.jpg          # 640x360, < 200 Ko
python3 -m json.tool docs/perf/evidence/xbox-probe-critpath-summary.json
```
