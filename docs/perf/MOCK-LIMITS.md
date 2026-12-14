# MOCK-LIMITS — ce qu'une preuve hors console peut prouver

**Pouvoir prédictif.** sha256 des flux et PPM : la **correction** de l'image, pas sa vitesse. Compteurs d'appels (`SetBindGroup`, submits) : une **réduction d'appels**, corrélée au coût FFI, muette sur le driver. Tests d'identité (memmove 200 000 cas, ringfast 10 000) : la **sémantique**. Micro-benchmark hors console : **rien** sur la console.

**Trois démentis.** (1) `SSBO` : sha256 identiques, `write_bytes −49 %`, rejeu plus rapide → console p50 **224,6 vs 41,4 ms**, 103 vs 20 µs/draw (5×). (2) « cull 25 % » `gta-86e8c6e38838` : binaire et run identiques à la base, `fraction=0` cuit → nul attribué à tort au levier. (3) `ffifast` #321 : compteurs à 0, conditionnés par une variable impossible en console → run indéterminé ; #340, six leviers, Δ inattribuable. **Un compteur n'est pas une mesure.**

**Règle d'acceptation.** Nécessaire avant un run : identité + sémantique + `features:` montrant le levier **actif**. Interdit comme argument de performance : mock, compteurs seuls, micro-benchmark. Un build n'est **candidat** que si son mécanisme ne peut pas alourdir le chemin chaud ; sinon → run d'exploration.

**Garde-fou mécanique.** `write_bytes/image` (ring + uploads) ≤ **+10 %** vs base, même run ; contrôle bloquant au dépôt (`xbox-nas-verify.py`, compteurs du rejeu).
