# NOFS-TWO-BOOT — pipecache-nofs-0039, deux boots (préparation, aucun run)

Candidate md5 `baecc3a10a59397af2037cfe236fa51f`, 63 619 584 o, NAS `smb:_candidates/gta/pipecache-nofs-0039.dll`.

**Critique.** `gpu::wgpu::shutdown()` — seul appelant de `pipecache_disk_flush()` (`wgpu_backend.cpp:6234`) — n'a aucun appelant dans `runtime/` : ni `main()`, ni l'entrée UWP. Le script arrête par DELETE du portail (`stop_ours`, l.273/773) ; `thread.cpp:164` fait `ExitProcess`. `shutdown()` ne joue jamais : `pipecache/` reste vide.

**Piège.** Boot2 `loaded=0` → code 4, puis faux verdict « cache mort ». Exiger `pipecache: flush X/Y pending keys in M ms` et l'inventaire `pipecache/key-*.bin` après arrêt boot1 (`list_dir`, l.357 ; la purge l'utilise avant boot1, l.580-586).

**Dry-run.** Accepté (exit 0, aucun contact ni verrou) ; garde de tour en REFUS dry-run seulement.

```bash
CAND_MD5=baecc3a10a59397af2037cfe236fa51f CAND_SIZE=63619584 EXPECT_ID=pipecache-nofs-0039 BUDGET=960 scripts/xbox-two-boot-session.sh --probe frames-hist smb:_candidates/gta/pipecache-nofs-0039.dll pipecache-nofs-0039
```

**Prouvera.** Flush prouvé : boot2 chaud (`loaded>0`), froid vs chaud même DLL, spikes/p99 frames-hist. Sinon rien sur le cache.
