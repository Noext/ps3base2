# LWMUTEX-CALLERS — qui prend le verrou audio

**Verdict.** 472 sites d'appel de l'import 101 (`_sys_lwmutex_lock` →
`f_3000545c`), répartis sur 166 fonctions. **458 sites (97 %) sont dans 152
fonctions de `0x14F000–0x195000`** : la pile audio embarquée (OpenAL Soft +
mpg123). Ni rendu, ni allocateur, ni streaming. Le verrou est **global** :
`0x81D680` (r13−0x2980), doublé de `0x81D698`.

**Rôle.** Chaînes citées : `OpenAL Soft`, `OpenAL Community`,
table `ALC_*`, `No Error`/`Invalid Device`/…/`Out of Memory`, `AL_EXT_*`,
`OALWin8\Soft\ALc.c`. Codes d'échec écrits : `0xA001–0xA005` =
`ALC_INVALID_DEVICE/CONTEXT/ENUM/VALUE`, `ALC_OUT_OF_MEMORY`. `0x14F–0x152` =
couche ALC (appareils, contextes) ; `0x157–0x15C` = couche AL (sources, erreurs,
extensions).

**Cadence.** 25 sites ≠ 25 fois plus d'appels : une invocation ne prend qu'une
branche ; douze sont à égalité à 3 sites. Le statique mesure la surface
verrouillée, pas la fréquence : `pairs=appelant->appelé` tranche.

**Suspect par image.** `0x15ae14` (849 lignes, 25 branches) : dispatcher ALC.
En tête des `pairs` = MainThread interroge le device à chaque image. `0x1575ac`
= getter d'objet (memcpy), plutôt par source. `0x15a5f4` et `0x159c68` (noms,
erreurs) ne devraient sortir qu'en événement ; sinon tempête d'erreurs AL.
`0x15c5b4` et la série `0x14F–0x152` : init/chargement, hors boucle de jeu.

**Lecture.** Voir `0x15ae14 -> 0x3000545c` en tête = attente du verrou audio
tenu par `audiops3`/mpg123, pas un calcul PPU. Levier : moins d'appels AL par
image, ou audio hors du thread principal.

| entrée | sites | lignes | rôle probable |
| --- | --- | --- | --- |
| `0x15ae14` | 25 | 849 | ALC : dispatcher d'état device/contexte, 25 branches verrouillées |
| `0x15a5f4` | 7 | 578 | AL/ALC : table de noms d'enums + chaînes d'erreur (strdup) |
| `0x159c68` | 5 | 230 | AL : rapport d'erreur / log (stdio) |
| `0x15c5b4` | 5 | 308 | AL : extensions, vendor (chaîne `AL_EXT_*`) |
| `0x1575ac` | 4 | 233 | AL : getter d'objet (memcpy), par source |
| `0x14faa0` | 3 | 75 | ALC : lookup device dans la liste globale |
| `0x14fba8` | 3 | 251 | ALC : validation/création de contexte |
| `0x150158` | 3 | 265 | ALC : paramètres de contexte |
| `0x150524` | 3 | 127 | ALC : getter device |
| `0x150ad8` | 3 | 434 | ALC : attributs/contexte (memcpy, 4 appels indirects) |
| `0x1510d8` | 3 | 157 | ALC : wrapper de contexte → `0x150ad8` |
| `0x151308` | 3 | 164 | ALC : device/capture |
| `0x151550` | 3 | 149 | ALC : wrapper → `0x151308` |
| `0x151760` | 3 | 159 | ALC : contexte courant |
| `0x15198c` | 3 | 156 | ALC : wrapper → `0x151760` |
