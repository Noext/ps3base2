# Rapport final — conformité HLE (`hle-conformite`, HEAD `2bca3e0a`)

1. **Fermé — imports.** Carte `console-map.json` (régénérée à 19:35, `cd6f81b4`) : 558 imports distincts sur rc2/ssx/lego/gta, **0 sans réponse** — 277 servis par un handler, 261 par une image liftée, 20 refus nommés et testés (registre 560 clés). Compte re-mesuré après le lift de `libpamf` dans lego, qui a fait passer 8 imports `cellPamf` en LLE ; les chiffres antérieurs (322/22/214 et 285/20/253) étaient périmés.
2. **Fermé — écarts.** 62 lignes dans `01-ecarts.md` : **59 soldées** (14 corrigées par commit, 12 refus nommés, 4 LLE prouvées, 14 conformes, 15 passées d'OUVERT à fermé) ; **3 ouvertes**, toutes hors parc : 3.1 cxml, 10.4 cellFont, 9.1 SPU.
3. **Fermé — LLE.** Les 6 modules des 3 ports (`sys_net` 100 exports, `cellSsl` 114, `cellRtc` 40, `cellHttp` 181+20, `cellSail` 137) ont chaque NID importé qui résout vers un OPD dont le corps est réellement lifté (`audit/lle-apres-lifts.md`) ; 1 342 exports LLE dans la carte.
4. **Correction — import non résolu.** Le dispatch rendait la sentinelle inventée `0x8001003F`, hors espace Sony et sans nom ; il rend `CELL_ENOSYS` (0x80010003) signé, une ligne par slot (module, nom, NID, lr, ordinal) plus une synthèse par module avec la raison de ce qu'il faut lifter — avant, la panne n'était attribuable qu'en lisant le binaire.
5. **Correction — écritures non gardées.** 38 écritures sur un pointeur d'appelant sans `range_mapped`, ramenées à 17 (budget 17/17, `reads 21/21`), dont 3 chemins que le détecteur ne voyait pas (listes cellSaveData, jumeau UTF16) — avant, une écriture hors mappage corrompait une autre région et la faute surgissait plusieurs fonctions plus loin (3 cas : HEAD rc=139 SIGSEGV, patch rc=0).
6. **Correction — cellSaveData / cellVdec.** `hddFreeSizeKB` faux de 256 Kio, délais LIST/FIXED absents, `UserFixedDelete` rendant `CELL_OK` d'une suppression jamais faite (→ `CELL_CANCEL`) ; A/B même minute : 7,3 ms → 2 709 ms = 5×500 + 2×100. Et les 8 codecs non décodés répondent `ENOSYS` nommé sans toucher `CellVdecAttr`, au lieu de `ERROR_ARG` après avoir écrit `attr[0]=0`.
7. **Preuve — sandbox.** Harbor `hle-conformite-xl` (`sbx_npoqonlnbn`, Debian 13) : 133 cibles compilées et lancées, **129 vertes, 0 échec d'assertion, 4 004 601 checks**, 4 sans verdict pour dépendance absente (wgpu, refs/, out/ppu) et aucune pour une raison de code ; passe 4 sur le tip de la série : 14 cibles (dont les 4 nouvelles) = 1 719 checks, 0 échec.
8. **Preuve — tests.** Le diff ajoute 5 `add_test`, une par suite : `savedata_sd19` 33, `unresolved_import` 24, `spu91_test` 75, `reasons_test` 94, `vdec_codec` 79 checks ; audit par mutation : 17 tests × 1 mutation, **17 mordent, 0 trou**. Aucune passe de toute la suite sur le tip exact `2bca3e0a` : c'est le trou de preuve à nommer.
9. **Preuve — vérificateurs.** `check-hle-guards` 17 sites, `check-tree` clean, `check_no_dup_symbols` clean, `check-error-codes` 0 unexplained ; `check_range_extents` 0 guard too short — son ctest était **vert à tort** (`FAIL_REGULAR_EXPRESSION` attendait `[1-9]` après le texte, le script imprime `N guard(s)`), regex corrigée.
10. **Reste — cxml.** 35 symboles, **0 import sur les 4 jeux** (230 appels chez RDR, hors parc) : refus nommé depuis `be15d552`, lot non ouvert — un parseur XML borné ne vaut que si un titre l'importe.
11. **Reste — cellFont.** `cellFont` / `cellFontFT` / `cell_FreeType2` = 85+43+155 fonctions, **0 import sur les 4 jeux** : lift conditionnel, jamais déclenché ; refus nommé en attendant.
12. **Reste — LLE et refus mesurés.** `libsail` (137 exports, lego) laisse 48 imports média sans fournisseur, dont 16 couverts par notre HLE et 21 bloqués par des imports de donnée (cellDmux 13, cellAdec 8) — hors périmètre ; SPU : commande/canal inconnus seulement loggés et comptés, l'arrêt de la référence est en opt-in (`PS3BASE_SPU_STRICT_CHANNELS=1`) car aucun des 4 titres n'emprunte ces chemins ; AVC réel = lot séparé (la table de version vit dans `libavcdec`).
13. **Git.** `hle-conformite` = `unifie` (`ff316cf0`) + **11 commits linéaires**, 0 commit en retard, arbre propre (4 journaux non suivis) ; un `git merge --ff-only` passera.
14. **Git — réserve.** `d0d73f71` ne compile pas seul : son `cellVdec.cpp` inclut `runtime/vdec_codec.h`, livré par le commit suivant `e5c15382` → fusionner le bloc, pas de cherry-pick ni de bisect commit par commit ; les hashes cités dans les fiches (`d4a62e5d`, `90a32821`, `b3b93408`) viennent d'histoires réécrites, seuls les 11 ci-dessous font foi.
15. **Ligne pour l'agent unif.** `git fetch && git merge --ff-only hle-conformite && ctest -R 'savedata_sd19|unresolved_import|spu91_test|reasons_test|vdec_codec'` — attendu 11 commits, 305 checks, 0 échec ; puis `python3 tests/check_hle_guard_budget.py` (attendu `reads 21/21, writes 17/17`).

## Commits à fusionner (`git log --oneline unifie..HEAD`)

```
2bca3e0a raisons: cellSail etait dit « pas charge » alors que libsail est lifte
d59122e4 cellVdec: l'override libsmvd2 est supprime, pas neutralise
96431fa0 arbre: un chemin hote absolu dans un commentaire, et le budget de gardes resserre
cf926c71 trois defauts trouves par les outils de verification du depot
e5c15382 cellSaveData: les 500 et 100 ms des variantes LIST et FIXED
d0d73f71 cellVdec: les huit codecs non implementes refusent par leur nom
be15d552 imports non resolus: la ligne dit QUEL module manque et pourquoi
18a88809 SPU: commande MFC et canal inconnus laissent un etat observable
89e26fed HLE: 21 ecritures gardees, dont trois chemins que le detecteur ne voyait pas
ffb3891d cellVdec: libsmvd2 n'est plus force en HLE sans handler
098f6532 dispatch: un import non resolu rend CELL_ENOSYS nomme, plus 0x8001003F
```
