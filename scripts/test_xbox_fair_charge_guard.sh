#!/usr/bin/env bash
# test_xbox_fair_charge_guard.sh — fenêtre 20 s ly-@0.20:25 + garde-charge
# grossière draws/flip aligné à ~10 s (docs/perf/CHARGE-POLICY.md).
# AUCUNE console, AUCUN SMB, AUCUN http.server, aucun fichier >50 Mo :
# `bash -n`, `--dry-run`, et simulation d'un log PARTIEL à 10 s (fenêtre
# [t_inj+5,20 ; +6,5] — compteurs `counters: draws` × flips `rsx: flip`)
# qui doit produire avertissement seul (jamais de rejet) hors bande
# 1050 ±25 %, continuation sinon ; + contrôle post-manche (draws/image
# tardif = 2ᵉ moitié de la fenêtre (≥10 s sur 20 s, CHARGE-WINDOW-FIX) :
# domaine [850,1200] ⇒ ajustée @1000 (n tardif ≥100 ; fenêtre entière
# ≥300 au verdict), extrême vs CHARGE_BAND ⇒ avertissement, hors
# domaine/sans frames.bin/n tardif <100 ⇒ inajustable).
# Fichiers sous /tmp/opencode/charge-guard-test-$$.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
SCRIPT="$HERE/xbox-fair-ab-session.sh"
TMPBASE="/tmp/opencode/charge-guard-test-$$"
mkdir -p "$TMPBASE"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }
expect_rc() { if [ "$3" = "$2" ]; then pass "$1 (exit=$3)"; else fail "$1 (exit=$3 attendu=$2)"; fi; }
has() { case "$2" in *"$1"*) pass "$3" ;; *) fail "$3 — sortie: $2" ;; esac; }
hasnt() { case "$2" in *"$1"*) fail "$3 — sortie: $2" ;; *) pass "$3" ;; esac; }

# --- 1. syntaxe + fenêtre 20 s (statique) ---
bash -n "$SCRIPT" 2>"$TMPBASE/bash-n.err"; expect_rc "bash -n" 0 "$?"
[ -s "$TMPBASE/bash-n.err" ] && cat "$TMPBASE/bash-n.err" >&2 || true
grep -q "ly-@0.20:25" "$SCRIPT" && pass "défaut WALK_SCHED ly-@0.20:25" || fail "défaut ly-@0.20:25 absent"
grep -q "inj\[-1\] + 25.20" "$SCRIPT" && pass "extracteurs tronqués à +25,20" || fail "+25,20 absent"
hasnt "62.20" "$(cat "$SCRIPT")" "aucun résidu 62.20 (fenêtre 60 s)"
grep -q 'CHARGE_BAND' "$SCRIPT" && pass "CHARGE_BAND présent (post-manche)" || fail "CHARGE_BAND absent"
grep -q 'CHARGE_DPF' "$SCRIPT" && pass "CHARGE_DPF présent (garde 10 s)" || fail "CHARGE_DPF absent"
grep -q 'CHARGE HORS BANDE' "$SCRIPT" && pass "journal CHARGE HORS BANDE présent" || fail "journal CHARGE HORS BANDE absent"
grep -q 'counters/flip' "$SCRIPT" && pass "source counters/flip présente" || fail "source counters/flip absente"
hasnt "span < 10.0" "$(cat "$SCRIPT")" "ancien garde-fou span>=10 s retiré (muet à 10 s)"

