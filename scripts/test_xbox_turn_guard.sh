#!/usr/bin/env bash
# test_xbox_turn_guard.sh — tests synthétiques du garde de tour console.
# Journaux synthétiques dans un répertoire temporaire durable
# (/root/Dev/ps3/xbox-proof/.turn-guard-test-$$, purgé en trap EXIT).
# Aucune console, aucun SMB, aucun http.server. Tous les cas doivent passer.
# Règle (docs/perf/TURN-RULES.md) : OK UNIQUEMENT si console libre
# >= 300 s depuis le dernier free, quel que soit le détenteur
# (lego/forge/gta). L'ancien cas « autre équipe ⇒ OK immédiat » est
# supprimé. Aucun override, aucun retry.
set -uo pipefail
export LC_ALL=C

HERE=$(cd "$(dirname "$0")" && pwd)
GUARD="$HERE/xbox-turn-guard.sh"
TMPBASE="/root/Dev/ps3/xbox-proof/.turn-guard-test-$$"
mkdir -p "$TMPBASE"
cleanup_tmp() { rm -rf "$TMPBASE"; }
trap cleanup_tmp EXIT

FAILS=0; CASES=0
pass() { CASES=$((CASES+1)); printf 'ok %s - %s\n' "$CASES" "$1"; }
fail() { CASES=$((CASES+1)); FAILS=$((FAILS+1)); printf 'FAIL %s - %s\n' "$CASES" "$1" >&2; }

# now figé pour les tests : 2026-12-12T22:30:00+01:00
NOW_EPOCH=$(date -d "2026-12-12T22:30:00+01:00" +%s)

# run_case <nom> <journal> <owner> <attendu:0|2> [override_contenu|__none__]
#   L'override éventuel est placé à côté du journal : il ne doit JAMAIS
#   être lu ni consommé (le mécanisme est supprimé) ; un refus reste refus.
run_case() {
    local nom="$1" journal="$2" owner="$3" want="$4" ov="${5:-__none__}"
    local dir="$TMPBASE/case-$CASES-$RANDOM"
    mkdir -p "$dir"
    local lock="$dir/console.lock" events="$dir/console-events.log" ovfile="$dir/console-turn-override"
    cp -- "$journal" "$lock"
    : > "$events"
    if [ "$ov" != "__none__" ]; then printf '%s' "$ov" > "$ovfile"; fi
    local out rc=0
    out=$(TURN_LOCK_FILE="$lock" TURN_EVENTS_FILE="$events" \
          TURN_NOW_EPOCH="$NOW_EPOCH" \
          bash -c '. "$1"; shift; turn_guard_check "$@"' _ "$GUARD" "$owner" 2>&1) || rc=$?
    if [ "$rc" = "$want" ]; then
        pass "$nom (exit=$rc)"
    else
        fail "$nom (exit=$rc attendu=$want) sortie: $out"
    fi
    # refus : console.lock inchangé, trace dans events
    if [ "$want" = 2 ]; then
        if cmp -s "$journal" "$lock"; then :; else fail "$nom : console.lock modifié sur refus"; fi
        if [ -s "$events" ]; then :; else fail "$nom : refus non tracé dans events"; fi
    fi
    # override : jamais consommé ni même lu comme levée de refus
    if [ "$ov" != "__none__" ]; then
        if [ -f "$ovfile" ] && [ ! -f "${ovfile}.used" ]; then :; else fail "$nom : fichier override consommé (.used) — mécanisme à supprimer"; fi
    fi
    LAST_OUT="$out"
}

LAST_OUT=""
j() { local n="$1"; printf '%s' "$TMPBASE/$n.journal"; }

# 1 journal vide : refus fail-closed des deux owners
: > "$(j empty)"
run_case "journal vide, owner=gta refusé" "$(j empty)" gta 2
run_case "journal vide, owner=lego refusé" "$(j empty)" lego 2

