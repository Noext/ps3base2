# PIPECACHE-PERSISTENCE — survie du cache entre boot1 et boot2 (lecture seule)

**Verdict : le cache survit ; lançable après deux corrections.**

- **Où** : `LocalState/pipecache/key-%016llx.bin` (rel. 13279135, `pipecache_disk_path()`), CWD = `writable_dir` via `SetCurrentDirectoryW` (`uwp_entry.cpp`). `LocalState` est préservé entre deux lancements : le lanceur ne copie que la DLL sur le partage, jamais ce dossier.
- **Purge** : `purge_cache()` (avant boot1 seul) supprime `shader_cache/pipeplan/words` + les clés `key-*.bin` énumérées, avec preuve par listage vide. Entre boot1 et boot2 : aucune purge ni redéploiement.
- **Preuve empirique** : B2 affiche `loaded=112, 112 keys on disk` à t=9,06 s, avant le premier `rsx: flip` (t=10,83 s) — émis par `pipecache_disk_precreate_at_load()` en fin d'`init()`, donc dans `ps3base.log`.
- **Bug 1 (cosmétique)** : le `--dry-run` affiche `boot2/boot1-ps3base.log` au lieu de `boot2/ps3base.log` (l.223). Le code réel lit bien `$OUT/boot2/ps3base.log` (l.909).
- **Correction avant session** : corriger l.223 (une ligne) ; vérifier que `PS3BASE_PIPE_CACHE_DIR` n'est pas défini côté console (il redirigerait le cache).
