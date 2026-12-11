# Conflits, et comment ils sont tranchés

Chaque ligne a été produite par `git merge-tree --write-tree --name-only` entre
têtes, puis lue par diff. Le détail hunk par hunk est dans
`docs/unification/analyses/gpu.md` et `analyses/hle.md`.

## 1. `runtime/src/gpu/ring.cpp` — composer, pas choisir

| branche | ce qu'elle a |
|---|---|
| spurs-rc2 / ssx / lego (même blob `fd3886ce`) | à la saturation : `ring_recycle_now()`, relit `frame_serial()`, réessaie. Échoue seulement si la requête dépasse un slot |
| gta-xbox | repli mémoire hôte (`mmap`/`VirtualAlloc`), `HOST_SLOT` 64 Mio, `g_slot` par slot, test de création sur `vk().device` ; **et toujours `return false` à la saturation** |

Les deux modèles ne s'excluent pas : gta change le **stockage**, spurs change le
**comportement quand ça déborde**. Fusion :

```cpp
if (!g_ptr && !create()) return false;          // gta : g_buffer est nul par conception sur l'hôte
...
if (start + size > g_slot) {                    // g_slot, pas RING_SIZE
    if (!ring_recycle_now()) { LOG_WARN(...); return false; }
    serial = frame_serial();
    if (serial != g_serial) { g_serial = serial; g_base = (serial % RING_SLOTS) * g_slot; g_head = 0; }
    start = (g_head + align - 1) & ~(align - 1);
}
```

Deux corrections qu'une fusion textuelle rate : `!g_buffer` doit devenir
`!g_ptr` (sinon `create_host()` re-`mmap` 128 Mio à **chaque** allocation sur le
chemin hôte), et `RING_SIZE` doit devenir `g_slot`.

Sur le chemin sans Vulkan, `ring_recycle_now()` est inerte (`g.recording` n'y est
jamais vrai) : le comportement retombe sur celui de gta, la perte de draws. C'est
le bon résultat, il n'y a rien à soumettre.

## 2. `runtime/src/gpu/rsx_renderer.cpp` — additif

spurs/ssx/lego vs gta : deux hunks, tous deux des diagnostics, variables
d'environnement disjointes (`PS3BASE_DRAW_REGS` vs `PS3BASE_DRAW_LOG`,
`PS3BASE_DRAW_TEX` vs `g_last_bound_texture` ; `comm -12` vide). lego est un
sous-ensemble strict de spurs (patch-ids identiques) : garder spurs.

**Décision** : garder les deux, dans l'ordre spurs puis gta.

## 3. `runtime/src/gpu/presenter.cpp` — le seul vrai piège

gta retire les deux gardes `if (id >= 8) return;` avec le commentaire « NOT an
early return ». Le stockage n'a **pas** été élargi :

```cpp
DisplayBuffer buffers[8];                                              // presenter.cpp:100
void set_display_buffer(uint32_t id, ...) { g.buffers[id] = {...}; }   // id 0..255
void flip(uint32_t id)                    { ... g.buffers[id] ... }    // lecture hors bornes
```

et `runtime/src/lv2/rsx.cpp:252` passe bien `a3 & 0xFF`. Le commentaire de gta
(« killed the host hand-over after eight flips ») prouve que le titre présente
des ids ≥ 8 : restaurer la garde seule gèlerait l'image.

**Décision** : garder le « pas de retour anticipé » de gta — c'était le
correctif dont il avait besoin — et **élargir** `buffers` à 256 entrées
(~4 Kio), pour que l'index soit valide au lieu de déborder. C'est le seul
changement que `unifie` impose au travail Xbox, et il est mécanique.

Tout le reste de gta est gardé : `install_vk_nops()`, `PS3BASE_NO_VK` qui garde
la fenêtre Win32, `g_enabled = g.device != VK_NULL_HANDLE`,
`end_frame_host()`, `window_title_w()` au lieu du titre GoWA codé en dur,
`GOWA_HEADLESS_SURFACE`. Et `ring_recycle_now()` de spurs, déclaré dans l'en-tête.

## 4. `runtime/src/hooks.cpp` — additif, à condition d'amener l'infrastructure

Un seul hunk : à la fin de `init()`, spurs installe deux sondes (63 lignes),
gta installe `PS3BASE_R29_PROBE` (116 lignes). Adresses, variables et état
disjoints.

**Condition** : `hooks.cpp` de gta n'est pas autonome. Il utilise
`image::inline_hook_site`, `ppu::hook_inline_impl`, `set_hook_flag()` qui refuse
une adresse qui n'est pas une entrée de fonction. Il faut donc fusionner dans le
même mouvement `image.h`, `image_fallback.cpp`, `ppu_runtime.cpp`,
`platform_image_table.cpp` **et `recomp/ppu/codegen.py`** (c'est lui qui émet le
test de flag qui rend un hook en milieu de fonction atteignable). La fusion de
la branche entière les amène ; ne pas résoudre `hooks.cpp` seul.

## 5. `codewatch.{h,cpp}` — garder gta

Voir `02-doublons.md` § 1.1. `note_hit_armed` + `symbols::of`, en gardant le
commentaire de spurs sur le wrapper en ligne.

## 6. `runtime/src/hle/cellSpurs.cpp` — composer, et retirer 22 lignes