# 2 free(lego) FRAIS (il y a 120 s) : refusé pour TOUS (<300 s), quel que
# soit le détenteur — l'autre équipe a 5 min pour prendre.
cat > "$(j freelego_fresh)" <<'EOF'
lego 2026-12-12T22:27:00+01:00
free 2026-12-12T22:28:00+01:00 (lego 2026-12-12T22:27:00+01:00)
EOF
run_case "free(lego) frais : gta refusé (<300 s, quel que soit le détenteur)" "$(j freelego_fresh)" gta 2
run_case "free(lego) frais : lego refusé (<300 s)" "$(j freelego_fresh)" lego 2

# 3 free(gta) FRAIS (il y a 120 s) : refusé pour TOUS (<300 s)
cat > "$(j freegta_fresh)" <<'EOF'
gta 2026-12-12T22:20:00+01:00
free 2026-12-12T22:28:00+01:00 (gta 2026-12-12T22:20:00+01:00)
EOF
run_case "free(gta) frais : lego refusé (<300 s)" "$(j freegta_fresh)" lego 2
run_case "free(gta) frais : gta refusé (<300 s)" "$(j freegta_fresh)" gta 2

# 4 libre >5 min (free gta ancien, 45 min) : permis pour tous (>=300 s)
cat > "$(j freegta_old)" <<'EOF'
gta 2026-12-12T21:40:00+01:00
free 2026-12-12T21:45:00+01:00 (gta 2026-12-12T21:40:00+01:00)
EOF
run_case "libre >5 min (free gta ancien) : gta permis (>=300 s)" "$(j freegta_old)" gta 0
run_case "libre >5 min (free gta ancien) : lego permis (>=300 s)" "$(j freegta_old)" lego 0

# 5 borne : free il y a exactement 299 s refusé, 300 s permis — pour les
# deux owners, quel que soit le détenteur précédent (lego ici).
cat > "$(j freelego_299)" <<'EOF'
lego 2026-12-12T22:24:00+01:00
free 2026-12-12T22:25:01+01:00 (lego 2026-12-12T22:24:00+01:00)
EOF
run_case "libre 299 s après free lego : lego refusé (<300 s)" "$(j freelego_299)" lego 2
run_case "libre 299 s après free lego : gta refusé (<300 s)" "$(j freelego_299)" gta 2
cat > "$(j freelego_300)" <<'EOF'
lego 2026-12-12T22:24:00+01:00
free 2026-12-12T22:25:00+01:00 (lego 2026-12-12T22:24:00+01:00)
EOF
run_case "libre 300 s après free lego : lego permis (>=300 s)" "$(j freelego_300)" lego 0
run_case "libre 300 s après free lego : gta permis (>=300 s)" "$(j freelego_300)" gta 0

# 5b borne forge/gta : 299 s refusé, 300 s permis (quel que soit le détenteur)
cat > "$(j freeforge_299)" <<'EOF'
forge run-123 2026-12-12T22:24:00+01:00
free 2026-12-12T22:25:01+01:00 (forge run-123)
EOF
run_case "libre 299 s après free forge : gta refusé (<300 s)" "$(j freeforge_299)" gta 2
run_case "libre 299 s après free forge : lego refusé (<300 s)" "$(j freeforge_299)" lego 2
cat > "$(j freeforge_300)" <<'EOF'
forge run-123 2026-12-12T22:24:00+01:00
free 2026-12-12T22:25:00+01:00 (forge run-123)
EOF
run_case "libre 300 s après free forge : gta permis (>=300 s)" "$(j freeforge_300)" gta 0
cat > "$(j freegta_300)" <<'EOF'
gta 2026-12-12T22:24:00+01:00
free 2026-12-12T22:25:00+01:00 (gta 2026-12-12T22:24:00+01:00)
EOF
run_case "libre 300 s après free gta : gta permis (>=300 s)" "$(j freegta_300)" gta 0
run_case "libre 300 s après free gta : lego permis (>=300 s)" "$(j freegta_300)" lego 0

