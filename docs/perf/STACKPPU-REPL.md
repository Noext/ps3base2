# STACKPPU-REPL — deux répliques de `stackppu`

`stackppu` = pile `-O3` + GPR + `memmove` HLE + `ringfast`, 10 000 cas
(référence `gta-76c510789414`, −6 ms attendus). Deux commits vides sur le même
arbre, deux build-id dont le `.text` est **identique entre eux** (vérifié au
dépôt) :

| rôle | build-id |
|---|---|
| repl1 | `gta-b7f244d62dc2` |
| repl2 | `gta-a45f11f7b7fb` |

À relever au dépôt avant soumission (le dossier `_candidates/gta` local ne garde
pas ces lignes) : md5 de la DLL entière, md5 du `.text`, taille. Le `.text` des
deux répliques doit rester `cmp -l` à 18 octets près (build-id + en-tête PE) ;
s'il diffère, la réplique ne vaut pas et se rebuild.

## Protocole

3 runs/bras, même créneau, ordre A1 B1 B2 A2 A3 B3 : base
`gta-d2bac1f32b5f` / `gta-f882bc03603b` (voir `BASE-REPL.md`) contre `stackppu`
et ses deux répliques. Lecture en bande `draws/image` **par image**, rétention
minimale 20 %, coût par draw en second, IC 95 % par `xbox-abab.py`. Sous 20 % de
rétention le run est jeté, pas interprété.

`stackppu` est aussi le seul build qui teste l'**empilement** des quatre
leviers : lire `ADDITIVITY.md` avant d'attribuer son gain à l'un d'eux.
