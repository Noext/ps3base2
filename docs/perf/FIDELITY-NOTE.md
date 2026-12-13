# FIDELITY-NOTE — fidélité PS3 et règle « un run = un changement »

**Règle de fidélité.** Le runtime ne modifie **ni le rendu ni le comportement du
jeu** : mêmes images, même son, mêmes timings. Rien de spécifique à un jeu dans
le runtime : aucun nom, aucun chemin, aucun cas particulier de titre.

**Conséquence.** Couper l'audio est une **infraction** — le jeu n'a plus de son.
Un build audio-off ne vaut que comme **diagnostic ou plafond** : il chiffre ce
que coûterait le son, il ne se livre **jamais**. Même règle pour toute option
qui change ce que le joueur voit ou entend.

**Règle de méthode.** **Un run = un changement.** Tout build qui en contient
deux est déclaré **NON INTERPRÉTABLE** : son chiffre ne peut être attribué à
aucun des deux. Il peut servir de plafond, jamais de preuve.

Cas d'école : `hostprio-3000` (#270, p50 37,5 ms) contenait priorité hôte **et**
audio-off. Le gain de 9,6 ms vient de l'**audio coupé**, pas de la priorité :
priorité seule **47,1 ms** ; priorité + `-O3` **40,5 ms** ; base vanilla
**en cours de mesure**.
