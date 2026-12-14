# CULL-FRACTION — fraction de draws retirés (EXPÉRIMENTAL, HORS FIDÉLITÉ)

**Statut : hors fidélité.** L'image change ; aucun run ne valide
l'objectif (modèle de trame seulement).

`PS3BASE_CULL_FRACTION=<0..100>` saute une **fraction** des draws de chaque
image, indépendante du contenu. En fin d'image, les `vertex_count` de tous les
draws sont recensés, une **copie des indices** est triée par sommets croissants,
et les k premiers (k/N = fraction) sont sautés à l'image suivante (le flux est
soumis draw par draw). L'ordre de soumission des draws gardés ne change pas :
on saute, on ne réordonne pas. `0` = aucun saut ; `PS3BASE_CULL_MIN_VERTS` et
`PS3BASE_CULL_MAX` inchangés.

**Tri** : N ≈ 1 100 indices, ≈ 18 µs/image (mesuré, −O2), 0,3 % de 5,7 ms
visés — négligeable, `nth_element` inutile.

**Protocole** : un run `fraction=25` contre le build `stackop` du même créneau,
en bande de contenu ; la trame doit descendre d'environ **−5,7 ms** comme le
prédit le modèle.
