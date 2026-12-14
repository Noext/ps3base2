> **Périmé : voir `BINDLESS3B.md`** (records de 256 o dans le staging unique,
> repli sans saut de draw). Conservé comme état de `bed3032a`.

# BINDLESS3-RUN — un bind group par passe

**Ce que le run doit montrer.** Au boot : `bindless3: active (layout 66 entries,
arrays 512, one bind group per pass)` ; si l'adaptateur manque une feature ou si
le smoke test échoue, `bindless: unavailable (<raison>)`, chemin actuel actif. Pendant le jeu, `appels/trame : setbg` ≈ 1–3 par image au lieu de
900 (150 la première image, le temps que la table se remplisse), `errors=0`,
aucun `DEVICE LOST`. Capture identique à la référence : comparer l'image, pas le
PPM du mock (constant).

**Gain attendu** : −2,6 ms à 900 draws (3,2 ms à 1 100), 897 `SetBindGroup`
supprimés ; `SetVertexBuffer`, `SetIndexBuffer` et `DrawIndexed` inchangés.

**Risque principal** : si l'index du record est faux (`firstInstance`, varying non
`flat`, offset décalé), un draw échantillonne la texture d'un autre objet —
visible sur capture, sans erreur de validation. Vérifier aussi que le groupe ne
se reconstruit pas à chaque image, sinon le gain disparaît.
