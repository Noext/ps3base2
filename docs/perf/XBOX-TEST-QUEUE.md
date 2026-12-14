# XBOX-TEST-QUEUE — état au 14/12 01 h 10 (aucun run lancé par cet auteur)

> **Objectif : OBJECTIF-PICS (`VERDICT-JOURNAL`)** — `gta_walk` 3 min mesurées :
> p50 ≤ 39 ms, **< 5 images ≥ 50 ms/min**, **zéro ≥ 60 ms**, `device_lost=0`.
> Validation = variante **et** base dans le même créneau, 180 dernières s, bande
> `draws/image` **par image**, rétention ≥ 20 %, critère sur le run complet.

**Règles** : forge seul touche la console ; **un build-id = un run** ; au plus 3 runs
en file ; rien sur `winvm` ni `harbor` ; fidélité PS3 ; `gta_walk` seulement ; monde
atteint + `device_lost=0` avant toute lecture.

## Ce que la nuit change dans la file

`LIMITER` condamne les leviers monolatéraux : `stackppu` a retiré 1,9 ms au FIFO
**et** 2,7 ms au PPU, et la trame a fait +0,6 ms (38,1 → 38,7), le gain revenant en
famine (6,1 → 8,6 ms). Un run de plus sur `ringfast`, `ffifast`, `drawfast`,
`memmove` ou l'instruction ne peut donc pas raccourcir la trame. La file ne garde
que (1) les **répliques** nécessaires à prouver `stackop` 36,6, (2) les **sondes**
déjà staged, (3) le programme **bindless + moins de draws** — le seul couple qui
allège les deux étages.

## File réelle (dernier relevé forge 23 h 55 + runs depuis)

Aucune ligne n'attend : les quatre entrées de 22 h 42–22 h 51 ont consommé leur
build-id cette nuit. **À re-vérifier sur `/api/runs` avant toute soumission** — ce
tableau ne dit pas qui occupe la console maintenant.

| était | run | build | issue |
|---:|---|---|---|
| 1 | `lego` freefix | `lego-cd349b985bb6` | abandonné |
| 2 | `stackop` réplique 1 | `gta-40f2084188d6` | mesuré 38,3 ms, rétention 19,8 % → non interprétable |
| 3 | `lego` capture0c | `lego-b302cc772423` | abandonné |
| 4 | `memmove` HLE | `gta-2dc2ca3fef68` | mesuré 39,5 ms, gain nul |
| — | base B | `gta-f882bc03603b` | 42,2 ms, rétention 11,4 % → non interprétable |

## Candidats — état réel

| candidat | build-id | état | ce qu'il prouve | priorité |
|---|---|---|---|---|
| `stackop` repl2 | `gta-7a8206902f6f` | prêt, jamais soumis | réplique du meilleur fidèle (36,6, 2 runs) | **1** |
| `stackop` repl3 | `gta-24e55e60f3a0` | prêt, jamais soumis | idem, 3 runs/bras | **1** |
| `stackppu` repl1 | `gta-b7f244d62dc2` | prêt, jamais soumis | réplique du run `LIMITER` (38,7) | 2 |
| `stackppu` repl2 | `gta-a45f11f7b7fb` | prêt, jamais soumis | idem | 2 |
| base vanilla `boot_menu` | `gta-45a878b1ab9b`, `gta-3effa21d71a8` | prêts | coût par draw stationnaire (240 s) | 3 |
| `memmove` repl2/repl3 | `gta-08708884cd01`, `gta-a84fa70adbcf` | prêts | réplique d'un gain déjà nul | 4 |
| `nothrottle` | aucun build-id | ni close ni en file | 0–2 image ≥ 60 ms/min, image identique | après |
| `waitfast` | `gta-142bc3da091d` (staged 23:07) | prêt, jamais soumis | diagnostic : drapeau d'attente, **gain attendu nul** | sonde |
| `plafond` | `gta-ef06a5dd16b0` (staged) | prêt, jamais soumis | borne haute, **jamais livrable** | sonde |
| bindless/multi-draw | aucun | conception seule (`BINDLESS-DESIGN`, `INDIRECT-FEASIBILITY`) | −9,6–13,2 ms FIFO, ≈−4 ms trame | programme (ii) |