# 6 free(forge) FRAIS : refusé pour les deux owners (<300 s)
cat > "$(j freeforge_fresh)" <<'EOF'
forge run-123 2026-12-12T22:26:00+01:00
free 2026-12-12T22:28:00+01:00 (forge run-123)
EOF
run_case "free(forge) frais : gta refusé (<300 s)" "$(j freeforge_fresh)" gta 2
run_case "free(forge) frais : lego refusé (<300 s)" "$(j freeforge_fresh)" lego 2

# 7 free nu FRAIS après prise lego (sans parenthèse) : refusé pour tous (<300 s)
cat > "$(j freelegonaked_fresh)" <<'EOF'
lego 2026-12-12T22:27:00+01:00
free 2026-12-12T22:28:00+01:00
EOF
run_case "free nu lego frais : gta refusé (<300 s)" "$(j freelegonaked_fresh)" gta 2
run_case "free nu lego frais : lego refusé (<300 s)" "$(j freelegonaked_fresh)" lego 2

# 8 ligne gta sans free (console non rendue) : refus des deux owners
cat > "$(j gtaopen)" <<'EOF'
free 2026-12-12T21:53:43+01:00 (lego x)
gta 2026-12-12T22:10:00+01:00 pid=999
EOF
run_case "gta sans free : gta refusé" "$(j gtaopen)" gta 2
run_case "gta sans free : lego refusé" "$(j gtaopen)" lego 2

# 9 commentaires et lignes vides intercalés (ignorés), free lego FRAIS
cat > "$(j comments)" <<'EOF'
# reconstruction
lego 2026-12-12T22:27:00+01:00

# free rendu
free 2026-12-12T22:28:00+01:00 (lego 2026-12-12T22:27:00+01:00)
# commentaire final

EOF
run_case "commentaires intercalés : gta refusé (<300 s)" "$(j comments)" gta 2
run_case "commentaires intercalés : lego refusé (<300 s)" "$(j comments)" lego 2

# 10 override présent : IGNORÉ, jamais consommé, refus définitif
run_case "override gta présent mais ignoré : gta refusé après free gta frais" "$(j freegta_fresh)" gta 2 "owner=gta date=2026-12-12T22:29:00+01:00"
run_case "override lego présent mais ignoré : lego refusé après free lego frais" "$(j freelego_fresh)" lego 2 "owner=lego date=2026-12-12T22:29:00+01:00"

# 11 format réel : free <ISO> (gta <agent> pid=<pid>) parenthèse prioritaire, FRAIS
cat > "$(j freegtapar)" <<'EOF'
forge run-999 2026-12-12T22:20:00+01:00
fair-ab 2026-12-12T22:27:00+01:00 pid=3463349 ordre=BA
free 2026-12-12T22:28:00+01:00 (gta fair-ab pid=3463349)
EOF
run_case "free (gta fair-ab pid=…) frais : gta refusé (<300 s)" "$(j freegtapar)" gta 2
run_case "free (gta fair-ab pid=…) frais : lego refusé (<300 s)" "$(j freegtapar)" lego 2

# 12 free(lego) -> forge -> free(forge) FRAIS : refusé pour tous (<300 s
# depuis le DERNIER free, celui de forge) — pas d'OK immédiat.
cat > "$(j legothenforge)" <<'EOF'
lego 2026-12-12T22:24:00+01:00
free 2026-12-12T22:25:00+01:00 (lego lego-session pid=111)
forge run-1797111957137985191-270318 2026-12-12T22:26:00+01:00
free 2026-12-12T22:28:00+01:00 (forge run-1797111957137985191-270318)
EOF
run_case "free(lego) -> forge -> free(forge) frais : gta refusé (<300 s)" "$(j legothenforge)" gta 2
run_case "free(lego) -> forge -> free(forge) frais : lego refusé (<300 s)" "$(j legothenforge)" lego 2

