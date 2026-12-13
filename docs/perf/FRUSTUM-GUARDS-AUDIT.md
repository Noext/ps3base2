# FRUSTUM-GUARDS-AUDIT — frustumcull-sentinel-0555 (`2833144e…`)

**Verdict : ne pas lancer la preuve pixel.** Deux gardes critiques manquent ;
la variante n'est pas image-identique par construction tant qu'elles ne sont
pas ajoutées. (a) Microcode VP reconnu, sinon aucun cull : oui. (b) Gardes
d'état : incomplet (tableau). (c) Preuve pixel 200 paires : non faite, et
bloquée. (d) OFF par défaut jusqu'à preuve : oui.

**Critique 1 — viewport non validé.** Le cull compare `o[0]` avant la
transform viewport appliquée ensuite par le shader (`vp_scale`/`vp_offset`,
`0x0A30`/`0x0A20`), jamais lue par `fcull_state_ok`. Échelle négative,
partielle ou décentrée (split-screen) : un draw visible après transform
viole un plan en `o[0]` et disparaît à tort. Correctif exact dans
`fcull_state_ok()` (`rsx_renderer.cpp:3360-3369`), avant `return true` :

```cpp
const float sx=RF(0x0A30),sy=RF(0x0A34),sz=RF(0x0A38);
const float ox=RF(0x0A20),oy=RF(0x0A24),oz=RF(0x0A28);
const float W=float(clip_w()),H=float(clip_h());
if(!(sx>0&&sy>0&&sz>0&&ox-sx<=0&&sx+ox>=W&&oy-sy<=0&&sy+oy>=H
     &&oz-sz<=0&&sz+oz>=1)) return false;
```

**Critique 2 — programmes VP à flot.** `note_pos_write` accepte un
`DP4`/`MOV` écrit dans une branche ou une boucle comme inconditionnel ;
non exécuté, la lane reste à `(0,0,0,1)` et le cull calcule de fausses
positions. Correctif, première ligne de `finish_pos()`
(`vp_decompiler.cpp:240`) : `if (has_flow_) pos_bad_ = true;`

**Chemin OFF.** Strictement historique pour le rendu : branches sur booléen
statique (`:3928`, `:5976`), aucun compteur ni lecture d'état sans env ;
décompilateur sans changement de GLSL émis (diff vs `76ae9448`). Réserves
hors rendu : ligne de journal au boot (`uwp_entry.cpp:533-565`) ; le commit
embarque frametimeline (désarmé = branche ; `SemaWaitTimer` lit l'horloge
même désarmé).

**`skipped_state` non granulaire** : les sept gardes retournent un seul
booléen, donc impossible de savoir *quelle* garde rejette. Correctif :
retourner un code 0..7, ajouter `why[7]` à `FrustumCull` et journaliser
`why=zpass:%llu queries:%llu zcull:%llu clip:%llu bounds:%llu target:%llu mask:%llu`
dans `fcull_dump_and_reset()` (`:3370`) ; idem pour les trois sous-cas de
`vp_nonaffine` (`:3931-3933`).

| Garde | État | Où | Risque si manquante |
|---|---|---|---|
| Zpass/occlusion `0x17CC` | présente | `:3361` | requête occlusion faussée |
| Requêtes compteur en file | présente | `:3362` | `GET_REPORT`/zpass modifié |
| Zcull `0x1804`/`0x1D84` | présente | `:3363` | stats zcull modifiées |
| Plans clip `0x1478` | présente | `:3364` | géométrie hors plans culée à tort |
| Depth bounds `0x0380` | présente | `:3365` | test borne contournée |
| Cible unique + `main` | présente | `:3366` | MRT/prepass culé à tort |
| Masque couleur plein | présente | `:3367` | prepass masque nul culé à tort |
| Viewport | **manquante, critique** | `:3360` | critique 1 |
| VP à flot | **manquante, critique** | `vp_decompiler.cpp:240` | critique 2 |
| Motion vectors | manquante | `:3360` | passe vélocité court-circuitée |
| Non-triangles | manquante | `:3928` | lignes larges/points ; restreindre à `topology_class==2` |
| Stipple | inerte | — | ignoré dans les deux chemins |
| Stream-out | inerte | — | aucun feedback émulé ; immédiat/inline lu dans `vdata[]` |
| Instancié | présente de fait | décodage `:3878` | valeur par instance dans `vdata[]` |
| Sans index | présente de fait | `expand :3164` | indices synthétisés, sommets réels |
| Provenance VP | présente | `vp_decompiler.cpp:194-245` | slot faux → cull à tort (couvert) |
| Slot/stride constant | présente | `:3931` | position constante prise pour réelle |
| `w>0`, NaN, zéro sommet | présente | `:3945-3976` | rejet sur vide ou `w<=0` |
| Granularité compteurs | manquante | `:3360,:3370` | pourquoi inconnu |
