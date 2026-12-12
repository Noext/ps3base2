# TEXTURE-DECODE-WAIT — `TextureDecodePool::sync` écarté pour les spikes

## Mécanisme (rsx_renderer.cpp:1876-1950, :2072-2079)

3 threads par défaut (`GOWA_TEXTURE_THREADS`, cap 8), file `deque`
non bornée, compteur `pending_`. Décodage CPU (swizzle → staging) ;
upload Vulkan, ou copie `host_pixels` pour le miroir wgpu Xbox
(headless). `submit()` (:2074) est **toujours** suivi de `sync()`
(:2079) dans `memory_texture` : le FIFO draine en LIFO
(:1914-1928, spin `_mm_pause`) jusqu'à `pending_==0`. Aucun job ne
survit à un bind : `frame_complete` (:5627), les copies
(:4991/:5019/:5051) et le presenter (:1157, Vulkan mort sur Xbox)
sortent par le fast-path (:1913).

## Logs Xbox A/B aux spikes (107,88 / 113,25 / 128,33)

`slowframe` : tex 0,2 / 0,3 / 0,3 ms, uploads 0 ; `texture images`
0,0 alloc/frame ; `texture hash` ≤0,1/frame ; wtex=0. Aucune rafale,
aucune file qui se vide. La rafale wtex (945, A 40-50 s) est le
streaming initial, ~60 s avant. Or `tex_ticks` (:2617-2620) enveloppe
`memory_texture`, donc le `sync` :2079 : un long sync y serait
visible. Pool actif sur Xbox (défaut 3 threads ; miroir 307 200 B
≥ seuil 64 KiB :2072).

## Verdict

Improbable : trou 50-67 ms hors draw/tex/present/fence, file vide,
décodage impossible hors bind. Reste non journalisé : le `sync` de
`frame_complete` (`complete_ticks` existe, absent de `slowframe`).

## Levier si `sync_wait_us` contredit

Parallélisme illusoire (submit+sync accouplés) : plus de threads
n'aiderait pas. Vrai levier : upload différé (copie à fin de job,
staging double-buffer) ou swizzle GPU. Risque : upload brut/stale
(:2075-2078), durée de vie du staging. Instrumentation :
`sync_wait_us` à :1906 et :5627 — prédiction ≈ 0 aux spikes.
