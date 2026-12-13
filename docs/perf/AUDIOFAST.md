# AUDIOFAST — le son reste, seule la cadence de sortie change

**Blocage.** Rien n'attend dans notre code : `write()` (`cellAudio.cpp:188`) ne
patiente jamais, il jette quand le tampon est plein (`:194`). Le verrou `g_lock`
(mixeur `:453`, `cellAudioAddData` `:817`) n'explique rien : le bras audio-off
mixe autant (1876 blocs/5 s) avec le même verrou. Le coût est **la sortie** :
187,5 écritures/s de 256 frames en WASAPI partagé avec `AUTOCONVERTPCM|SRC`
(`:149`), donc un rééchantillonneur audiodg par écriture.

**Changement.** `GetMixFormat` est déjà 48 kHz f32 stéréo → `Initialize` sans
conversion, préremplissage 3072 frames, puis **1024 frames (47/s)** servies
depuis une file de 8 périodes. Grille 5,333 ms, échantillons et ordre intacts.
`GOWA_AUDIOFAST=0` ou un endpoint d'un autre format = ancien chemin octet pour
octet (256 frames/écriture, SRC).

**Risque.** Device engorgé : jusqu'à 42 ms en file (latence, pas de perte),
au-delà une période jetée et journalisée.

**Critère.** p50 ≤ 37 ms avec le son audible, ≥60 ms/min ≤ 5 ; sinon rejeté.