# --- 2. dry-run : plan 20 s, garde draws/flip 1050 ±25 % par défaut ---
# B local factice (le pré-vol exige une source B lisible ; aucun contact).
printf 'charge-guard-b-stub' > "$TMPBASE/b.dll"
B_MD5_STUB=$(md5sum "$TMPBASE/b.dll" | cut -d' ' -f1)
out=$(env XBOX_IMMUT=0 OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run défaut" 0 "$rc"
has "ly-@0.20:25" "$out" "dry-run affiche ly-@0.20:25"
has "t_inj+5,20→t_inj+25,20" "$out" "dry-run affiche fenêtre +25,20"
has "CHARGE_DPF=1050" "$out" "dry-run affiche CHARGE_DPF=1050"
has "draws/flip" "$out" "dry-run affiche la garde draws/flip"
has "hors bande ⇒ avertissement seul" "$out" "dry-run documente l'avertissement (pas de rejet)"
has "manche poursuivie" "$out" "dry-run : manche poursuivie (jamais de rejet précoce)"

# --- 3. dry-run CHARGE_BAND=1150 : bande tardive HAUT (post-manche) ---
out=$(env XBOX_IMMUT=0 CHARGE_BAND=1150 OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run CHARGE_BAND=1150" 0 "$rc"
has "CHARGE_BAND=1150" "$out" "dry-run affiche CHARGE_BAND=1150"

# --- 4. CHARGE_DPF/BAND invalides : refus exit 2 ---
out=$(env XBOX_IMMUT=0 CHARGE_DPF=abc OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run CHARGE_DPF invalide" 2 "$rc"
has "CHARGE_DPF invalide" "$out" "refus cite CHARGE_DPF invalide"
out=$(env XBOX_IMMUT=0 CHARGE_BAND=abc OUT="$TMPBASE/out" B_MD5="$B_MD5_STUB" bash "$SCRIPT" --dry-run "$TMPBASE/b.dll" guard 2>&1); rc=$?
expect_rc "dry-run CHARGE_BAND invalide" 2 "$rc"
has "CHARGE_BAND invalide" "$out" "refus cite CHARGE_BAND invalide"

# --- 5. simulation garde-charge : log PARTIEL à 10 s ---
# Extraction des fonctions _charge_guard_eval + charge_guard_check + charge_post_check
# sur harness minimal (die reproduit la forme : exit 1 si jamais appelé ;
# restore_ref/release_lock remplacés par des marqueurs — la preuve réelle
# c36ba73b+free est le trap EXIT du script complet, inchangé et vérifié
# statiquement ci-dessous).
# Log partiel réaliste (calibré sur les manches archivées) : injection ly- à
# t=10 (fenêtre [15.20, ...]), compteurs `counters: draws` toutes les ~0,2 s,
# flips `rsx: flip` toutes les 60 images (~2,9 s) : à 10 s de fetch
# (t≈20,7), seuls 2-3 flips sont dans [15,20 ; 21,70] — l'ancien seuil
# span>=10 s sur `game clear` ne pouvait jamais passer (5,8 s max).
# draws/flip aligné visé : $2 (compteur incrémenté de draws/flip × 60/flip-line).
make_log() { # $1=chemin $2=draws/flip aligné visé (entier)
    python3 - "$1" "$2" <<'PYEOF'
import sys
path, dpf = sys.argv[1], int(sys.argv[2])
lines = ["I  10.000000 [ 1] input: vpad file: ly- at 0.20s for 25.00s"]
draws = 1000000
# compteurs avant fenêtre (base d'interpolation alignée)
t = 12.0
for _ in range(16):  # ~0,2 s pas jusqu'à ~15,2
    lines.append("I  %.6f [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % (t, draws))
    t += 0.2; draws += 5000
# flips dans la fenêtre [15.20, 21.70] : 2 flips à 17,0 et 19,9 (+60 chacun)
# compteurs alignés : draws aux temps de flip incrémentés de dpf*60 par intervalle
flip_times = [17.0, 19.9]
lines.append("I  17.000000 [ 1] rsx: flip 2981 (buffer 0) worst 33.0 ms, >50ms 0, >100ms 0")
d0 = draws
lines.append("I  19.900000 [ 1] rsx: flip 3041 (buffer 0) worst 34.0 ms, >50ms 0, >100ms 0")
d1 = d0 + dpf * 60
# compteurs dans la fenêtre (interpolation : valeur avant chaque flip + après)
lines.append("I  16.900000 [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % d0)
lines.append("I  19.800000 [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % d1)
lines.append("I  21.000000 [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % (d1 + 5000))
open(path, "w").write("\n".join(lines) + "\n")
PYEOF
}
# Log COMPLET pour le contrôle post-manche : même injection, fenêtre pleine
# 20 s (flips toutes les ~2,9 s jusqu'à 43,1 ; tardif = 2ᵉ moitié de la
# fenêtre demandée [15,20 ; 35,20], soit rel ≥10 s ⇒ t ≥25,20, via clears),
# draws/image tardif via clears (Δdraws/ΔN = draws/flip ici : N incrémente
# de 60/flip, draws de dpf*60). Source = log (pas frames.bin)
# ⇒ post-manche inajustable attendu (l'ajustement exige frames.bin) —
# sauf le cas fullfb explicite ci-dessous (frames.bin synthétique).
make_full_log() { # $1=chemin $2=draws/flip (entier)
    python3 - "$1" "$2" <<'PYEOF'
import sys
path, dpf = sys.argv[1], int(sys.argv[2])
lines = ["I  10.000000 [ 1] input: vpad file: ly- at 0.20s for 25.00s"]
draws, n = 1000000, 1000
t = 12.0
for _ in range(16):
    lines.append("I  %.6f [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % (t, draws))
    t += 0.2; draws += 5000
ft = 17.0
for k in range(10):  # flips 17,0 .. ~43,1 : tardif ≥35,20 alimenté (clears ≥35,2)
    lines.append("I  %.6f [ 1] rsx: flip %d (buffer 0) worst 33.0 ms, >50ms 0, >100ms 0" % (ft, 2981 + 60 * k))
    lines.append("I  %.6f [ 1] wgpu: counters: draws %d textures 1 views 1 pipelines 1 (created 1) frame 1 | per draw: bind_for 0 us" % (ft - 0.1, draws))
    lines.append("I  %.6f [ 1] wgpu: game clear #%d mask 0xf1 (draws %d) tgt 0x0" % (ft + 0.1, n, draws))
    ft += 2.9; n += 60; draws += dpf * 60
open(path, "w").write("\n".join(lines) + "\n")
PYEOF
}
mkdir -p "$TMPBASE/ok" "$TMPBASE/bad" "$TMPBASE/fullok" "$TMPBASE/fullbad" "$TMPBASE/fullfb" "$TMPBASE/fullsmall"
make_log "$TMPBASE/ok/ps3base.log" 1050      # conforme centre 1050 ±25 % (0 %)
make_log "$TMPBASE/bad/ps3base.log" 1400     # hors bande grossière (+33,3 % vs 1050)
make_full_log "$TMPBASE/fullok/ps3base.log" 1000   # post log-only : tardif 1000, source ≠ frames.bin
make_full_log "$TMPBASE/fullbad/ps3base.log" 1400  # post : tardif 1400 hors domaine [850,1200]
# frames.bin GFRM1 synthétique (enregistrements REC "<d12f6I" : t + draws
# en champ 13, seuls lus par le parseur post-manche) : 400 images à 1000
# draws/image dans le tardif rel ≥10 s (2ᵉ moitié, t ≥ 25,20) ⇒ branche
# ajustable. (Anciens tardifs : rel ≥20 s vide sur 20 s ; rel ≥15 s ne
# laissait que 66–98 images < seuil — CHARGE-WINDOW-FIX.md.)
python3 - "$TMPBASE/fullfb" <<'PYEOF'
import struct, sys
rdir = sys.argv[1]
REC = struct.Struct("<d12f6I")
assert REC.size == 80, REC.size
with open(rdir + "/frames.bin", "wb") as f:
    f.write(b"GFRM1" + b"\0\0\0")
    t = 26.0
    for _ in range(400):
        f.write(REC.pack(t, *([0.0] * 12), 1000, 0, 0, 0, 0, 0))
        t += 0.01
PYEOF
fb_rc=$?
[ "$fb_rc" = 0 ] && [ -s "$TMPBASE/fullfb/frames.bin" ] && pass "frames.bin synthétique généré (400 images à 1000 draws/image)" || fail "génération frames.bin synthétique échouée (rc=$fb_rc)"
make_full_log "$TMPBASE/fullfb/ps3base.log" 1000
# même structure, tardif n=50 <100 ⇒ inajustable (fenêtre entière synthétique
# ≥300 n'est pas le critère post-manche : seuil tardif = 100).
python3 - "$TMPBASE/fullsmall" <<'PYEOF'
import struct, sys
rdir = sys.argv[1]
REC = struct.Struct("<d12f6I")
with open(rdir + "/frames.bin", "wb") as f:
    f.write(b"GFRM1" + b"\0\0\0")
    t = 26.0
    for _ in range(50):
        f.write(REC.pack(t, *([0.0] * 12), 1000, 0, 0, 0, 0, 0))
        t += 0.01
PYEOF
make_full_log "$TMPBASE/fullsmall/ps3base.log" 1000

extract_guard() {
    # Extraction par bornes de FONCTION (awk) : sed '/^charge_post_check() {/'
    # attraperait l'en-tête de la ligne de commentaire de charge_guard_check
    # (« # charge_post_check ... » ne s'y prête pas, mais les fonctions
    # imbriquées de post_check referment les blocs plus tôt) — awk suit
    # les accolades au niveau 0, sûr pour les 3 fonctions.
    awk '
        /^_charge_guard_eval\(\) \{/ {w=1}
        w {print}
        w && /^\}/ {exit}
    ' "$SCRIPT" > "$TMPBASE/eval.sh"
    awk '
        /^charge_guard_check\(\) \{/ {w=1}
        w {print}
        w && /^\}/ {exit}
    ' "$SCRIPT" > "$TMPBASE/check.sh"
    ( awk '
        /^charge_post_check\(\) \{/ {w=1}
        w {print}
        w && /^\}/ {exit}
      ' "$SCRIPT" ) > "$TMPBASE/post.sh"
}
extract_guard
[ -s "$TMPBASE/eval.sh" ] && [ -s "$TMPBASE/check.sh" ] && [ -s "$TMPBASE/post.sh" ] && pass "fonctions garde-charge extraites (eval+check+post)" || fail "extraction garde-charge échouée"

run_guard() { # $1=rdir $2=log $3=dpf $4=pct : rc = 0 (avertissement/OK) ou die (1, jamais)
    bash -c '
        set -uo pipefail
        LOG="$1/session.log"; : > "$LOG"
        CHARGE_DPF="$3"; CHARGE_BAND=999; CHARGE_BAND_PCT="$4"; CHARGE_GUARD=1  # défauts script : 1050/25
        say() { printf "%s\n" "$*"; }
        alarm() { printf "ALARME: %s\n" "$*" >&2; }
        die() { printf "ABORT: %s\n" "$*"; exit 1; }
        restore_ref() { printf "RESTORED c36ba73b (simulation)\n"; return 0; }
        release_lock() { printf "free (simulation)\n"; }
        trap '\''restore_ref; release_lock'\'' EXIT
        . "$5"; . "$6"
        charge_guard_check "$1" "$2" "SIM"
    ' _ "$1" "$2" "$3" "$4" "$TMPBASE/eval.sh" "$TMPBASE/check.sh" 2>&1
}
run_post() { # $1=rdir : rc de charge_post_check (0 ajustable, 2 inajustable)
    bash -c '
        set -uo pipefail
        LOG="$1/session.log"; : > "$LOG"
        CHARGE_DPF=1050; CHARGE_BAND="${2:-999}"; CHARGE_BAND_PCT=25; CHARGE_GUARD=1
        say() { printf "%s\n" "$*"; }
        alarm() { printf "ALARME: %s\n" "$*" >&2; }
        . "$3"; . "$4"
        if [ -n "${5:-}" ]; then . "$5"; fi
        charge_post_check "$1" "SIM"
    ' _ "$1" "${2:-999}" "$TMPBASE/eval.sh" "$TMPBASE/post.sh" "$TMPBASE/check.sh" 2>&1
}

# conforme à 10 s : continuation, aucun rejet
out=$(run_guard "$TMPBASE/ok" "$TMPBASE/ok/ps3base.log" 1050 25); rc=$?
expect_rc "garde-charge conforme (1050 vs centre 1050)" 0 "$rc"
has "garde-charge manche SIM OK" "$out" "conforme journalisé OK (draws/flip)"
hasnt "CHARGE HORS BANDE" "$out" "conforme: aucun avertissement"
[ ! -s "$TMPBASE/ok/charge-early-warn.txt" ] && pass "conforme: pas de charge-early-warn.txt" || fail "conforme: charge-early-warn.txt présent"

# hors bande grossière à 10 s : avertissement seul, manche poursuivie (jamais de rejet)
out=$(run_guard "$TMPBASE/bad" "$TMPBASE/bad/ps3base.log" 1050 25); rc=$?
expect_rc "garde-charge hors bande (1400 vs 1050) poursuivie" 0 "$rc"
has "CHARGE HORS BANDE (draws/flip 1400.0,+33.3%) — avertissement, manche poursuivie" "$out" "journal explicite (avertissement, pas de rejet)"
has "manche poursuivie" "$out" "continuation explicite"
hasnt "manche rejetée" "$out" "aucun rejet précoce"
hasnt "ABORT" "$out" "aucun die/abort sur la charge à 10 s"
has "CHARGE HORS BANDE" "$(cat "$TMPBASE/bad/charge-early-warn.txt" 2>/dev/null)" "preuve durable charge-early-warn.txt"

# bande relevée vers HAUT (centre 1150 ±25 % = [863,1438]) : 1400 dans la bande ;
# log à 1150 doit passer avec centre 1150.
make_log "$TMPBASE/bad/ps3base.log" 1150
out=$(run_guard "$TMPBASE/bad" "$TMPBASE/bad/ps3base.log" 1150 25); rc=$?
expect_rc "garde-charge 1150 vs CHARGE_DPF=1150" 0 "$rc"
has "garde-charge manche SIM OK" "$out" "centre relevé 1150: conforme"

# source absente à 10 s (log sans counters/flip) : pas de rejet, continuation
: > "$TMPBASE/ok/empty.log"
out=$(run_guard "$TMPBASE/ok" "$TMPBASE/ok/empty.log" 1050 25); rc=$?
expect_rc "garde-charge source absente: continuation" 0 "$rc"
has "pas de rejet" "$out" "source absente journalisée sans rejet"

# --- 6. contrôle post-manche (log complet) ---
# frames.bin 1000 ∈ [850,1200], n tardif=400 ≥100 ⇒ ajustable, manche ajustée @1000.
out=$(run_post "$TMPBASE/fullfb"); rc=$?
expect_rc "post-manche conforme (frames.bin tardif 1000 ∈ [850,1200])" 0 "$rc"
has "charge post-manche SIM OK" "$out" "post-manche conforme journalisé (dans le domaine)"
has "manche ajustée @1000" "$out" "post-manche: manche ajustée dans le domaine"
hasnt "INAJUSTABLE" "$out" "post-manche conforme: pas d'inajustable"
[ ! -s "$TMPBASE/fullfb/charge-post-warn.txt" ] && pass "post conforme: pas de charge-post-warn.txt" || fail "post conforme: charge-post-warn.txt présent"

# même tardif 1000 mais source log (pas de frames.bin) ⇒ ajustement impossible.
out=$(run_post "$TMPBASE/fullok"); rc=$?
expect_rc "post-manche sans frames.bin (tardif 1000) inajustable" 2 "$rc"
has "CHARGE POST-MANCHE INAJUSTABLE" "$out" "post-manche sans frames.bin journalisé"
has "ajustement impossible sans frames.bin" "$out" "post-manche: ajustement impossible explicite (sans frames.bin)"
has "CHARGE POST-MANCHE INAJUSTABLE" "$(cat "$TMPBASE/fullok/charge-post-warn.txt" 2>/dev/null)" "preuve durable charge-post-warn.txt (sans frames.bin)"

out=$(run_post "$TMPBASE/fullbad"); rc=$?
expect_rc "post-manche hors domaine (1400) inajustable" 2 "$rc"
has "CHARGE POST-MANCHE HORS DOMAINE" "$out" "post-manche hors domaine journalisé"
has "ajustement impossible" "$out" "post-manche: ajustement impossible explicite"
has "CHARGE POST-MANCHE HORS DOMAINE" "$(cat "$TMPBASE/fullbad/charge-post-warn.txt" 2>/dev/null)" "preuve durable charge-post-warn.txt"

# tardif dans le domaine mais n tardif = 50 < 100 ⇒ inajustable (le seuil
# fenêtre entière ≥300 est celui du verdict équité, pas de l'ajustement).
out=$(run_post "$TMPBASE/fullsmall"); rc=$?
expect_rc "post-manche n tardif 50 < 100 inajustable" 2 "$rc"
has "< 100 images tardives" "$out" "post-manche: seuil tardif 100 journalisé"
has "CHARGE POST-MANCHE INAJUSTABLE" "$(cat "$TMPBASE/fullsmall/charge-post-warn.txt" 2>/dev/null)" "preuve durable charge-post-warn.txt (n tardif <100)"

# --- 7. équité fenêtre demandée (WINDOW-EQUITY-FIX.md) ---
# L'équité compare la fenêtre DEMANDÉE [t_inj+5,20 ; t_inj+25,20], pas le
# span observé : ≥300 images (Δflip) par manche exigées, écart de span
# signalé seulement. Rejeu du bloc verdict sur extraits synthétiques.
mkdir -p "$TMPBASE/eq/A" "$TMPBASE/eq/B"
cat > "$TMPBASE/eq/A/fair-extract.txt" <<'EOF'
t_inj=10.000000
window_start=15.200000
window_end=35.200000
window_req_s=20.0
window_span_s=14.87
win_draws=420000 win_flips=360 draws_source=counters
draws_per_flip=1166.7
device_lost=0
crash=0
EOF
cat > "$TMPBASE/eq/B/fair-extract.txt" <<'EOF'
t_inj=20.000000
window_start=25.200000
window_end=45.200000
window_req_s=20.0
window_span_s=17.92
win_draws=460000 win_flips=420 draws_source=counters
draws_per_flip=1095.2
device_lost=0
crash=0
EOF
python3 - "$SCRIPT" "$TMPBASE/eq" <<'PYEOF'
import sys
src = open(sys.argv[1], encoding="utf-8").read().splitlines(True)
pystart = pyend = None
for i, l in enumerate(src):
    if "verdict équité (inline" in l:
        start = i
    if "pystart" not in dir():
        pass
    if l.strip().startswith("if python3 -") and "FAIR_MIN_WIN_IMAGES" in l:
        pystart = i + 1
    if pystart is not None and pyend is None and l.rstrip() == "PYEOF":
        pyend = i
        break
body = "".join(src[pystart:pyend])
open(sys.argv[2] + "/equity_body.py", "w", encoding="utf-8").write(body)
PYEOF
[ -s "$TMPBASE/eq/equity_body.py" ] && pass "bloc verdict équité extrait (fenêtre demandée)" || fail "extraction bloc équité échouée"
python3 "$TMPBASE/eq/equity_body.py" "$TMPBASE/eq" 25 300 2 src md5 expect 0 > "$TMPBASE/eq/out.txt" 2>&1; eq_rc=$?
expect_rc "équité fenêtre demandée couverte (spans 14,87/17,92 s)" 0 "$eq_rc"
has "comparable" "$(cat "$TMPBASE/eq/fair-verdict.json" 2>/dev/null; cat "$TMPBASE/eq/out.txt")" "verdict comparable malgré écart de span 20,5 %"
has "span observé" "$(cat "$TMPBASE/eq/out.txt")" "écart de span signalé, non rejetant"
has "images fenêtre demandée" "$(cat "$TMPBASE/eq/out.txt")" "images fenêtre demandée affichées"
# manche <300 images dans la fenêtre demandée ⇒ invalide explicite
sed -i 's/win_flips=360/win_flips=120/' "$TMPBASE/eq/A/fair-extract.txt"
python3 "$TMPBASE/eq/equity_body.py" "$TMPBASE/eq" 25 300 2 src md5 expect 0 > "$TMPBASE/eq/out2.txt" 2>&1
has "images fenêtre demandée 120 < 300" "$(cat "$TMPBASE/eq/out2.txt")" "rejet explicite si <300 images dans la fenêtre demandée"
has "invalide" "$(cat "$TMPBASE/eq/fair-verdict.json" 2>/dev/null)" "verdict invalide si fenêtre demandée non couverte"
# copie sonde : APRÈS l'arrêt (frames.bin ne doit pas être copié avant)
awk '/^\s*pid=\$\(ours_pid\)/{s=NR} /get_session_file "\$_sf"/{g=NR} END{print s, g}' "$SCRIPT" > "$TMPBASE/order.txt"
ord_stop=$(cut -d' ' -f1 "$TMPBASE/order.txt"); ord_get=$(cut -d' ' -f2 "$TMPBASE/order.txt")
[ -n "$ord_stop" ] && [ -n "$ord_get" ] && [ "$ord_stop" -lt "$ord_get" ] && pass "sonde copiée après l'arrêt (stop Grove < copie frames.bin)" || fail "ordre arrêt/copie sonde incorrect ($ord_stop/$ord_get)"
grep -q 'relu après arrêt' "$SCRIPT" && pass "copie sonde journalisée « relu après arrêt »" || fail "journal copie après arrêt absent"
grep -q 'FAIR_MIN_WIN_IMAGES' "$SCRIPT" && pass "seuil images fenêtre présent (FAIR_MIN_WIN_IMAGES)" || fail "FAIR_MIN_WIN_IMAGES absent"
grep -q 'window_req_s' "$SCRIPT" && pass "extract écrit window_req_s (fenêtre demandée)" || fail "window_req_s absent"
# --- 8. formes inchangées (statique) ---
grep -q 'trap cleanup EXIT' "$SCRIPT" && pass "trap EXIT présent (restauration + free)" || fail "trap EXIT absent"
restore_body=$(sed -n '/^restore_ref() {/,/^}/p' "$SCRIPT")
case "$restore_body" in
    *'$REF_DLL'*'$REF_MD5'*) pass "restore_ref déploie \$REF_DLL et prouve \$REF_MD5" ;;
    *) fail "restore_ref modifié" ;;
esac
grep -q "printf 'free " "$SCRIPT" && pass "ligne free dans release_lock" || fail "ligne free absente"
grep -q 'charge-post-warn.txt' "$SCRIPT" && pass "verdict équité lit charge-post-warn.txt" || fail "invalidation post-manche absente du verdict"
grep -q 'charge-early-warn.txt' "$SCRIPT" && pass "garde précoce journalise charge-early-warn.txt (avertissement)" || fail "charge-early-warn.txt absent"
grep -q 'avertissement, manche poursuivie' "$SCRIPT" && pass "message précoce = avertissement poursuivi (jamais de rejet)" || fail "message précoce ≠ avertissement"
grep -q 'sleep 10' "$SCRIPT" && pass "délai garde 10 s (≥2 flips dans win+6.5)" || fail "délai garde absent"

echo "--- $CASES cas, $FAILS échec(s)"
[ "$FAILS" = 0 ]
