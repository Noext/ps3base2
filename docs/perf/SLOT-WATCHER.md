# SLOT-WATCHER — créneau ≥300 s sans attente humaine

**Nuit** (`console.lock` 21:48–05:43) : 50 prises (GTA 18, LEGO 16, forge 15,
superviseur 1), 49 `free`, 1 ouverte. Temps fermé : GTA 113 min, LEGO 164 min,
forge 30 min. Idle 171 min. 13 gaps ≥300 s (12 GTA) ; excès
au-delà : 42 min (GTA 39), dont 29 sur l'anomalie 21:53→22:27 (forge sans
`free`). Hors anomalie ≈10 min, ≈1–2 sessions GTA (moy. 6,3 min). En règle
stricte : 6 prises GTA <300 s décalées à 300 s.

**Watcher** (one-shot, armé owner/script/tag) : sonde 5 s,
aucun verrou pendant l'attente (sinon il raflerait forge, prise à 0 s). Dès
`free` ≥300 s (`xbox-turn-guard.sh`) + `console_vraiment_libre` (fuser vide,
aucun processus, 2 relevés), il lance `xbox-session-detached.sh` : garde
revérifié, puis la session prend le `flock -n` (append-only). Verrou pris :
abandon journalisé, aucune écriture directe. Fail-closed :
horodatage illisible, journal tronqué, TTL dépassé = pas de tir.

**Non-violation** : tir seulement après 300 s réelles relues, double garde,
verrou arbitre final. Si quelqu'un a pris, dernière ligne ≠ `free` : pas de tir.

**À décider** : priorités concurrentes ; 300 s lie-t-il forge ? TTL ; file
chaînée ou one-shot ; ABBA 16 min sans surveillance ?