# 13 dry-run : verdict sans rien prendre ni laisser de trace (exit 0/2 selon tour)
dry_case() {
    local nom="$1" journal="$2" owner="$3" want="$4"
    local dir="$TMPBASE/dry-$CASES-$RANDOM"; mkdir -p "$dir"
    local lock="$dir/console.lock" events="$dir/console-events.log" ovfile="$dir/console-turn-override"
    cp -- "$journal" "$lock"; : > "$events"
    printf 'owner=%s date=2026-12-12T22:29:00+01:00' "$owner" > "$ovfile"
    local out rc=0
    out=$(TURN_LOCK_FILE="$lock" TURN_EVENTS_FILE="$events" \
          TURN_NOW_EPOCH="$NOW_EPOCH" TURN_DRY=1 \
          bash -c '. "$1"; turn_guard_check "$2" --dry-run' _ "$GUARD" "$owner" 2>&1) || rc=$?
    if [ "$rc" = "$want" ]; then pass "$nom (exit=$rc)"; else fail "$nom (exit=$rc attendu=$want) sortie: $out"; fi
    case "$out" in *"tour dry-run"*) : ;; *) fail "$nom : sortie dry-run absente: $out" ;; esac
    if [ -f "$ovfile" ] && [ ! -f "${ovfile}.used" ]; then :; else fail "$nom : override consommé en dry-run"; fi
    if [ ! -s "$events" ]; then :; else fail "$nom : dry-run a tracé dans events"; fi
    if cmp -s "$journal" "$lock"; then :; else fail "$nom : console.lock modifié en dry-run"; fi
}
dry_case "dry-run gta après free lego frais : REFUS (<300 s)" "$(j freelego_fresh)" gta 2
dry_case "dry-run lego après free lego frais : REFUS (<300 s)" "$(j freelego_fresh)" lego 2
dry_case "dry-run gta après free gta ancien : OK (>=300 s)" "$(j freegta_old)" gta 0
dry_case "dry-run journal vide : REFUS (console non rendue)" "$(j empty)" gta 2

# 14 libellés d'état : refus <300 s, OK >=300 s, console non rendue
label_case() { # <nom> <journal> <owner> <attendu:0|2> <fragment attendu dans la sortie>
    local nom="$1" journal="$2" owner="$3" want="$4" frag="$5"
    local dir="$TMPBASE/label-$CASES-$RANDOM"; mkdir -p "$dir"
    local lock="$dir/console.lock" events="$dir/console-events.log"
    cp -- "$journal" "$lock"; : > "$events"
    local out rc=0
    out=$(TURN_LOCK_FILE="$lock" TURN_EVENTS_FILE="$events" \
          TURN_NOW_EPOCH="$NOW_EPOCH" TURN_DRY=1 \
          bash -c '. "$1"; turn_guard_check "$2" --dry-run' _ "$GUARD" "$owner" 2>&1) || rc=$?
    if [ "$rc" != "$want" ]; then fail "$nom (exit=$rc attendu=$want) sortie: $out"; return; fi
    case "$out" in
        *"$frag"*) pass "$nom (sortie contient '$frag')" ;;
        *) fail "$nom : fragment '$frag' absent, sortie: $out" ;;
    esac
}
label_case "libellé refus <300 s"     "$(j freelego_299)"   gta  2 "tour: libre depuis 299s (<300)"
label_case "libellé OK >=300 s"       "$(j freelego_300)"   gta  0 "tour: OK (>=300 s)"
label_case "libellé console non rendue" "$(j gtaopen)"     gta  2 "tour: console non rendue"
label_case "libellé refus free forge frais" "$(j freeforge_fresh)" lego 2 "tour: libre depuis 120s (<300)"

echo "---"
echo "résultat: $((CASES-FAILS))/$CASES cas OK"
[ "$FAILS" = 0 ] || exit 1
echo "TOUS LES CAS PASSENT"
