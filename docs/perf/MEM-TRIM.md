# MEM-TRIM — pression mémoire / trim du working set

**Verdict : peu plausible.** L'empreinte n'approche aucun plafond et les pics ne
suivent pas l'empreinte ; aucun compteur ne la réfute, mais les chiffres
pointent ailleurs.

#270 (console) :

| poste | taille |
|---|---:|
| mémoire invitée principale | 73 Mio / 213 |
| RSX local, commité (`0xf900000`) | 249 Mio |
| ring hôte 64 Mio × 2 (`gpu/ring.cpp`, commit + memset) | 128 Mio |
| texcache wgpu max | 365 Mio (plafond auto 512) |
| surfaces / temps | 35 / 0 Mio |
| **commit estimé du processus** | **≈ 0,9 Gio** |
| CommitLimit mesuré, package GAME (`uwp_entry.cpp:250`) | 8,09 Gio |

1. **11 % du quota.** Aucun `Not enough memory`, refus ni device lost. Le mur à
   512 Mio est *notre* budget texture, pas la RAM.
2. **Empreinte ≠ pics** : texcache 160 Mio → 90 pics ≥60 ms (#259), 365 → 101
   (#270), 352 → 98 (#245).
3. Un trim rend ~20 Mio de refaults **étalés** ; +36 ms sur une image, la
   suivante intacte = deux vblanks.
4. `vm::watch_faults` (PAGE_GUARD invité) = 0,0/image ; `cache.dat` 1,87 Go
   est lu par `fread`, jamais résident.

**Mesure.** `host::mem_counters()`
(`K32GetProcessMemoryInfo`) sur la ligne `slowframe` : `faults +N ws W priv P`
par image, plus une ligne `mem:` absolue aux 60 présentations, sans laquelle une
baisse entre deux pics est invisible. ~10 µs, kill-switch `GOWA_MEM_PROBE`;
code : `MEM-TRIM-CODE.md`.

**Levier.** `PS3BASE_HOST_RING_MB` (défaut 64) : ring 32 Mio = −64 Mio
résidents (16 Mio = −96, au risque du « bigger than one slot »). `VirtualLock`
seulement si `faults` confirme.

**Suite.** `faults +0…50` = close en un run ; `+3000…7000` avec
working set qui plonge = trim confirmé. `censuson2-2330` est un census **CPU**,
sans mémoire.
