# CPU-FAMINE — famine hôte plausible, non prouvée

## Logs Xbox A/B

8 processeurs, aucun `loadavg`. Guest :
`main_thread` 550, RenderQueue/MainThread/file 768, BankLoader
1100, audiops3/`_gcm_intr`/Movie/Bink 1 ; 13 vivants. Dumps
(49/48, ~3,05 s, `GOWA_STATUS` forcé) : « running » ssi
`in_syscall==0` (`thread.cpp:253`) — guest seul, ni runnable
hôte ni prio/affinité hôte. Spikes A 107,88/B 113,25/A 128,33 :
dumps à −0,80/+2,25 s, −2,93/+0,12 s, −2,95/+0,10 s, jamais
dans le trou 50–67 ms. 3 s = 60× le trou : corrélation
impossible. Voisinage : 7–8 guest « running », FIFO busy
66–75 %, sémaphore/uploads/décode 0.

## Code

FIFO `THREAD_PRIORITY_HIGHEST` (`rsx.cpp:510`), affinité nulle
(`GOWA_PLACE=off` forcé, `uwp_entry.cpp:532`). PPU : prio guest
jamais traduite (`thread.cpp:86`) — normale, comme décode (3),
shader (2), audio. Shell présent déjà `BELOW_NORMAL`.
`timeBeginPeriod(1)` actif (`host.cpp:306`). Famine plausible
côté producteur PPU ; hôte externe invisible.

## Leviers testables

| Levier | Effet sur trou | Risque |
|---|---|---|
| `QueryThreadCycleTime` au dump (`host.cpp:199`) | Décide : delta≈0+« running »=préempté | Nul |
| Prio haute MainThread/RenderQueue via `@prio` (`placement.cpp:213`) | Ferme le trou si famine PPU | Affamer audio/décode si mal ciblée |
| Décode/shader `BELOW_NORMAL` | Libère les cœurs | Latence streaming |
| Affinité CPUSET validée | Supprime co-planification | Hors conteneur=famine historique |
| Classe processus haute | Promouvant busards aussi : inutile | Affamer OS |
| Pause décode pendant draw | ≈0 (uploads nuls) | Faible |

Aucun run effectué.
