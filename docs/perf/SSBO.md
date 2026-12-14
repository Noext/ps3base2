# SSBO — uniformes par draw dans une arena indexée

**Levier.** Les quatre blocs uniforms d'un draw ne prennent plus un offset neuf du ring
(+32 768 o/draw). Ils vont dans une arena de 32 Mio en fin de ring, allouée par pas de 256 o,
avec des offsets dynamiques. Les bindings 0..3 du shader et les octets lus sont inchangés ; le
bind group ne dépend plus de l'offset, donc il est réutilisé par jeu de textures/samplers. Un
mémo du dernier bloc par binding (memcmp exact) n'écrit qu'une fois les constantes VP.
`PS3BASE_SSBO=0` rétablit l'ancien chemin octet pour octet.

**Preuve hors console** (4 trames × 900 draws, mock WebGPU) : sha256 PPM et des octets
uniformes lus identiques, flux normalisé identique, `SSBO=0` identique brut. CreateBindGroup
900 → 1 puis 0/trame ; write_bytes 29 951 968 → 15 222 552 (−49 %) ; SetBindGroup 900 = 900 ;
errors=0, device_lost=0.

**Gain attendu** 0,5–2 ms/image (899 créations de groupe en moins), pas le jalon seul.
**Reste étape 2** : textures bindless, puis multi-draw. **Risque** : offsets dynamiques mesurés
à 10,1 ms/draw sur D3D12 en 0.8.15 ; A/B console obligatoire.
