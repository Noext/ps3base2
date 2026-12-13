# storefast2-2045 : `mark_line` prend la marque par CAS

Branche `perf/storefast2`, base `76ae9448` + le chemin rapide de `perf/storefast`
(`b907af23`), un seul correctif : `runtime/src/reservation.cpp`, `mark_line`.
DLL `ps3base_uwp-storefast2-2045.dll`.

## La cause du gel (storefast-1810)

`mark_line` marquait la ligne par test-puis-store :

    while (ver & 64) attendre;
    v = ver.load();          // (1)
    ver.store(v + 64);       // (2)

Entre (1) et (2), un écrivain rapide (CAS de `store_range`, sans verrou de
groupe) peut prendre la marque lui-même, copier et publier `v + 128`. Le store
(2) du lent écrase alors avec `v + 64` : la marque reste armée sans écrivain
pour la lever, tous les lecteurs (`snapshot`, `copy_if_changed`) bouclent sur
`&64` — gel, `flips=1`, monde jamais atteint. La même fenêtre permettait au
rapide de marquer sous un lent qui se croyait propriétaire : deux écrivains dans
la section marquée, ligne déchirée.

## Le correctif

    v = ver.load(acquire);
    for (;;) {
        if (!(v & 64) && ver.compare_exchange_strong(v, v + 64, acq_rel, acquire)) {
            signal_fence(seq_cst); return v;
        }
        mark_cas_fail();
        spin_wait(); v = ver.load(acquire);
    }

Un CAS unique depuis une version non marquée : la marque est prise exactement
une fois ou pas du tout, et rien n'est jamais écrit par-dessus une marque qu'on
n'a pas revendiquée. Pas de boucle sans progrès : le rapide ne prend jamais de
verrou de groupe, le lent qui tient le verrou attend seulement la fin d'une
copie en vol (quelques centaines de cycles).

Rien d'autre ne change : alignement 4/8/16 dans une seule ligne, comparaison
exacte conservée (règle 945efc1a), version +128 seulement si les octets diffèrent,
`snapshot`/`reserve`/`unlock_line` intacts.

`GOWA_RSV_FAST=0` garde le chemin historique **inchangé** (le `if (!g_rsv_fast)`
reprend le test-puis-store d'origine) ; sans écrivain rapide, ce marquage est
protégé par le verrou de groupe et ne peut pas perdre la marque.

## Compteurs

`rsvfast: hits=N slow=M mark_cas_fail=K bytes=B`, une ligne au plus toutes les 3 s.
`hits` = stores pris par le chemin rapide, `slow` = replis sur le chemin verrouillé,
`mark_cas_fail` = marquages lents qui ont dû réessayer parce que la ligne était
marquée (écrivain rapide en vol) ou parce que la version avait bougé entre le
chargement et le CAS. Un `mark_cas_fail` non nul est normal et prouve que la
fenêtre se produit ; c'est le compteur à surveiller avec `hits`.

## Critère de run (dans cet ordre)

1. **Le jeu doit atteindre le monde** : `flips > 2000`. C'est le premier
   critère ; les compteurs et le temps de frame ne se lisent qu'après.
2. Si le monde est atteint, comparer P50 et les pics à `76ae9448`/`storefast-1810`
   (`rsvfast:` dans le journal).
3. **Un `flips=1` de nouveau = correctif insuffisant** : la variante est
   abandonnée définitivement, sans troisième tentative sur `mark_line`.
