# FIFO-SEMAPHORE — le wait 0x68 n'explique pas les trous de 50–67 ms

## Mécanisme (rsx.cpp, perf-final)

Méthode 0x68 = `acquire` : attend que le mot guest à
`get_address(sema_off_406e, sema_ctx_406e)` (posés par 0x64/0x60) vaille
`arg`. Libérateurs, tous côté FIFO/guest : méthodes 0x6C/0x1D70/0x1D74
(`rsx_write32`), écriture PPU directe, ou TDR local de 1 s
(`GOWA_TDR_US`, défaut 1 000 000 µs ; log ERROR sinon).
Gate amont : `if (read32(a) != arg)` (:412) — déjà satisfait = retour
immédiat, pas de wait. Instrumentation existante : `g_sema_ticks`/
`g_sema_waits` publiés toutes les 5 s (rsx.cpp:571).

## Preuve logs Xbox A/B (bindlayout-session)

57 fenêtres « fifo 5s » (29 A + 28 B) : **0,0 %** et **0/s** partout,
y compris les fenêtres couvrant A 107,88 s / 128,33 s et B 113,25 s.
Aucun `semaphore acquire timed out`, aucun `acquire ctx`, aucun
`rsxm`/T_SEMA. Un trou de 60 ms occuperait 1,2 % d'une fenêtre de 5 s :
il serait visible. Résidu hors-paquet plat (~2,1 %) sur les spikes :
pas de temps fantôme attribuable au sémaphore.

## EBOOT GTA

`/tmp/opencode/gta-eboot.dis` absent ; désassemblage ciblé
(llvm-objdump-18, `--triple=powerpc64`, sections VA 0x10230+ ; objdump
system ne connaît pas le PPC64 PS3) : références `cellGcmSys`/
`RenderQueue` présentes, aucun lien observé avec un wait 0x68
précédant les submits des spikes. Non concluant seul — les logs
tranchent : le mécanisme n'attend jamais (ou < 2,5 ms/fenêtre).

## Fréquence et TDR

Le TDR ne dimensionne pas un trou de 50–67 ms : il borne seulement
l'attente maximale (1 s), puis abandonne avec log. Aucun timeout
dans les logs. Même borné « <2,5 ms » par fenêtre, un wait hypothétique
par chunk (~40 ms) compterait ~25 waits/5 s à ≥ 50 ms = ≥ 98 % de
`sema_ticks` : exclu.

## Verdict

Le trou FIFO n'est **pas** `semaphore_wait` : c'est un attente
décorrélée du sémaphore (production guest `put` ou décode GPU), déjà
`idle`/`busy` dans les compteurs. Ne pas toucher au 0x68. Le levier
reste FIFO-SILENCE : horodater `put_wait_us` vs `sema_wait_us` par
paquet (le compteur 5 s existe mais agrège ; un trou unique de 60 ms
dans une fenêtre de 5 s vaut 1,2 % — visible seulement si isolé).

Analyse statique uniquement, aucun run.
