# PLAN-DEMAIN — 14/12, 00 h 30 (mis à jour après `a9c133c5`)

p50 brut = décors (`draws/image` 848–1 512) : lire en bande **par image** ou en
coût par draw.

## Trois armes, ordre

| # | build-id | ce qu'elle isole | attendu |
|---|---|---|---|
| 1 | `memmove` `gta-2dc2ca3fef68` | PPU n°1, 623 sites, 200 000 cas | −2,7 ms |
| 2 | `stackppu` `gta-76c510789414` (O3+GPR+memmove+ring) | pile instruction, 10 000 cas | −6 ms |
| 3 | `drawfast+ffifast` `gta-2eb95f04d293` | FFI 4,14→3,14, sha256 du rejeu wgpu | −3 ms de médiane |

Réserve : `gta-0b2afed002ac` (stackop+drawfast). Base : `gta-d2bac1f32b5f`,
`gta-f882bc03603b`.

## Répliques disponibles (`.text` identiques vérifiés)

Commits vides sur le même arbre : chaque bras a de quoi faire 3 runs sans
changer le code. Détail et md5 dans les fiches indiquées.

| bras | build-ids | fiche |
|---|---|---|
| base vanilla `boot_menu` | `gta-45a878b1ab9b`, `gta-3effa21d71a8` | `BOOT-BASE.md` |
| base `gta_walk` | `gta-d2bac1f32b5f`, `gta-f882bc03603b` | `BASE-REPL.md` |
| `stackppu` | `gta-b7f244d62dc2`, `gta-a45f11f7b7fb` | `STACKPPU-REPL.md` |
| `memmove` | `gta-08708884cd01`, `gta-a84fa70adbcf` | `MEMMOVE-REPL.md` |
| `stackop` | `gta-40f2084188d6`, `gta-7a8206902f6f`, `gta-24e55e60f3a0` | `STACKOP-REPL.md` |

Aucune de ces répliques n'a encore été soumise : ce sont des identités, pas des
mesures.

## Protocole

- Fenêtre propre : `scripts/xbox-submit-clean.py BUILD_ID`.
- 180 dernières s ; jamais deux créneaux comparés.
- `scripts/xbox-verdict.py <run> --window 180 --content-band 950-1150` : la
  bande est **évaluée image par image** (pas sur une moyenne de fenêtres), p50
  brut, p50 en bande, **% d'images retenues**, µs/draw.
- **Rétention minimale 20 %** : en dessous, l'échantillon est trop petit et le
  run ne compte pas (base B 11,4 %, `ffifast` 19,6 %, `stackop` repl1 19,8 %).
- Coût par draw (`ms/400 draws`, `µs/draw`) : seconde lecture obligatoire, elle
  survit aux écarts de contenu.
- `scripts/xbox-abab.py --base a,b,c --variant d,e,f` : moyenne, σ et **IC 95 %**
  par bras ; gain démontré seulement si l'IC exclut 0.
- Critère : 0 ≥ 60 ms et < 5 ≥ 50/min sur le **run complet** ; `≥60/min dans la
  bande` est inexploitable (1 à 10 événements) ; p50 en bande ≤ 39 ;
  `device_lost=0`.
- ≥3 runs/bras : commit vide ⇒ build-id neuf, `.text` md5 identique ; ordre
  A1 B1 B2 A2 A3 B3. `boot_menu` = dérive, pas le critère.

## Hors d'atteinte

Manquent −9,3 à −14,9 ms de médiane. Aucun levier fidèle n'en approche (O3 3,5 ;
GPR 3,9 recouvrant ; memmove 2,7 ; ring 1,4 ; drawfast 0 sur p50). Si les trois
échouent : retirer ~22 % des draws (rendu modifié — décision de Maxime) ou
réviser la cible. L'empilement n'est pas supposé additif : voir `ADDITIVITY.md`.

## Première commande

```sh
cd /root/Dev/ps3/moteur/ps3base2 && scripts/xbox-submit-clean.py gta-2dc2ca3fef68
```
