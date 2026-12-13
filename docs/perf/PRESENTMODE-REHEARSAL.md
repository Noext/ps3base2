# PRESENTMODE-REHEARSAL — répété à blanc, aucun run, aucune écriture sur le partage

Vérification du déploiement de la coquille `presentmode` (`Grove-presentmode-0012.exe`,
md5 `fa0ce0c4def14dcd971fc8a228b050e7`, 296 960 o) sur `gta-unif` seul.
Référence officielle `Grove.exe` : `8014db23349261421a3bf6720441d8f1`, 295 424 o.
Helper : `scripts/xbox-grove-preflight.sh` (`grove_pm_deploy`/`grove_pm_restore`,
`grove_preflight_check`, `grove_final_check`). Lanceurs avec `--presentmode` :
`xbox-fair-ab-session.sh`, `xbox-live-ab-session.sh`,
`xbox-two-boot-session.sh`, `xbox-warmcache-ab-session.sh` (xbox-proof).

## Méthode

- Partage **simulé local** (répertoire factice) : couche md5/put remplacée par
  des lectures/`cp` locaux, même contrat (pose `GROVE_MD5`/`GROVE_SIZE`, rend
  2/3, pose `GROVE-DIRTY.txt`). Le reste est le code réel du helper, sourcé
  sans modification. Aucun SMB, aucun serveur HTTP, aucun fichier > 50 Mo,
  **aucune écriture sur le partage**.
- Fichiers factices (md5 `b71ae69a…`/2 059 o officielle,
  `a37820cc…`/2 053 o candidate) : le dialogue séquence/codes est identique,
  seuls les octets diffèrent.
- **58 cas, 0 échec** (répétition locale) + baseline `test_grove_preflight.sh`
  31/31 inchangée.
- Appels mutateurs **directs** (jamais en `$(...)`/pipeline) : un sous-shell
  perd `GROVE_TOUCHED` et la restauration du trap ne partirait jamais —
  piège vécu pendant la répétition (24 échecs en cascade), puis corrigé.

## Séquence exacte (session réelle `--presentmode`)

| # | Étape | `grove_pm_deploy` / `grove_final_check` | Code attendu |
|---|---|---|---|
| 1 | Préflight officiel : `grove_preflight_check "preflight"` avant toute manche (exige `8014db23…`, refuse `GROVE-DIRTY.txt` présent) | lecture en flux | **0** si conforme ; **3** + marqueur si dirty ; **2** si hors `gta-unif` |
| 2 | Sauvegarde d'origine hors partage (`$GROVE_ORIG`, défaut `/root/Dev/ps3/artifacts/gta/Grove.exe.orig-8014db23`) ; si absente, rafraîchie en flux depuis le partage **avant** tout put ; md5+taille prouvés `== 8014db23…/295424 o` | `grove_pm_deploy` | **2** si absente/corrompue — **aucun put**, partage inchangé (prouvé) |
| 3 | Put candidate (`smb:_candidates/gta/Grove-presentmode-0012.exe` par pipe `get /dev/stdout \| put /dev/stdin`, ou chemin local) ; `GROVE_TOUCHED=1` | `grove_pm_deploy` | **0** après relecture `fa0ce0c4…/296960 o` ; **3** + marqueur si md5 relu ≠ candidate (le put a eu lieu — prouvé) ; **2** avant put si chemin inconnu (partage inchangé, prouvé) |
| 4 | Manches (navigations, captures, mesures) — coquille candidate en place | — | — |
| 5 | Fin normale : `grove_final_check "final"` → `grove_pm_restore` (put origine, 3 tentatives, relecture `8014db23…`) puis exigence officielle | `grove_pm_restore` | **0** si restaurée et prouvée ; **3** + marqueur si restauration non prouvée (`GROVE_TOUCHED` reste 1 — prouvé) |
| 6 | Trap EXIT (abort, INT/TERM/HUP, tout `exit`) : `cleanup` appelle `grove_final_check "trap-exit"` en direct (même shell) | idem 5 | **0** restaurée/prouvée (abort simulé prouvé) ; **3** sinon |
| 7 | Preuve fin de session : `Grove.exe == 8014db23…/295424 o` **et** aucun `GROVE-DIRTY.txt` | `xbox-share-audit.sh` | **0** conforme ; **3** si candidate encore en place ou marqueur présent (prouvé) ; **2** si illisible |

