# FREEZE — gel des scripts de session

Outil : `scripts/xbox-freeze-check.sh` (copie durable `ps3base2/scripts/`
+ `xbox-proof/scripts/`). Lecture seule, aucun run.

**Protège.** `INCIDENT-0712` : un script édité pendant son exécution a
perdu un créneau. Avant lancement, le gel prouve que les copies de
`xbox-fair-ab-session.sh` (`ff4e9d51…`) et `xbox-pixel-campaign.sh`
(`2dd40e93…`) sont inchangées depuis 300 s, md5 conformes, `bash -n`
OK (0 = gelé ; 2 = mouvant/absent ; 3 = md5 inattendu).

**Ne protège pas.** Un agent peut quand même éditer : alerte, pas
verrou. Ne remplace ni copie immuable ni md5 relu en flux.

**Consigne avant runs :** « FREEZE 10:00–11:10 — ne jamais éditer ces
scripts pendant leur exécution ; lancer une copie immuable. »

Tests : `scripts/test_xbox_freeze_check.sh` (gelé, mouvant, md5, watch).
