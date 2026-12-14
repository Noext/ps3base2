# SSBO — uniformes par draw dans une arena indexée

**Levier.** Les quatre blocs uniforms d'un draw ne prennent plus un offset neuf du ring
(+32 768 o/draw). Ils vont dans une arena de 32 Mio en fin de ring, allouée par pas de 256 o,
avec des offsets dynamiques. Les bindings 0..3 et les octets lus sont inchangés ; le bind group
ne dépend plus de l'offset du draw. Un mémo du dernier bloc par binding (memcmp exact) n'écrit
qu'une fois les constantes VP identiques. `PS3BASE_SSBO=0` rétablit l'ancien chemin octet pour
octet ; arena pleine ⇒ le draw repasse par le ring, jamais d'image fausse.

**Preuve hors console** (4 trames × 900 draws, mock WebGPU) : sha256 PPM et des octets
uniformes lus identiques, flux normalisé identique, `SSBO=0` identique brut, errors=0,
device_lost=0. En production (`BG_CACHE=1`, déjà forcé par l'entrée UWP) : CreateBindGroup
1 puis 0/trame des deux côtés, SetBindGroup 900 = 900, write_bytes 29 951 968 → 15 222 552
(−49 %). Sans cache : 900 → 1 création.

**Gain attendu** 0,3–1,5 ms/image (octets uniformes copiés/envoyés en moins), pas le jalon seul.
**Reste étape 2** : textures bindless, puis multi-draw.