spurs (`4f7844f5`) apporte les corps `_cellSpursLFQueue*` : vraie file, ligne de
128 octets remise à zéro, `LQ_MOD = depth`, `W1 = (tail+1) % (2*mod)`,
occupation, copie du payload en big-endian. Correctement écrit, avec accolades.

Le **même commit** réécrit 22 handlers d'event-flag en
`ret(ctx, ERR); return;` — sans accolades. Or `ret()` est
`inline void ret(...) { c.gpr[3] = v; }` (`runtime/src/hle/common.h:17`), pas
`[[noreturn]]` : le `return;` s'exécute **inconditionnellement**, sur la première
ligne. Les 22 handlers retournent avant d'écrire quoi que ce soit.
Comptage des lignes `…; return;` : main 0, spurs 22, ssx 22, lego 22, gta 0.

C'est pour ça que personne ne l'a vu : le commit dit « mesuré sur R&C 2 : jamais
appelé (0 occurrences) », et l'audit de hle-conformite (`10a48c62`) dit que les
149 exports cellSpurs vivent dans `libsre` sur rc2/ssx/lego — la branche qui casse
les handlers est exactement celle dont les titres ne les atteignent pas.

**Décision** : garder les corps `_cellSpursLFQueue*`, **restaurer `return
ret(...)`** sur les 22 handlers d'event-flag, et garder les deux gardes
`range_mapped` de gta (`01b95ce0`) sur `GetDirection` et `GetClearMode`, plus le
test de table de champs `1e77aca5`.

## 7. `runtime/src/hle/np.cpp` — additif

les deux côtés suppriment les mêmes 10 exports fantômes ; spurs ajoute
`sceNpDrmIsAvailable2` (une seule copie), hle-conformite ajoute sa conformité,
gta durcit. Ensembles de NIDs disjoints après les suppressions communes.

**Décision** : garder les trois, une seule copie de chaque NID. Le
`tests/hle_unique.cpp` de gta est la garantie que ça le reste.

## 8. `runtime/src/hle/cellSaveData.cpp`, `savedata_hle.h`, `tests/savedata.cpp`

Trois branches, et l'une d'elles a cherry-pické l'autre : `lego-rt` contient
`3939a9c6`, qui est **un commit de hle-conformite**. lego = « le premier commit
savedata de conformite » + `2aff66eb`, un commit qui n'existe sur aucune branche.

`git diff lego-rt...hle-conformite -- runtime/src/hle/savedata_hle.h` est une
insertion pure (aucune ligne `-`), et `tests/savedata.cpp` de même : conformite
est un sur-ensemble strict.

**Décision** : base = hle-conformite (la politique, les variantes, les dix
commits, les tests). Puis porter `22e4f768` de lego (la livraison du callback
`stat`) sur la signature `list_auto_load_op` plus récente de conformite, puis les
gardes de gta par-dessus. gta a un jeu de tests différent et plus large
(`savedata_guards`, `savedata_guest`, `savedata_scratch`, `savedata_sfo`,
`savedata_userdata`, `savedata_encrypted`) qui teste sa couche de gardes : il
reste, il ne remplace rien.

## 9. `runtime/src/hle/cellGame.cpp` — choisir par export

| export | garder |
|---|---|
| `cellGameGetParamInt` (B7A45CAF) | décision de hle-conformite (« clé absente » ≠ 0) + garde `range_mapped(value_ea, 4)` de gta |
| `cellGameGetSizeKB` (EF9D42D5) | hle-conformite (traduction hôte, budget écoulé, `increment(ec)`) + style de garde de gta ; le sommeil de 200 ms derrière `PS3BASE_SIZEKB_BUDGET` |
| `cellGameGetDiscContentInfoUpdatePath` | gta-sa `a055730a`, unique |

## 10. `runtime/src/lv2/fs.cpp` — garder gta

ssx ajoute une **observation** (`27261d2e` : « No return code changes »), gta
corrige `sys_fs_access` qui « répondait à une sonde par un mensonge »
(`bba4375a`), plus les constantes de `kernel.h` et le refus d'une sauvegarde
chiffrée. **Décision** : gta ; le `LOG_INFO` de ssx est réappliqué par-dessus,
il ne change aucun code de retour.

## 11. `runtime/src/thread.cpp`, `runtime/src/spu/thread.cpp` — additif

`ee59673d` (piles hôtes larges via les attributs pthread par défaut) est
**identique** sur spurs, lego et ssx : une seule copie. gta ajoute sa propre
politique de pile (`stack_budget`, `fiber_stack`) : les deux cohabitent.
`spu/thread.cpp` : prendre les trois sites `atomline` de lego/spurs (les plus
tardifs), plus la politique de fil de gta.

## 12. `CMakeLists.txt`, `main.cpp`, `cellPad.cpp`, `build_id.cpp` — banc

banc-rt n'a que 8 commits propres et ne peut pas conflictuellement imposer quoi
que ce soit : c'est un consommateur. Conflits attendus sur le tronc CMake (il
ajoute ses cibles de test), sur `main.cpp` (il ajoute `build_id` au journal), sur
`cellPad.cpp` (il ajoute `pad_commands`). **Décision** : garder les deux côtés,
banc-rt est additif par construction.

## 13. Bloqueur hors conflit : `profile_gta.cpp`

Pas un conflit textuel — le fichier n'existe que sur gta — mais il casse tout le
reste. Voir `02-doublons.md` § 4. Traité à l'étape 1, avant tout build.
