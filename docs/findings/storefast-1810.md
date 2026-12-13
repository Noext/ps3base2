# storefast-1810 : chemin rapide de `rsv::store_range` sans verrou de groupe

Branche `perf/storefast`, base `76ae9448`. Un seul changement : `runtime/src/reservation.cpp`.
DLL `ps3base_uwp-storefast-1810.dll`, md5 `4f216c3dbb7f1d15d1a3898125646125`, 63 605 359 octets.

## Ce que fait le chemin rapide

Cas mesuré (`docs/findings/f-rc2`, sonde `GOWA_RSV_PROF`) : store moyen 6,13 octets,
1,00 ligne, 1 groupe, 97 cy dont 35 de verrou de groupe et 18 de `memcmp`.

    if (GOWA_RSV_FAST && (size == 4 || size == 8 || size == 16) && aligné) {
        v = ver.load(acquire);
        if (!(v & 64) && ver.CAS(v, v + 64)) {   // revendique la marque, sans verrou
            ... cw, comparaison exacte, memcpy ...
            ver.store(diff ? v + 128 : v, release);
        }
    }

- Pas de `lock_group` : la marque `&64` est prise par CAS depuis une version non
  marquée, donc un seul écrivain est dans la section marquée.
- Repli sur le chemin complet (verrou + `memcmp`) pour tout le reste : tailles 1/2,
  non aligné, marque déjà posée, CAS perdu, store multi-lignes, `GOWA_RSV_FAST=0`.
- `mark_line` attend que la marque retombe avant de démarquer à son tour : un
  écrivain rapide ne tient pas le verrou de groupe, donc le marquage lent peut le
  trouver en vol. Sans cette attente, le lent effacerait la marque pendant la copie
  (un lecteur accepterait une ligne déchirée) et publierait une version dérivée
  d'une valeur que le rapide écrase (compteur qui recule, un `rtime` périmé peut
  rematcher). Le rapide n'attend jamais de verrou de groupe : pas d'interblocage.
- `lwarx/ldarx` (`rsv::snapshot`, `reserve()`) inchangés : ils tournent sur la même
  marque `&64` et la même version. Aucune écriture ne contourne le suivi : toute
  écriture prend la marque, publie une version, et réveille `watch_note` si les
  octets changent.
- Version incrémentée exactement comme avant : `+128` seulement si les octets
  diffèrent, restauration sinon (règle 945efc1a : un PUTLLC portant des données
  identiques ne doit pas échouer pour toujours).

## Écart assumé avec la consigne

La consigne prévoyait de supprimer aussi le `memcmp` (18 cy) quand aucune
réservation n'est armée. Ce n'est **pas** fait, volontairement :

- sauter la comparaison n'est sûr que si l'on sait qu'aucune réservation n'est
  armée sur la ligne ; un bump de version sur des octets identiques fait échouer
  indéfiniment un PUTLLC qui porte les mêmes données ;
- les noyaux SPURS gardent leur réservation armée longtemps (`f-rc2`, §« le cas
  rapide serait rare »), donc un compteur global ne suffit pas : il faut le
  handshake par page 4 Kio (`armed`/`inflight`, seq_cst) décrit dans `f-rc2`, avec
  l'audit de tous les appelants de `snapshot` et le test de stress concurrent —
  c'est un second changement, pas celui-ci ;
- la comparaison est donc conservée, mais les 16 octets passent par un
  `_mm_cmpeq_epi8` + `movemask` au lieu d'un appel `memcmp` (18 cy mesurés).

Gain attendu : 35 cy de verrou + 1 d'unlock + jusqu'à 14 sur les stores 16 octets,
sur la part des stores qui prennent le chemin rapide (60–80 % selon la sonde).
Si les compteurs montrent `hits` proche de zéro, l'hypothèse « page sans
réservation » est fausse sur ce titre et il faudra le handshake par page.

## Compteurs

`rsvfast: hits=N slow=M bytes=B`, une ligne au plus toutes les 3 s (compteurs en
`load/store` relâchés, pas de `lock xadd` : un RMW atomique coûte 10–20 cy, un
tiers de ce que le chemin rapide économise ; un compteur de diagnostic peut perdre
un bump simultané).
`hits` = stores pris par le chemin rapide, `slow` = appels restés sur le chemin
complet, `bytes` = octets écrits par le chemin rapide.
`GOWA_RSV_FAST=0` restaure exactement le comportement d'avant.

## Risque

Toute erreur ici corrompt la mémoire **silencieusement** : une version qui recule
ou une marque effacée pendant une copie ne produit ni plantage ni message, elle
produit un état de jeu faux ou un `lwarx/stwcx` qui boucle.

Critère d'abandon : un `lwarx/stwcx` rouge (`GOWA_STWCX_STATS=1` : le taux de
`retried` doit rester celui de la référence) **ou** une image qui diffère de la
référence au même instant du scénario. Dans les deux cas, `GOWA_RSV_FAST=0` remet
le binaire sur le chemin d'avant sans recompiler.

Non fait à ce stade (prérequis `f-rc2`) : le test de stress concurrent
`reservation_race` n'a pas été exécuté sur ce patch, et il a des faux négatifs
connus. Il doit passer avant que ce chemin reste dans un build par défaut.
