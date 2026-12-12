# Extrait session.log — session sonde critpath/ledger (Xbox)

Source : `/tmp/opencode/xbox-proof/probe-session-critpath-ledger/session.log` (52 lignes, 2920 o, md5 `24752bf238c7f8f89b519878b707c838`) — reproduit intégralement (≤200 lignes).

1: 13:10:20  sonde /tmp/opencode/uwp-perfdraws/probe-critpath-ledger.dll md5=b03b49c68b281a64ad50c36bfe448643 size=67831716
2: 13:10:20  référence à restaurer c36ba73beeb2ce327c031a3249c4a6ff (69076418 octets)
3: 13:10:20  verrou pris, budget 1200s jusqu'à 13:30:20
4: 13:10:21  csrf ok
5: 13:10:21  aucun Grove.exe actif
6: 13:10:23  DLL du partage: 69076418 octets md5=c36ba73beeb2ce327c031a3249c4a6ff
7: 13:10:29  sonde vérifiée sur le partage: 67831716 octets md5=b03b49c68b281a64ad50c36bfe448643
8: 13:10:29  put fps_overlay http=200
9: 13:10:31  fps_overlay déposé et relu = 3
10: 13:10:31  put vpad.txt http=200
11: 13:10:32  vpad.txt déposé et relu = ly-@0.20:62
12: 13:10:32  put ledger http=200
13: 13:10:33  ledger déposé et relu = 
14: 13:10:34  launch http=200 (aumid=local.privategrove.unif_6w2t429x7kbpe!App)
15: 13:10:34  en cours pid=6036
16: 13:10:34  nav 1 vpad http=200 schedule=cross@1:0.6
17: 13:10:47  nav 1 draws=? flips=361
18: 13:10:47  nav 2 vpad http=200 schedule=cross@1:0.8,cross@3:0.8
19: 13:10:59  nav 2 draws=20000 flips=1141
20: 13:10:59  nav 3 vpad http=200 schedule=cross@1:0.8,cross@3:0.8,cross@5:0.8
21: 13:11:11  nav 3 draws=25000 flips=1561
22: 13:11:11  nav 4 vpad http=200 schedule=cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8
23: 13:11:23  nav 4 draws=30000 flips=1681
24: 13:11:24  nav 5 vpad http=200 schedule=cross@1:0.8
25: 13:11:36  nav 5 draws=360000 flips=2041
26: 13:11:36  nav 6 vpad http=200 schedule=cross@1:0.8
27: 13:11:48  nav 6 draws=750000 flips=2401
28: 13:11:48  nav 7 vpad http=200 schedule=cross@1:0.8
29: 13:12:01  nav 7 draws=1125000 flips=2761
30: 13:12:01  monde atteint: yes (draws=1125000 flips=2761)
31: 13:12:01  put vpad.txt http=200
32: 13:12:02  vpad.txt déposé et relu = ly-@0.20:62
33: 13:12:03  capture t0 http=200 1850513 bytes
34: 13:12:34  capture t30 http=200 1304744 bytes
35: 13:13:04  capture t60 http=200 1318091 bytes
36: 13:13:04  ps3base.log 6182529 octets
37: I   0.106496 [ 3428] build: id probe-critpath-1151
38: I  49.446888 [ 2288] input: vpad file: cross at 1.00s for 0.80s
39: I  61.946914 [ 2288] input: vpad file: cross at 1.00s for 0.80s
40: I  74.197927 [ 2288] input: vpad file: cross at 1.00s for 0.80s
41: I  86.697948 [ 2288] input: vpad file: ly- at 0.20s for 62.00s
42: 13:13:04  totaux fin: draws=2790000 flips=4081
43: 13:13:04  WARNING frameprof.csv absent/vide: on garde critpath.bin + les lignes ledger du log
44: 13:13:05  critpath.bin 18281260 octets
45:  stop 200
46: 13:13:08  aucun Grove.exe restant
47: 13:13:14  c36ba73b restaurée: 69076418 octets md5=c36ba73beeb2ce327c031a3249c4a6ff
48: 13:13:14  fin de manche result=ok world=yes walk=ly-@0.20:62 probe=b03b49c68b281a64ad50c36bfe448643 csv=0
49: 13:13:14  cleanup: restauration c36ba73b (sonde lancée=1)
50: 13:13:20  c36ba73b restaurée: 69076418 octets md5=c36ba73beeb2ce327c031a3249c4a6ff
51: 13:13:20  lock released result=ok world=yes walk=ly-@0.20:62 probe=b03b49c68b281a64ad50c36bfe448643 csv=0
52: 13:13:20  fin de session result=ok world=yes walk=ly-@0.20:62 probe=b03b49c68b281a64ad50c36bfe448643 csv=0 restore=ok
