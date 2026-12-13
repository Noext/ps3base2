# DRAWBATCH-SESSION — session `drawbatch-0329` (préparation, aucun run)

Paquet relu en flux **13/12 (cette préparation)** : `smb:_candidates/gta/drawbatch-0329.dll`
md5 `352d46967cc4a4e7f22adf782fd23430`, **63 601 152 o** — conforme au JSON NAS
(`drawbatch-0329.json` relu en flux SMB : md5/taille/commit `90f06687`/build-id
`drawbatch-0329`) et au bac `gta-drawbatch-0329` (`sbx_ulapgqss3q`, md5/taille du
binaire revérifiés après transfert `sandbox_repo_serve` download, aucune copie
locale >50 Mo sur noext). Chaînes binaires (ASCII/UTF16LE, comptage local sur la
copie flux) : `drawbatch:` 1/0, `sessionframes` 3/1, `GOWA_FRAMES_HIST` 3/1,
`PS3BASE_DRAW_BATCH` 1/0, `PS3BASE_WGPU_BG_CACHE` 3/1, build-id `drawbatch-0329` 1/0
(discordance de comptage avec `strings.log` du bac : 5/5, 2/2, 3/3 annoncés là-bas —
le pré-contrôle `--probe` ne lira pas la sonde sur une source `smb:` (avertissement
journalisé), preuve exigée par manche : `sessionframes armed`). Bras A :
`frames-hist-2332 md5 fbb1c43f067fded4ce823aa051a0584a`, 63 591 936 o (relu en flux SMB,
conforme A_MD5/A_SIZE ci-dessous).

## Point critique — `PS3BASE_WGPU_BG_CACHE=1` côté manche B (ne rien pousser)

La fusion exige le cache BG actif : `bg_cache_enabled()` (`wgpu_backend.cpp:152`,
`getenv(...) != nullptr`, statique à la première lecture) et refus intake
`BG cache off: per-draw groups cannot share dyn offsets` (`wgpu_backend.cpp:5154`),
compteurs `other` ; hors cache, `bind_for` crée un groupe neuf par draw aux offsets
du draw, la fusion réémettrait ceux du premier → refus systématique, `merged=0`.

**Mécanisme réel corrigé (vérifié dans le code livré, base `76ae9448`)** : aucune
poussée `env.txt`/`env-push` n'existe ni n'est nécessaire pour cette variable —
le runtime **ne lit jamais `env.txt`** (`frametimeline.h:12`, `uwp_entry.cpp:517`),
et `PS3BASE_WGPU_BG_CACHE=1` est posé **par le build lui-même** dans
`ps3base_uwp_main` (`uwp_entry.cpp:407-408`, `SetEnvironmentVariableW` +
`_putenv_s`, avant `ps3base_main`) et dans `ps3base_uwp_gpu_preinit` (`:211-212`) —
inchangé depuis la base (diff `76ae9448..HEAD` sur `uwp_entry.cpp` : aucun hit
`BG_CACHE`). Le script de session ne dépose que `env.txt = GOWA_FRAMES_HIST=1`
(sentinelle seule effective pour ce build, journalisée « armement par sentinelle
seule ») ; **rien à ajouter côté B**, et poser la variable sur l'hôte (noext) ne
ferait rien : elle n'est lue que dans le processus Xbox, où elle est déjà à `1`.
`PS3BASE_DRAW_BATCH` reste **unset** (= actif, `db_env_on()` :
`wgpu_backend.cpp:4918`, seul `=0` désactive vers le chemin historique exact).

**Vérification en log (manche B, après coup)** : aucun refus
`drawbatch refused (other): BG cache off …` / `batch emitted without BG cache`
dans `ps3base.log` ; lignes `drawbatch: merged=N …` présentes avec `merged>0`
(fenêtre 5000 draws), et progression des hits cache dans
`bind_for detail: … bg hits … miss …` (une manche sans cache `merged=0` +
`other` massif ⇒ session mensongère, à refaire — le levier est alors disculpé
sans effet image).

## Commande de session exacte (A = `frames-hist-2332`, B = `drawbatch-0329`)

Fenêtre par défaut du script : `WALK_SCHED='ly-@0.20:25'` (fenêtre 20 s
`[t_inj+5,20 ; t_inj+25,20]`), garde-charge `CHARGE_BAND=999` (BAS, ±15 % garde /
±10 % post-manche). Lancement **détaché** (`setsid nohup`, survit au daemon du
shell, `xbox-session-detached.sh`) — toute session >10 min part ainsi.

```sh
cd /root/Dev/ps3/xbox-proof && \
A_SRC='smb:_candidates/gta/frames-hist-2332.dll' \
A_MD5=fbb1c43f067fded4ce823aa051a0584a A_SIZE=63591936 EXPECT_A_ID=frames-hist-2332 \
B_MD5=352d46967cc4a4e7f22adf782fd23430 B_SIZE=63601152 EXPECT_B_ID=drawbatch-0329 \
BUDGET=480 WALK_SCHED='ly-@0.20:25' CHARGE_BAND=999 \
./scripts/xbox-session-detached.sh --owner gta --tag drawbatch-0329 \
  ./scripts/xbox-fair-ab-session.sh --probe frames-hist --order BA \
  'smb:_candidates/gta/drawbatch-0329.dll' drawbatch-0329
```

