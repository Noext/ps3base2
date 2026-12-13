# CHARGE-GUARD-FIX — garde muette à 10 s, réécrite sur `draws/flip`

**Bug** (session 04:31, `drawgroups-0152`) : « garde-charge manche A :
<10 s exploitables ou source absente (frames.bin/log) — pas de rejet ».
Causes : (1) `frames.bin` n'existe qu'en fin de manche ; (2) repli
`game clear` Δdraws/ΔN faux (`N`=clears, pas flips : ~150–260 au lieu
de ~1000) ; (3) seuil `span ≥ 10 s` impossible au fetch (~`t_inj`+10 s
⇒ ~5 s de fenêtre, 5,8 s max observés).

**Correctif.** Garde à ~10 s sur `draws/flip` ALIGNÉ (`counters: draws`
interpolé aux flips extrêmes de `[t_inj+5,20 ; +6,5]`) — dispo dès la
nav, `sleep 10`. Centre `CHARGE_DPF=1083` ±15 % = [921, 1245] (25
manches archivées à cet instant : 1000–1167 ; plein fenêtre 905–1071,
recouvre BAS/HAUT : divergence grossière seulement). Post-manche (log
complet) : plein fenêtre + `draws/image` tardif vs `CHARGE_BAND` ±10 %
⇒ `charge-post-reject.txt` ⇒ verdict équité invalide, jamais d'abort.
Test : `test_xbox_fair_charge_guard.sh` (47 cas, aucun run).
