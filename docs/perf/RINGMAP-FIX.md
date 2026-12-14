# RINGMAP-FIX-0638b — le segment possède le ring

**Bug** (`28a08209`) : le frais était promu au milieu de `ringmap_try_write`,
après que `ring_upload`/`ring_reserve` avaient rendu `buf`/`offset` sur l'ancien
ring. Les draws référençaient un buffer non rempli, `ring_used` repartait de 0,
les offsets suivants écrasaient le segment ; les rejeux ne réparaient pas
l'appelant.

**Correction** : le segment possède le ring courant. `ring_place` ouvre et
promeut le frais AVANT de rendre `buf`/`offset` ; l'écriture directe ne touche
que la range courante (`ring_current_mismatch=0`) ; l'ancien ring est retiré,
libéré après le submit ; un ring mappé ne retourne jamais au pool.

**Preuves** (mock, 4 trames × 900 draws) : sha256 `ppm`/`reads`/`ubytes`
identiques à `76ae9448` ; `wbuf` 1→0, `write_bytes` 29 951 968→0 ;
`errors=0`, `DEVICE LOST=0`, `mapped_in_use=0`, `written_after_release=0`,
`segments=4`. Témoin `28a08209` : DIFF.

**Gain attendu** 1,5–2,5 ms côté FIFO.

**Critère** : `fifo_busy` baisse, famine monte, p50 inchangé ou meilleur ; si p50
baisse > 1,5 ms, le modèle de neutralisation est faux — réviser.
