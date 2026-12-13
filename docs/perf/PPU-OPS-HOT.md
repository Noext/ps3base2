# PPU-OPS-HOT — coût par instruction des helpers (13/12)

> **Historique.** Le chemin mémoire est clos : `storefast2-2045` rejeté (régression médiane et pics, `STOREFAST2-RESULT`). Aucun build de cette famille (`storefast*`, `stackos*`, `stack3*`) ne doit être soumis.

Le lift n'appelle un helper hors ligne que pour les **stores**. `ld*`, CR, FPU et
vecteurs sont `inline` ; il n'y a **aucun test de bornes** (`vm::ptr` =
`g_base + ea`). Le seul coût par instruction est donc `st*` →
`rsv::store_range` (autre TU) :

Mesure `GOWA_RSV_PROF` (f-rc2) : **~97 cy** par store — verrou de groupe 35,
`memcmp` 18, mark 2, version 6, memcpy 2. À 8–12 M stores/s : 10–16 ms/image,
**30–45 % du CPU PPU**. Par store s'ajoutent trois portes `cw::`, `sleepers()`,
et le `getenv` static `PS3BASE_ST32_TRAP` de `st32`.

`ppufast` = rapatrier dans `ops.h` le cas aligné 4/8 octets sans réservation :
**−1 à −3 ms/image (2–7 % CPU PPU)**, risque faible-moyen. **Conflit avec
`storefast2` : oui, total** — même handshake `ver|64`, deux propriétaires = ligne
déchirée et PUTLLC perdu, et `GOWA_RSV_FAST=0` serait contourné. Ce n'est que la
queue `ops.h` de `storefast2` : même DLL, jamais seule.

Hors stores, chaque poste est sous la barre de 1 ms/image.

| helper | appelé par | coût (cy, est.) | inline | remarque |
|---|---|---|---|---|
| `ld8/16/32/64`, `ldv`, `ldf*` | chaque load | 1–4 | oui | `memcpy`+bswap, zéro test de bornes |
| `st8/16/32/64`, `stv`, `stf*` | chaque store | ~97 + appel | **non** (`rsv::store_range`) | verrou+memcmp+mark ; 3 portes `cw::` |
| `cr0/cr_set/crbit/bc_cond` | `cmp*`, `add.`, `bc` | 2–6 | oui | 4 octets par champ CR |
| `lwarx`/`stwcx`, `ldarx`/`stdcx` | boucles atomiques | 100–200 la paire | non | 128 o copiés 3×, rare (3 paires/image) |
| `call_indirect` | appels indirects | 30–40 | non | ring `lock xadd` + 4 sondes env |
| `timebase` | `mftb` | 30–60 | non | `qpc()` + double, par appel |
| `cr_get` | `mfcr` | 20–30 | oui | reboucle 8 champs |
| `fres/frsqrte/*efp` | FPU | 10–40 | non | 1 appel, rare |
| `hook_call/hook_inline` | sites armés | 2 (0 si désarmé) | oui | test de drapeau |