## Mesurées (bande par image, `a9c133c5`)

| run | build | p50 bande | ≥50/≥60 par min | rét. | note |
|---|---|---:|---:|---:|---|
| `stackop` | `stackop-2600` | **36,6** | 19,0 / 10,0 | 47,1 % | meilleur fidèle, 2 runs |
| `stackop` repl1 | `gta-40f20841` | 38,3 | 123,3 / 13,3 | 19,8 % | sous le seuil |
| `ffifast` | `gta-ff21b89e` | 38,4 | 286,0 / 25,3 | 19,6 % | sous le seuil |
| `memmove` | `gta-2dc2ca3f` | 39,5 | 52,3 / 8,3 | 35,0 % | gain nul |
| base A | `gta-d2bac1f3` | 39,5 | 380,5 / 249,4 | 34,3 % | chevauchée par deux `lego` |
| `audiooff` | `gta-ea91273a` | 39,7 | 29,3 / 6,0 | 68,2 % | non fidèle |
| base vanilla | `gta-76ae9448` | 40,1 | 28,9 / 7,1 | 49,2 % | référence |
| `audiofast2` | `gta-f8838a4e` | 40,3 | 152,7 / 89,7 | 40,7 % | rejeté |
| `drawfast` | `gta-5f88d226` | 40,7 | 29,3 / 5,0 | 28,5 % | queue, pas la médiane |
| `hostprio` | `gta-523aa5cf` | 41,4 | 312,7 / 17,3 | 5,9 % | négatif |
| base B | `gta-f882bc03` | 42,2 | 520,8 / 56,0 | 11,4 % | non interprétable |

`stackppu` (`gta-76c510789414`, 400 s) : 25,85 images/s, intervalle moyen 38,7 ms,
FIFO occupé 77,7 %, famine 8,6 ms — **mesure de diagnostic `LIMITER`, pas de p50 en
bande**.

## Closes

| build-id / levier | motif |
|---|---|
| `audiofast2` `f8838a4e` | REJETÉ : 152,7 ≥50/min, 89,7 ≥60/min |
| `audiofast` `047ee618` | 43,0, latence 64 ms |
| `audioprio` | 43,3/84/12 |
| `audiooff` `ea91273a` | non fidèle (son coupé) |
| `hostprio` `523aa5cf`, #270 `hostprio-3000` | négatif / deux changements |
| famille mirror/pipe (`mirrorlite-*`, `mirror-*`, `pipecache-*`) | close à l'œil, 0 ms |
| `storefast` / `storefast2` | gel / régression 46,8 |
| `schedfix`, `fps30`, `lwmux-wake1`, `ppureg-2300` | dégradé / inerte / neutre / annulé |
| `ringfast` `gta-1d820cf7`, `gta-a0af9756` | staged, jamais soumis : absorbé par le PPU (`LIMITER`) |
| `drawfast+ffifast` `gta-2eb95f04d293` | réserve : monolatéral, absorbé |
| base A `d2bac1f3`, base B `f882bc03`, `stackop-2600`, `stackop` repl1, `memmove` `2dc2ca3f`, `ffifast`, `drawfast`, `audiooff`, vanilla `76ae9448` | build-id consommés — ne se resoumettent pas |

## Prochaine action

1. Relever `/api/runs` (lecture seule) : la console est-elle libre ? Aucun run
   n'est en file au dernier relevé.
2. ABAB `stackop` : base (vanilla `boot_menu` ou base B si rétention ≥ 20 %) /
   repl2 / repl3 — **3 runs/bras**, fenêtre propre, `xbox-abab.py`.
3. Si `stackop` tient 36,6 en IC 95 % : figer la référence, puis trancher la
   question de `DECISION` avant d'ouvrir le chantier bindless.
4. Ne plus soumettre `ringfast`, `ffifast`, `drawfast`, `memmove` seuls : la nuit
   a montré que leur gain est absorbé.
