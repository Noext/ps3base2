# HLE-CULL — filtre de draws côté HLE (EXPÉRIMENTAL, HORS FIDÉLITÉ)

**Pourquoi côté HLE.** Un filtre posé dans le renderer tourne en aval du PPU :
le PPU écrit déjà ses 1 060 draws et la trame monte (+7,1 ms de famine). Refuser
le draw avant l'émission arrêterait les deux étages.

**Ce qui a été trouvé.** Aucun point d'entrée HLE de draw n'existe : le titre
n'importe aucun `cellGcmSetDraw*` (0 sur 116 imports), les draws sont des
écritures inline du guest dans l'anneau. Le filtre est donc posé au walker FIFO,
après l'émission. `PS3BASE_HLE_CULL_FRACTION`, **25 cuit** (aucun environnement
sur Xbox), saute un bloc de draw sur quatre, ordre conservé.

**Ce que le run doit montrer.** `hlecull 5s: images=N skipped=K of M` :
`skipped` ≈ 25 % de M et M par image inchangé = le PPU n'a pas cessé. Si la
trame ne baisse pas (~4-5 ms attendus), l'équilibre n'est pas l'explication et
il faut chercher ailleurs.
