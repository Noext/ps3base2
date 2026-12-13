# STACKOP-REPL — trois répliques pour ABAB

Même arbre (`6d3a4002`, tête `6320e132` + 3 commits vides), `-O3`, code PPU régénéré (ppureg, `check-ppureg-tree` RC=0). Build-id compilé, md5 de `.text` seule :

| build-id | md5 .text |
|---|---|
| `stackop-2600` | `30e25b7bbcde5d8e042d2fbd56813c8d` |
| `gta-40f2084188d6-e3b0c4` (repl1) | `45f1004158477ceca9b77cc2382123e3` |
| `gta-7a8206902f6f-e3b0c4` (repl2) | `45f1004158477ceca9b77cc2382123e3` |
| `gta-24e55e60f3a0-e3b0c4` (repl3) | `45f1004158477ceca9b77cc2382123e3` |

Les trois répliques sont identiques. Contre la référence : 4 octets, des déplacements RIP vers `.rdata` décalé de 11 octets (id plus long) ; restaurés, md5 = `30e25b7b…`. DLL entières : 16–19 octets (timestamp/checksum PE, id).

Plan (6 runs de 480 s, même créneau, 180 s) : base, repl1, base, repl2, base, repl3. La base `gta-76ae94483762` est déjà consommée : builder deux répliques vides de `76ae9448` (b1, b2). Dépôt NAS `_candidates/gta/`, relu en flux.
