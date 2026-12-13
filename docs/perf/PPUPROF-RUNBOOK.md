# PPUPROF-RUNBOOK — ppuprof-1900

**a) Boot.** Muet par construction : valide si `ppuprof: samples=` sort (`entries=`>0) **et** si `PS3BASE_LWMUTEX_TRACE=1` donne des `[lwmutex] wait_us=`. Sinon D.

**b) Vivant.** `samples=`>10 000 et croissant (1 kHz), `up=` croissant, `top=`/`pairs=` non vides, `dropped=` petit. Vide ou `X->X` : double instrumentation / sampler mort → D.

**c) `inv_pure=`** = % du temps dans le jeu, donc d'un cœur : **≥80 %** il tourne, **≤50 %** il attend.

**d)** `wait_us=` ≈ durée d'image (43 ms ⇒ 4 blocs de 11,6 ms) + `slept=1` → verrou ; `wait_us` petit + `inv_pure` haut → calcul.

**e)** Top 30 : `xbox-ppuprof-report.py --module-map docs/perf/FN-MAP.md --symbols …`, noms par `xbox-fn-map.py` ; jeu `0x00010200–0x006fdb5c`, liblv2 `0x30`, drivers `0x32/0x33`, audio `0x14F000–0x195000`.

**Décisions**
- **A** `inv_pure`≥80 %, `wait_us` petit, top dominé par le jeu → jeu lent.
- **B** attente + `addr=0x0081D680` (audio), `pairs=` `0x168bd4->0x3000545c`, ≈11 600 µs/bloc → verrou audio.
- **C** attente + verrou hors zone audio → verrou non identifié.
- **D** a ou b faux → refaire.

**Piège** `pairs=` est la transition *échantillon précédent→courant*, pas la pile : `prev==cur` est écarté, donc `X->X` = double instrumentation, jamais le vrai profil.
