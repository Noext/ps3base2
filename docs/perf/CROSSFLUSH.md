# Crossflush — 126 flushs producteurs cross-cible

**Cause.** Une passe vivante = un encoder par `PassKey`. Quand un draw
échantillonne une cible écrite par une autre passe ouverte,
`guard_sampled_before_draw` soumet le producteur avant le draw, sinon
lecture avant écriture. Sur `capture-cutscene.gta` (sonde CSV, bac) :
**42 flushs/rep × 3 = 126**, 1 flush/draw, 0 partage draw↔producteur,
14 producteurs (512²×4, 256²×8, 1280×720×2) → 1280×720.
~0,62 ms/flush soit ~7,5 µs/draw sur 10 410 — cœur du `guard` (~52 % calme).

**(a) Copie scratch.** Soumettre les partageantes du producteur (pas lui),
copier sa couleur vers un scratch, lier ce scratch. wgpu OK (copie après
les partageantes, avant le draw). Coût :
texture+vue+encoder+submit+copie 0,25–1 Mio, même ordre que le flush évité.
Prototypé (`PS3BASE_CROSSFLUSH_COPY=1`) : A/B 3 reps — `draw` +0,45 µs/draw,
`wall` +2,3 %, 0 erreur. Gain nul. Risque pixel faible si l'ordre tient.

**(b) Double buffer.** Deux images/cible. Faisable wgpu, mémoire ×2 ;
l'alternance doit suivre le producteur, pas le draw (12 cibles). Risque
moyen. Gain ≤ flush évité moins bascule.

**(c) Report consommateur.** Différer le draw à la fermeture naturelle du
producteur. Simple, mais ~700 draws de retard et ordre cassé si un draw
intermédiaire écrit la cible du consommateur. Risque élevé.

**Recommandation : aucune sûre sans preuve pixel.** Le rejeu n'émet ni PPM
ni FNV (hook absent) ; `capture_ppm` exige le jeu. Avant merge : rejeu A/B
readback FNV identique (3 reps) + campagne monde GTA. Si preuve, (a) est la
moins risquée ; gain nul ici, non mergeable.

Prototype local `perf/crossflush` (`6613a56c`), OFF, non commité.