## Codes prouvés à chaque étape

- Nominal : préflight **0** → deploy **0** (candidate `fa0ce0c4…` en place,
  `TOUCHED=1`, pas de marqueur) → abort-trap **0** (officielle restaurée,
  `TOUCHED=0`) → final **0**.
- `GROVE_ORIG` corrompu : deploy **2**, aucun put, partage inchangé.
- Candidate md5 faux : put effectué, check **3**, marqueur posé.
- Chemin candidat inconnu : deploy **2** avant put, partage inchangé.
- Restauration impossible : restore **3**, marqueur, `GROVE_TOUCHED` reste 1.
- Nouvelle session sur candidate encore en place (abort sans restauration) :
  preflight **3** + marqueur — la session suivante est refusée.
- Audit simulé : officielle **0** ; candidate **3** ; officielle + marqueur **3**.
  Audit réel sans auth SMB : refus propre **2** avant tout contact.

## Dry-run `--presentmode` (ce qu'il déploie exactement)

**Rien.** `--dry-run` sort **0** avant tout contact console/SMB, aucun verrou,
aucun `get`/`put`. Il imprime seulement : `Grove.exe: préflight md5 relu en
flux AVANT/APRES les manches (8014db23…/295424 o) ; écart ⇒ GROVE-DIRTY.txt +
exit 3 ; presentmode=OUI-gta-unif-seul`. Le déploiement réel n'existe que
dans le corps de session (étapes 1–3 ci-dessus), après verrou + préflight.

## Si la session avorte (trap EXIT)

`cleanup()` (installé par `trap cleanup EXIT`, INT→130/TERM→143/HUP→129 dans
les 4 lanceurs) appelle `grove_final_check "trap-exit"` **en direct, dans le
même shell** : si `GROVE_TOUCHED=1` et mode presentmode, restauration prouvée
puis exigence de l'officielle ; échec ⇒ marqueur + code 3 propagé. Aucun
lanceur n'appelle `grove_pm_deploy`/`grove_pm_restore`/`grove_final_check` en
sous-shell (vérifié par grep sur les 4 scripts). Ordre du trap :
arrêt app → restoration DLL → purge temporaires → contrôle Grove → verrou.

## Points où une session peut laisser la coquille candidate sur le partage

1. **SIGKILL / crash dur du script** (pas de trap) : la candidate reste en
   place. Filet : la session suivante rend preflight **3** + marqueur
   (prouvé, étape 5e) et `xbox-share-audit.sh` rend **3** — jamais de
   démarrage sur coquille modifiée silencieusement.
2. **Appel en sous-shell** (`$(...)`, pipeline) : `GROVE_TOUCHED` perdu au
   retour, le filet du trap ne restaurerait pas (piège vécu en répétition).
   À ne jamais introduire dans un lanceur ; les 4 actuels appellent en direct.
3. **Restauration impossible** (origine absente/illisible, SMB en panne) :
   code **3** + marqueur + `GROVE_TOUCHED=1` bloquant (prouvé, étape 5d).
   Procédure manuelle : restaurer depuis `$GROVE_ORIG` hors partage, prouver
   `8014db23…`, retirer le marqueur à la main, journaliser.
4. **Freeze du shell** entre put et restauration (session très longue,
   machine suspendue) : même filet 1 — dirty détecté à la session suivante.

**Preuve exigée en fin de session** (sinon partage dirty) :
`gta-unif/Grove.exe` relu en flux = `8014db23349261421a3bf6720441d8f1`,
295 424 o, **et** `GROVE-DIRTY.txt` absent. `xbox-share-audit.sh` = exit 0.

## Limites de la répétition

Le partage réel n'a jamais été contacté (aucun SMB, aucune écriture) : les
put/get par `smbclient`, les timeouts et le comportement du dataset
`xbox-dev` ne sont pas exercés ici. La candidate
`Grove-presentmode-0012.exe`/son md5 `fa0ce0c4…` sont ceux du helper réel.
