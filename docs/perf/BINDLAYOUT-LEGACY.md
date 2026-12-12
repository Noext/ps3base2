# bindlayout-legacy — DLL plan B (`6613a56c` + défaut legacy)

**Statut : build seulement, AUCUN déploiement.** DLL de secours prête à
transférer si la session A/B `bindlayout-clean` est neutre ou si le masque
réfléchi est suspecté. Ne pas l'utiliser autrement.

## But

Tester rapidement, sur la même base que la B propre, si un résultat
neutre/négatif vient du **masque réfléchi** (layout minimal par draw)
plutôt que du reste du delta bindlayout. Cette DLL force le layout
legacy (44 entrées, sans masque) par défaut ; tout le reste est identique
à la B propre.

## Diff (branche `perf/bindlayout-legacy`, parent `6613a56c`)

Un seul fichier, un seul hunk (`runtime/src/gpu/wgpu_backend.cpp`,
lignes 2276-2285) : `layout_variants_on()`.

| | B propre `6613a56c` | plan B (cette branche) |
|---|---|---|
| défaut | variantes **ON** (`getenv(...) == nullptr`) | variantes **OFF** = legacy |
| `PS3BASE_WGPU_LEGACY_LAYOUT` absent | variantes ON | legacy |
| `PS3BASE_WGPU_LEGACY_LAYOUT=1` | legacy | legacy |
| `PS3BASE_WGPU_LEGACY_LAYOUT=0` | legacy (kill-switch inversé) | **variantes ON** (kill-switch) |
| autre valeur (vide…) | legacy | legacy |

Effet legacy, vérifié en lecture du code : `layout_variants_on()` faux ⇒
`PipeKey.layout_mask` reste 0 (pas de réflexion SPIR-V, pas de
`make_mask_layouts`), `curr_layout = bind_layout` (44 entrées créées dans
`init()`), `rp.layout = pipe_layout` legacy, et `bind_for` lie la boucle
historique complète (dummies sur toutes les paires). Aucune autre ligne
touchée ; `runtime/src/lv2/` = 0 ligne. Vs `0db9c388` : toujours les
**3 fichiers GPU** de la B (`draw_capture.h` 6, `draw_capture.cpp` 19,
`wgpu_backend.cpp` 278 ; 284+/19−).

Fix bac-local non committé, identique à la B : `frame_arena.h`
(`arena_aligned_alloc`, MinGW sans `std::aligned_alloc`).

## Build scellé

- Profil `gta` / `BLES02219`, backend wgpu réel
  (`WebGPU backend: wgpu-native at /workspace/unifie/third_party/wgpu-native`),
  bac `unif-uwp-xl` (`sbx_r3ntlfj2e7`), aucun build concurrent au lancement,
  sondes OFF (`PS3BASE_EXPORT_GATE=OFF` comme la B).
- Build-id : **`bindlayout-legacy-1702`** (chaîne présente 1× dans le binaire).
- Artefact hôte : `/root/Dev/ps3/artifacts/xbox/ps3base_uwp-bindlayout-legacy-1702.dll`
  — md5 **`4f3eeb08897d675dd95aa09319b86608`**, **63 689 728 o** (forme
  `--strip-all` ; `--strip-debug` : md5 `3f20859773b39f72c2ff167626fba37a`,
  67 972 531 o, même build). Pré-vol OK
  (`bindlayout-legacy-1702-preflight.txt` : PE `0x8664`, delta 0,
  `ps3base_uwp_main` exporté, `wgpu_native.dll` 53 fonctions).
- URL bac (30 min, à régénérer si expirée) :
  http://192.168.101.249:3010/api/v1/transfer?sandbox=sbx_r3ntlfj2e7&path=%2Fworkspace%2Fbllegacy%2Fps3base_uwp-bindlayout-legacy-1702.dll&expires=1797093816841&token=yn07MvPNYuLogu8pDo65JMKuMMQOy-EZow3QNGtwA2c

### Vérifications (faites, lecture seule)

- md5 différent de la B propre (`587b4646ac44bceacf97ffc9d9621b49`), même
  taille (63 689 728 o) ; `cmp` : 4 066 octets diffèrent (décalages de
  code + build-id), en-têtes/sections identiques.
- `strings` : seul build-id change (`bindlayout-clean-1435` →
  `bindlayout-legacy-1702`) ; `PS3BASE_WGPU_LEGACY_LAYOUT` présent 1× des
  deux côtés, `bin/gta/EBOOT.elf` et `BLES02219` présents, `objdump` :
  import `wgpu_native.dll` + export `ps3base_uwp_main`.
- Le défaut forcé se lit dans la source livrée au compilateur (grep bac :
  `return v && std::strcmp(v, "0") == 0`) ; en console, sans sentinelle,
  le log doit montrer le build-id `bindlayout-legacy-1702` et **aucune**
  création de variante masque (`bindlayout: variante masque …` absent,
  compteurs layouts à 0).

## Quand l'utiliser

Uniquement dans ces deux cas, sur décision explicite :

1. la session A/B `bindlayout-clean` (B propre vs `c36ba73b`) est
   **neutre** (écart < 2 % fps **et** < 0,5 ms/image `draw`, cf.
   `XBOX-BINDLAYOUT-PROTOCOL.md` §5) : le plan B départage « bruit D3D12 »
   de « le masque ne paie pas sur Xbox » ;
2. le **masque est suspecté** (capture cassée sur des unités non
   déclarées, crash/`DEVICE LOST` corrélé aux variantes) : le plan B
   isole le masque, le reste du delta étant inchangé.

Si la B propre est adoptée ou rejetée franchement, ne pas déployer le
plan B : il ne mesure que le masque, pas une candidate livrable.

## Protocole (une manche, restauration A)

Même garde-fous que `XBOX-BINDLAYOUT-PROTOCOL.md`, en **une seule
manche** plan B (pas d'A/B complet) :

1. Verrou `console.lock`, porte d'entrée : partage en possession de `c36ba73b`
   (md5 relu en flux) avant tout.
2. Déploiement plan B par lien signé bac → partage (pipe `curl | smbclient`),
   md5 relu sur le partage = `4f3eeb08897d675dd95aa09319b86608` (63 689 728 o),
   sinon abort + restauration. **Aucune** sentinelle de sonde ;
   `PS3BASE_WGPU_LEGACY_LAYOUT` non posé (défaut serveur = legacy ;
   le poser à `0` réactiverait les variantes — manche invalide).
3. Lancement `unif`, nav `cross@` monde (`draws > 1 000 000` ET
   `flips > 2 000`), build-id journalisé `bindlayout-legacy-1702` exigé,
   marche `ly-@0.20:62` 60 s, captures `t0/t30/t60`, log récupéré.
4. **Restauration A immédiate** (`c36ba73b`, md5 relu prouvé) après la
   manche et en trap `EXIT` — jamais laisser le plan B en place.
5. Lecture : comparer plan B vs B propre (même fenêtre, même outil) —
   si plan B ≈ B propre, le masque n'est pas la cause ; si plan B ≈ A,
   le masque est la cause (gain ou casse). Verdict consigné, partage
   laissé en `c36ba73b`.

