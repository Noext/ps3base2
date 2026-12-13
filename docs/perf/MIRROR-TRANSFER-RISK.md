# MIRROR-TRANSFER-RISK — Harbor/RADV → Xbox D3D12

`mirror-lite-hist-0452` (`e9844786…`) : −8,15 µs/draw sur Harbor/RADV
(−7,7 à −8,5 ms/image). Sur Xbox/D3D12, chaque poste peut être absent
ou absorbé par le driver. Lire `mirrorlite:` (/5000 draws) avant le
verdict `≥3 vb` ; Δ Xbox vs −8,15 attendu = juge final.

1. **Sondes gatées** (`_PROBES`) : déjà inactives sur la base ⇒ gain
   nul. `candidates≈draws` le dit.
2. **`be[44]` fixe** (`_BE`) : `vector` déjà bon marché (MSVC) ⇒ gain
   nul. Aucun compteur : résidu Δ µs/draw.
3. **Clé BG hachée** (`_BGKEY`) : vues/`ring` volatils ⇒ zéro match.
   `hash_hit_pct`, `memo_hits`.
4. **StageU sans zero-fill** (`_STAGEU`) : aucun trou, ou `stageu`
   jamais le poste. Résidu Δ + colonne `stageu` timeline.

| Symptôme | Cause probable | Action |
|---|---|---|
| `hash_hit_pct` faible | Clé BG qui ne matche pas | Chercher la volatilité ; `_BGKEY=0` témoin |
| `candidates ≪ draws` | Branche partielle, switch coupé | Vérifier `PS3BASE_MIRROR_LITE*`, par lot |
| `memo_hits≈0`, hits OK | Cache invalidé (génération) | Tracer les clears |
| Δ µs/draw≈0, compteurs verts | Gain Harbor absent sur D3D12 | Abandonner ce levier |
| µs/draw↓, Δ draw≈0 | Temps déplacé flush/submit | Lire `stageu`/`submit` ; `ringmap` |
| µs/draw≈A | Kill-switch, branche non prise | Vérifier env + build-id B |

Δ≈0 avec compteurs verts ⇒ ne pas insister : passer à `ringmap`, puis
`frustumcull`. Un seul compteur rouge ⇒ corriger ce lot, retester une fois.
