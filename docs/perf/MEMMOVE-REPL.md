# MEMMOVE-REPL — memmove HLE seul, deux répliques

Arbre `08f2a72e` (= celui de `2dc2ca3f`), commits vides : `repl-mm-2`
`08708884cd01`, `repl-mm-3` `a84fa70adbcf`. Atelier `ps3-build-gta`, un build
à la fois, code lifté non régénéré (hook runtime seul).

| build-id | md5 | taille |
|---|---|---|
| `gta-2dc2ca3fef68-e3b0c4` | `16203588bcd51c90e9949979ca0201cf` | 71 960 064 |
| `gta-08708884cd01-e3b0c4` | `aa3f549639f5dc27273c1059f1221ab5` | 71 960 064 |
| `gta-a84fa70adbcf-e3b0c4` | `9c28f1544ebcde6c582174b6101f60c6` | 71 960 064 |

`.text` des trois : `91c363e3e3dc72ec1f23cc21f7ffc1c1` (68 928 768 o) ;
`cmp -l` : 18 octets (build-id + en-tête PE).

Runs, même créneau : base, memmove, repl2, repl3, base. Critère : p50 dans la
bande 950–1150 **et** coût par draw, comparés à la base du même créneau.
