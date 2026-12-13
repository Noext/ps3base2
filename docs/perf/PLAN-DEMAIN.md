# PLAN-DEMAIN — 14/12, 00 h 30

p50 brut = décors (`draws/image` 848–1 512) : lire en bande ou en coût par draw.

## Trois armes, ordre

| # | build-id | ce qu'elle isole | attendu |
|---|---|---|---|
| 1 | `memmove` `gta-2dc2ca3fef68` | PPU n°1, 623 sites, 200 000 cas | −2,7 ms |
| 2 | `stackppu` `gta-76c510789414` (O3+GPR+memmove+ring) | pile instruction, 10 000 cas | −6 ms |
| 3 | `drawfast+ffifast` `gta-2eb95f04d293` | FFI 4,14→3,14, sha256 du rejeu wgpu | −3 ms de médiane |

Réserve : `gta-0b2afed002ac` (stackop+drawfast, p50 ≤ 39 vu une fois). Base :
`gta-d2bac1f32b5f`, `gta-f882bc03603b`.

## Protocole

- Fenêtre propre : `scripts/xbox-submit-clean.py BUILD_ID`.
- 180 dernières s ; jamais deux créneaux comparés.
- `scripts/xbox-verdict.py <run> --window 180 --content-band 950-1150` : p50, ≥50,
  ≥60 **dans la bande**, µs/draw.
- `scripts/xbox-abab.py --base a,b,c --variant d,e,f` : IC 95 %, gain démontré si
  l'IC exclut 0.
- Critère dans la bande : 0 ≥ 60 ms, < 5 ≥ 50/min, p50 ≤ 39, `device_lost=0`.
- 3 runs/bras : commit vide ⇒ build-id neuf, `.text` md5 identique ; ordre
  A1 B1 B2 A2 A3 B3. `boot_menu` = dérive, pas le critère.

## Hors d'atteinte

Manquent −9,3 à −14,9 ms de médiane. Aucun levier fidèle n'en approche (O3 3,5 ;
GPR 3,9 recouvrant ; memmove 2,7 ; ring 1,4 ; drawfast 0 sur p50). Si les trois échouent :
retirer ~22 % des draws (rendu modifié — décision de Maxime) ou réviser la cible.

## Première commande

```sh
cd /root/Dev/ps3/moteur/ps3base2 && scripts/xbox-submit-clean.py gta-2dc2ca3fef68
```
