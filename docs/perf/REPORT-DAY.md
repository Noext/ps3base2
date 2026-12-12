# Rapport du jour — 12/12, objectif Xbox

Objectif : 30 fps verrouillés, 100 % ≤33,4 ms, 0 ≥50 ms, 2 sessions même build.

## 1. Chronologie

Découpage Xbox mené (budget, spikes ≤33,4/≥50). Sessions : bindlayout
rejeté ; chunk800/interleave rejetés ; pollless indécis ; vtxcache2 neutre.
Crash win32 vs posix découvert : témoins posix faussés par un build win32,
témoin posix validé. Sessions arrêtées pour forge/LEGO.

## 2. État chiffré

Référence 39,78 ms/img (draw 21,98 + attente 17,76) ; 2,8 % ≥50 ms.
Cible : −6,4 ms. Aucun levier prouvé à ce jour.

## 3. File et méthode

A/A d’abord, matched windows, fair protocol, 2 sessions,
restauration prouvée par md5 (`OBJECTIVE-EVIDENCE.md`).

## 4. Reste à faire demain

A/A ; timeline (`XBOX-TIMELINE-SESSION.md`) ; statememo ; pollless
(indécis) ; clearless ; etc. File : `EXEC-PLAN.md`, `STACK-PLAN.md`.

## 5. Leçons

Artefacts de fenêtre (fenêtres non appariées faussent tout) ; hygiène de
build posix + préflight ABI bloquant (`PREFLIGHT-ABI.md`) ; journal
console gardé et relisible. Aucun run ce jour : doc seule.