Variante ABBA (4 manches A1 B1 B2 A2, une session, encadre la dérive) : même
commande avec `--order ABBA BUDGET=960` (défaut ABBA du script). Dry-run
**exécuté dans cette préparation** (même corps + `--dry-run`, devant le lanceur
détaché) : **exit 0**, aucun contact console/SMB, aucun verrou pris ; plan :
BA 480 s, A/B conformes aux md5 ci-dessus, marche `ly-@0.20:25`, sonde
`frames-hist` (sentinelle `sessionframes` + `env.txt GOWA_FRAMES_HIST=1`
déposés/relus avant lancement, preuve `sessionframes armed` exigée par manche),
restore toujours `c36ba73b` (`c36ba73beeb2…`/69 076 418 o) prouvée en flux après
chaque manche + trap (exit 3 = restauration non prouvée ⇒ arrêt, ne pas relancer).
Suivi : `scripts/xbox-session-follow.sh <pid|log>` ; arrêt : `kill -TERM -<pid>`.
Le garde de tour signale « REFUS tour » au dry-run (dernier détenteur gta,
`free` < 300 s) : attendu et sans effet en `--dry-run` ; au lancement réel,
attendre le tour (voir §Règle de tour). `--require-aa` **non** requis ici
(le verdict ci-dessous repose sur le Δ ajusté à charge + IC95).

## Verdict attendu

- **% ≥3 vb / % ≥4 vb ajustés à charge** (`xbox-load-adjusted.py SESSION`,
  lecture à charge fixée, pente commune intra-manche ; bruts seuls interdits) :
  Δ B−A en baisse, IC95 excluant 0 pour conclure ; cible `≥3 vb ≈ 0`, jalon
  `0 ≥4 vb` (jamais présenté comme atteint). Sources : `frames.bin` GFRM1 +
  `hist_*` du résumé frametimeline des deux bras.
- **Δ draw ms** mécanisme B−A contemporaine (`xbox-record-delta.py` / ledger) :
  baisse attendue (poste `DrawIndexed` 17,7 ms de `draw` sur `76ae9448`) ;
  seuil usuel IC95 excluant 0 et ≥1 ms/image.
- **Compteurs propres du levier** (`drawbatch: merged/emitted/refused/saved_calls`,
  ruptures `state/size/other`) : `merged>0` croissant en marche, `saved_calls`
  (DrawIndexed évités) cohérent avec `merged−emitted` ; `refused` dominé par
  `state` légitime (pipeline/hash/uniformes/groupe différents) et non par
  `other` « BG cache off » (voir §critique : sinon `merged=0`, levier disculpé
  sans effet image). Fenêtre effective = flips de fenêtre (±10 % sinon invalide).

**Contrôle pixel obligatoire** : captures `t0.png`/`t20.png` de chaque manche
(comparées B vs A) + `draws/image` inchangé exigé — une erreur de fusion
(slots épars, offsets dynamiques divergents, ordre inversé, index mal décalés)
se voit à l'image/readback ; tout écart visible invalide le verdict même si
les chiffres `vb`/`draw` baissent.

## Invalidations

`sessionframes armed` absent ; `frames.bin` absent ou `hist_source=log-averaged` ;
`hist_total` ≠ flips fenêtre ; fenêtre effective divergente >10 % ; build-id
mismatch (A≠`frames-hist-2332` ou B≠`drawbatch-0329`) ; `drawbatch:` absent ou
`merged=0` avec refus massif non expliqué (dont `other` « BG cache off ») ;
`CHARGE HORS BANDE` / post-manche hors bande `CHARGE_BAND` ; `DEVICE LOST`/crash
(restaurer `c36ba73b` avant relance) ; restauration non prouvée (exit 3) ;
`draws/flip` divergents >25 % entre bras (alerte, scène divergée à exclure) ;
contrôle pixel divergent. Kill-switch contre-épreuve sans rebuild :
`PS3BASE_DRAW_BATCH=0` = historique exact (à ne pas poser ici : bras B = levier actif).

## Règle de tour (console)

GTA→LEGO→forge (`TURN-RULES.md`, `xbox-turn-guard.sh` avant verrou) : après une
session GTA, nouvelle session GTA seulement si (a) autre équipe a rendu `free`
depuis, ou (b) console libre ≥300 s depuis le dernier `free` ; refus définitif
exit 2, aucun bypass env/fichier. Le lanceur détaché revérifie le tour avant
tout lancement et ne court-circuite ni le script (md5 en `.meta`) ni
`console.lock` ; la session rend `free <ISO> (gta <agent> pid=<pid>)`.
