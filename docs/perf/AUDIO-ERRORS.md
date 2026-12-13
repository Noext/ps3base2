# AUDIO-ERRORS — tempête d'erreurs OpenAL ?

**Verdict : non.** Aucune erreur audio dans les journaux de runs : 0
`ALC_`, `OpenAL`, `0xA001–0xA005`, et `device underruns` = 0 sur 97/324/271
relevés `audio stats`.

Le jeu embarque OpenAL Soft (`alcOpenDevice`, `ALC_INVALID_DEVICE`, codes
`0xA001–0xA005`) mais son device est le backend PS3 (`ps3audio`) : la pompe `0x102a0→0x18e618` remplit `cellAudioAddData` (256 éch. à
22050 Hz, 86 blocs/s). Le runtime ne fournit aucun OpenAL hôte, seulement
`cellAudio` (WASAPI) ; les logs montrent `WASAPI output opened`, ports ouverts,
`16/16 filled`, 187,5 périodes/s, 0 underrun. Le device est valide :
`ALC_INVALID_DEVICE` n'est pas atteint.

`0x15a5f4`/`0x159c68` sont en tête des sites **statiques** de verrou (surface,
pas fréquence) : 0 occurrence dynamique. `0x15a5f4` = table de noms
d'enums/erreurs, pas une boucle d'erreur. Un seul relevé sur 48 montre
MainThread sur `0x81D680` (t=92 s), audiops3 en usleep : attente de bloc, pas
tempête. Les gels connus sont l'AB-BA NuSound `0x95028200/0x95028300`.

**Correction runtime : aucune.** `cellAudio` renvoie déjà succès et avance
l'horloge si WASAPI échoue ; un faux device masquerait les erreurs sans changer
l'image ni le son.

**Prouver :** `pairs=` ppuprof (`0x168bd4→0x3000545c` attendu, `0x15a5f4` et
`0x159c68` absents), ou `PS3BASE_LWMUTEX_TRACE=1` filtré `addr=0x81D680`
(≤188 attentes/s, `wait_us≈11600` unimodal). L'essai `GOWA_AUDIO=0` n'a jamais
été lancé.
