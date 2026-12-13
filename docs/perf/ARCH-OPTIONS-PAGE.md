# ARCH-OPTIONS-PAGE — décision architecture (base `76ae9448`, aucun run)

Ta cible (% ≥3 vb ≤20 %) n'a pas bougé ta perception : en marche, 29,2 % à 3 vb (draw 13,8→21,5 ms) et 26,8 % à ≥4 vb (waits 43–118 ms) ; pire bloc p90 ≈750 ms, max 2,5 s, 8 gels >500 ms. Ce sont ces stalls que tu vois, pas la moyenne (48 ms).

Chemin chaud : `record` 17,7 ms (copies CPU, FFI ≤0,44 ms), encodage 13–17 ms, `submit` 0,4–0,6 ms ; flip sur `pending_flip` jusqu'au tick (`rsx.cpp:225,731`), `submit_and_present` sous verrou (`presenter.cpp`), `submit_partial` tous les 150 draws. Conversion : 1 ms de draw ≈ **0,46 ms de gap** [0,17 ; 0,79] — tout gain « coût » est plafonné à 0,46 × ms retirés.

| # | Option | Gain gap réaliste | Stalls 100–2 500 ms | Risque fidélité | Durée | Xbox UWP | Ce que tu verrais |
|---|---|---|---|---|---|---|---|
| a | Encodage multi-thread (moitiés de draws, fusion command buffers) | 0,5–1,4 ms (N=2) ; 0,9–1,8 (N=3) | ≈0 | Moyen : races ring/`stageu`/bind-cache ; image identique si submit ordonné, 0 latence | 3–6 sem | Moyen-faible : Zen 2 chargé, thread-safety D3D12 non prouvée | Moyenne marginale, gels identiques |
| b | Pipeline lag-1 (N+1 pendant l'attente vsync) | ≈0 attendu, 7 max | Inchangés | Élevé : +1 image de latence, snapshot draws, +64 Mio | 4–8 sem + sonde flip | Faible sans sonde : file flip prof. 1 ⇒ gain 0 | Rien, ou image en retard |
| c | Command buffers rejouables (stable rejoué) | ~0 (<0,05 ms draw ; `drawbatch` 0,2–0,9 si contigus, non mesuré) | 0 | Élevé : bundle fige des offsets croissants, uniform manqué = image fausse | Abandon ; compteur contigus : jours | Faible-moyen : rejeu D3D12 non exercé | Rien de mesurable |
| d | Découplage submit/présent (thread dédié) | ≤0,8 direct | Seul à viser ≥4 vb, non prouvé (grille <1 ms, `nopace` rejeté) | Faible-moyen : ordre de présent, 0 latence si file=1 | 1–3 sem | Bonne : thread UWP ordinaire | Si le verrou est la cause, gels raccourcis ; sinon rien |
| e | Pré-encodage statique UI/HUD au chargement | 0,2–0,9 optimiste, part non mesurée | ≈0 | Moyen : invalidation d'état | 2–4 sem après compteur | Bonne, inutile sans mesure | Rien en marche |

Somme (a)+(b)+(c)+(e), même `record`, non additive, + acquis : **4–8 ms de gap < 11,6 ms requises**, sans effet démontré sur p90 ≈750 ms / max 2,5 s, sauf (d) à prouver.

## Recommandation

Ne finance ni (a), (b), (c), (e). Finance uniquement un prototype borné de (d), jugé sur **p90 du pire bloc** et **max**, pas sur % ≥3 vb. Si (d) ne les bouge pas, remplace la cible avant tout retrait de draws ou chantier multi-thread/lag.

## Question exacte

« Autorises-tu (1) un prototype borné de découplage submit/présent, jugé sur p90 du pire bloc (≈750 ms → <150 ms) et max (2,5 s → <250 ms), sans toucher au rendu, et (2) si ce prototype ne bouge ni p90 ni max, acceptes-tu de remplacer “% ≥3 vb ≤20 %” par “0 stall >250 ms, p90 du pire bloc <150 ms” avant tout autre chantier ? **Oui / Non** »
