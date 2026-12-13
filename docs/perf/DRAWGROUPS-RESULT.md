# DRAWGROUPS-RESULT — session drawgroups-0152 (04:31–04:36, bras B, 2×5 000 draws)

Verdict session `invalide` (équité), mais la répartition par **taille** est exploitable.

| Classe | Fenêtre 1 | Fenêtre 2 |
|---|---|---|
| v1 <16 vertices | 10 729 (19,1 %) | 11 831 (19,9 %) |
| v2 16–64 | 20 233 (36,1 %) | 21 009 (35,3 %) |
| v3 64–256 | 20 074 (35,8 %) | 21 021 (35,4 %) |
| v4 256–1024 | 5 010 (8,9 %) | 5 457 (9,2 %) |
| v5 >1024 | 10 (0,0 %) | 123 (0,2 %) |
| **Somme = draws** | **56 056** | **59 441** |

## Exploitable : la taille

La somme des classes égale les compteurs `d_unk` fenêtre par fenêtre (56 056 / 59 441) : c'est bien le nombre de draws, et les deux fenêtres sont cohérentes (écarts ≤0,8 pt par classe). Les petits draws dominent en nombre : **v1+v2 = 55,2 %** des draws, et v1–v3 cumulent **90,9 %**.

**Si** le temps suivait la taille (hypothèse non prouvée), ignorer les petits draws supprimerait la majorité des appels pour une fraction du travail géométrique, et un culling image identique (même verdict) couperait ~55 % des draws. Mais la part du temps par classe est inconnue (voir ci-dessous) : cette implication reste une hypothèse.

## Non exploitable

- **Distance** : `d_lt1..d_gt100 = 0`, `d_unk` = 100 % des draws — `wclip` jamais renseignée. Aucune stratification par distance possible.
- **Temps par classe** : `dus1..5 = 0`, `dus_unk = total_us` — temps jamais attribué. Le compteur `draws=1 431 712/1 467 881` est en µs, pas en draws (bug connu).
- Couverture partielle (~115 497 draws comptés sur 2×5 000 presents) : pas une mesure d'équité.

## Pourquoi `invalide`, et refaire avec drawgroups-fix

Le verdict juge l'**équité** de la comparaison A/B, pas l'utilité des compteurs : fenêtre incomplète, compteurs de distance/temps morts, aucun bras A exploitable en regard. Il faudra reproduire la mesure avec **drawgroups-fix** : `wclip` renseignée, temps attribué par classe de taille, compteur draws en nombre, fenêtre complète — puis seulement trancher.

## Conclusion

Répartition par taille acquise et stable ; distance et temps inconnus. **On ne peut pas encore décider d'un culling image identique** : la mesure corrigée est indispensable.
