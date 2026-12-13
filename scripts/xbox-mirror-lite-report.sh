#!/usr/bin/env bash
# Rapport mirror-lite en une commande (page unique, lecture seule).
#
# Usage : xbox-mirror-lite-report.sh SESSION [--reference-load N]
#         [--out FICHIER] [--dry-run] [SESSION2 ...]
# SESSION : dossier de session (A1/B1/B2/A2 ou A/B). Sans --out, le
# rapport est écrit dans <SESSION>/mirror-lite-report.txt et affiché.
# Enchaîne : xbox-verdict-all.py, xbox-mirror-verify.py --pixels
# (compteurs `mirrorlite:`), xbox-ms-per-draw.py,
# xbox-load-adjusted.py --reference-load 1000, xbox-capture-diff.py.
# Robuste : dossier incomplet, compteurs absents ou captures manquantes
# donnent `n/a (raison)` explicite, jamais de traceback. Codes retour
# des outils sources conservés en note, jamais propagés en échec.
# Exit : 0 rapport produit (ou dossier absent signalé sans traceback) ;
# 2 usage.
set -uo pipefail
export LC_ALL=C

usage() {
    awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
}

OUT=""; DRY_RUN=0; REF_LOAD=1000; declare -a SESSIONS=()
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --out) OUT="${2:?--out attend un fichier}"; shift ;;
        --out=*) OUT="${1#--out=}" ;;
        --reference-load) REF_LOAD="${2:?--reference-load attend un nombre}"; shift ;;
        --reference-load=*) REF_LOAD="${1#--reference-load=}" ;;
        --dry-run) DRY_RUN=1 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *) SESSIONS+=("$1") ;;
    esac
    shift
done
[ "${#SESSIONS[@]}" -gt 0 ] || { echo "session requise (voir --help)" >&2; exit 2; }
case "$REF_LOAD" in
    ''|*[!0-9.]*) echo "reference-load invalide: $REF_LOAD" >&2; exit 2 ;;
esac

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
pick() { # $1=nom -> chemin résolu (même dossier, ps3base2/scripts, xbox-proof/scripts)
    local f="$1" p
    for p in "$SCRIPT_DIR/$f" \
             "$SCRIPT_DIR/../ps3base2/scripts/$f" \
             "$SCRIPT_DIR/../../ps3base2/scripts/$f" \
             "/root/Dev/ps3/xbox-proof/scripts/$f" \
             "/root/Dev/ps3/artifacts/xbox-tools/$f"; do
        [ -f "$p" ] && { printf '%s' "$p"; return 0; }
    done
    return 1
}

PY=""; command -v python3 >/dev/null 2>&1 && PY="python3"
TOOL_VERDICT=""; TOOL_MIRROR=""; TOOL_MS=""; TOOL_LOAD=""; TOOL_CAP=""
[ -n "$PY" ] && TOOL_VERDICT=$(pick xbox-verdict-all.py || true)
[ -n "$PY" ] && TOOL_MIRROR=$(pick xbox-mirror-verify.py || true)
[ -n "$PY" ] && TOOL_MS=$(pick xbox-ms-per-draw.py || true)
[ -n "$PY" ] && TOOL_LOAD=$(pick xbox-load-adjusted.py || true)
[ -n "$PY" ] && TOOL_CAP=$(pick xbox-capture-diff.py || true)

TMPDIR_ML=$(mktemp -d "${TMPDIR:-/tmp/opencode}/mirror-lite-report.XXXXXX" 2>/dev/null \
    || mktemp -d /tmp/mirror-lite-report.XXXXXX) || { echo "mktemp impossible" >&2; exit 1; }
trap 'rm -rf "$TMPDIR_ML"' EXIT

run_tool() { # $1=outil $2=log $3.. args -> rc (127 si absent, 124 si timeout)
    local tool="$1" log="$2"; shift 2
    if [ -z "$tool" ]; then : > "$log"; echo "outil introuvable" >> "$log"; return 127; fi
    timeout 600 "$PY" "$tool" "$@" > "$log" 2>&1
    return $?
}

jj() { # $1=fichier json $2=cle python -> valeur ou n/a
    "$PY" - "$1" "$2" <<'PY' 2>/dev/null || printf 'n/a'
import json, sys
try:
    d = json.load(open(sys.argv[1], encoding="utf-8-sig"))
except Exception:
    print("n/a"); sys.exit(0)
expr = sys.argv[2]
try:
    v = eval(expr, {"__builtins__": {"isinstance": isinstance, "dict": dict,
                                      "list": list}}, {"d": d})
except Exception:
    v = None
if v is None or v == "":
    print("n/a")
elif isinstance(v, bool):
    print("oui" if v else "non")
elif isinstance(v, float):
    print(("%.4f" % v).rstrip("0").rstrip(".") or "0")
else:
    print(v)
PY
}

fmt_num() { # $1=valeur $2=decimales -> formatee ou n/a
    [ -z "${1:-}" ] || [ "$1" = "None" ] || [ "$1" = "n/a" ] && { printf 'n/a'; return; }
    printf '%.*f' "$2" "$1" 2>/dev/null || printf 'n/a'
}
fmt_sgn() { # $1=valeur $2=decimales -> signee ou n/a
    [ -z "${1:-}" ] || [ "$1" = "None" ] || [ "$1" = "n/a" ] && { printf 'n/a'; return; }
    printf '%+.*f' "$2" "$1" 2>/dev/null || printf 'n/a'
}
first_line() { grep -a -m1 -E "$2" "$1" 2>/dev/null | sed -E 's/^[[:space:]]+//' || true; }

legs_of() { # $1=session $2=lettre A|B -> manches A1 A2 / B1 B2 (ou A / B)
    local s="$1" l="$2" out="" x
    for x in "${l}1" "${l}2"; do [ -d "$s/$x" ] && out="$out $x"; done
    [ -n "$out" ] && { printf '%s' "${out# }"; return; }
    [ -d "$s/$l" ] && printf '%s' "$l"
    return 0
}
first_leg() { # $1=session $2=lettre -> 1re manche presente (vide si aucune)
    local s="$1" l="$2" x
    for x in "${l}1" "${l}2" "$l"; do [ -d "$s/$x" ] && { printf '%s' "$x"; return; }; done
    printf ''
}
has_any() { # $1=session $2=regex fichiers -> oui si au moins un match
    find "$1" -maxdepth 2 -type f -regextype posix-extended -regex ".*$2" 2>/dev/null | grep -q . && echo oui || echo non
}
cap_present() { # $1=manche $2=label -> oui si capture t<label> presente
    local d="$1" lab="$2" f
    for f in "$d/$lab.png" "$d/$lab.jpg" "$d/$lab.jpeg" \
             "$d/${lab}_readback.png" "$d/${lab}.readback"; do
        [ -f "$f" ] && { echo oui; return; }
    done
    find "$d" -maxdepth 1 -type f -iname "*$lab*" 2>/dev/null | grep -q . && echo oui || echo non
}

for SESSION in "${SESSIONS[@]}"; do
    out_file="$OUT"
    [ -n "$out_file" ] || out_file="$SESSION/mirror-lite-report.txt"
    if [ "$DRY_RUN" = 1 ]; then
        echo "DRY-RUN : session=$SESSION ref=$REF_LOAD sort_fichier=$out_file"
        echo "  python3 xbox-verdict-all.py $SESSION --reference-load $REF_LOAD --json"
        echo "  python3 xbox-mirror-verify.py $SESSION --pixels --json"
        echo "  python3 xbox-ms-per-draw.py $SESSION --json"
        echo "  python3 xbox-load-adjusted.py $SESSION --reference-load $REF_LOAD --json"
        echo "  python3 xbox-capture-diff.py --a <cap-A> --b <cap-B> --json <tmp> --check"
        continue
    fi
    if [ ! -d "$SESSION" ]; then
        echo "session absente : $SESSION (aucun rapport écrit)" >&2
        continue
    fi
    session_abs=$(cd "$SESSION" && pwd)

    V_JSON="$TMPDIR_ML/verdict.json";   run_tool "$TOOL_VERDICT" "$TMPDIR_ML/verdict.log" "$session_abs" --reference-load "$REF_LOAD" --json > "$V_JSON" 2>&1; rc_v=$?
    M_JSON="$TMPDIR_ML/mirror.json";    run_tool "$TOOL_MIRROR"  "$TMPDIR_ML/mirror.log"  "$session_abs" --pixels --json > "$M_JSON" 2>&1; rc_m=$?
    S_JSON="$TMPDIR_ML/ms.json";        run_tool "$TOOL_MS"      "$TMPDIR_ML/ms.log"      "$session_abs" --json > "$S_JSON" 2>&1; rc_s=$?
    L_JSON="$TMPDIR_ML/load.json";      run_tool "$TOOL_LOAD"    "$TMPDIR_ML/load.log"    "$session_abs" --reference-load "$REF_LOAD" --json > "$L_JSON" 2>&1; rc_l=$?
    [ -s "$V_JSON" ] || cp "$TMPDIR_ML/verdict.log" "$V_JSON" 2>/dev/null || true
    [ -s "$M_JSON" ] || cp "$TMPDIR_ML/mirror.log" "$M_JSON" 2>/dev/null || true
    [ -s "$S_JSON" ] || cp "$TMPDIR_ML/ms.log" "$S_JSON" 2>/dev/null || true
    [ -s "$L_JSON" ] || cp "$TMPDIR_ML/load.log" "$L_JSON" 2>/dev/null || true
    # capture-diff direct (preuve pixel autonome, 1re paire A1/B1 ou A/B)
    leg_a=$(first_leg "$session_abs" A); leg_b=$(first_leg "$session_abs" B)
    C_JSON="$TMPDIR_ML/capture.json"; rc_c=0; cap_note=""
    if [ -z "$PY" ]; then cap_note="n/a (python3 absent)"; rc_c=127
    elif [ -z "$TOOL_CAP" ]; then cap_note="n/a (xbox-capture-diff.py introuvable)"; rc_c=127
    elif [ -z "$leg_a" ] || [ -z "$leg_b" ]; then cap_note="n/a (manche A ou B absente)"; rc_c=2
    elif [ "$(cap_present "$session_abs/$leg_a" t0)" != oui ] || [ "$(cap_present "$session_abs/$leg_b" t0)" != oui ]; then
        cap_note="n/a (capture t0 absente d'un bras)"; rc_c=2
    else
        run_tool "$TOOL_CAP" "$TMPDIR_ML/capture.log" --a "$session_abs/$leg_a" --b "$session_abs/$leg_b" --json "$C_JSON" --check > "$TMPDIR_ML/capture.stdout" 2>&1; rc_c=$?
    fi

    # ---------------- extraction (jamais d'invention : None -> n/a) ----------------
    adj_a3=$(jj "$V_JSON" "d['adj']['A']['adj_ge3'] if isinstance(d.get('adj'),dict) else None")
    adj_b3=$(jj "$V_JSON" "d['adj']['B']['adj_ge3'] if isinstance(d.get('adj'),dict) else None")
    adj_a4=$(jj "$V_JSON" "d['adj']['A']['adj_ge4'] if isinstance(d.get('adj'),dict) else None")
    adj_b4=$(jj "$V_JSON" "d['adj']['B']['adj_ge4'] if isinstance(d.get('adj'),dict) else None")
    [ "$adj_a3" = "n/a" ] && adj_a3=$(jj "$L_JSON" "d['bras']['A']['adj_ge3'] if isinstance(d.get('bras'),dict) else None")
    [ "$adj_b3" = "n/a" ] && adj_b3=$(jj "$L_JSON" "d['bras']['B']['adj_ge3'] if isinstance(d.get('bras'),dict) else None")
    [ "$adj_a4" = "n/a" ] && adj_a4=$(jj "$L_JSON" "d['bras']['A']['adj_ge4'] if isinstance(d.get('bras'),dict) else None")
    [ "$adj_b4" = "n/a" ] && adj_b4=$(jj "$L_JSON" "d['bras']['B']['adj_ge4'] if isinstance(d.get('bras'),dict) else None")
    adj_d3=$(jj "$V_JSON" "d['comparaison_adj']['delta_adj_ge3'] if isinstance(d.get('comparaison_adj'),dict) else None")
    adj_d3_ci=$(jj "$V_JSON" "d['comparaison_adj']['delta_adj_ge3_ic95'] if isinstance(d.get('comparaison_adj'),dict) else None")
    adj_d4=$(jj "$V_JSON" "d['comparaison_adj']['delta_adj_ge4'] if isinstance(d.get('comparaison_adj'),dict) else None")
    adj_d4_ci=$(jj "$V_JSON" "d['comparaison_adj']['delta_adj_ge4_ic95'] if isinstance(d.get('comparaison_adj'),dict) else None")
    v_verdict=$(jj "$V_JSON" "d.get('verdict')")
    v_base=$(jj "$V_JSON" "d.get('base')")
    v_refus=$(jj "$V_JSON" "d.get('refus')")
    charge_a=$(jj "$V_JSON" "d['charge']['A'] if isinstance(d.get('charge'),dict) else None")
    charge_b=$(jj "$V_JSON" "d['charge']['B'] if isinstance(d.get('charge'),dict) else None")
    dd_ms=$(jj "$V_JSON" "d['delta_draw']['delta'] if isinstance(d.get('delta_draw'),dict) else None")
    if [ "$dd_ms" = "n/a" ]; then dd_ms=$(jj "$S_JSON" "d['deltas']['draw_ms']['delta'] if isinstance(d.get('deltas'),dict) else None"); fi
    if [ "$dd_ms" = "n/a" ]; then dd_ms=$(jj "$L_JSON" "d['comparaison']['delta_adj_ge3'] if isinstance(d.get('comparaison'),dict) else None"); fi
    dma_us=$(jj "$M_JSON" "d['delta']['us_per_draw'] if isinstance(d.get('delta'),dict) else None")
    dma_us_ci=$(jj "$M_JSON" "d['delta']['ic95'] if isinstance(d.get('delta'),dict) else None")
    dma_us_pct=$(jj "$M_JSON" "d['delta']['us_per_draw_pct'] if isinstance(d.get('delta'),dict) else None")
    cand_a=$(jj "$M_JSON" "d['a']['candidates'] if isinstance(d.get('a'),dict) else None")
    cand_b=$(jj "$M_JSON" "d['b']['candidates'] if isinstance(d.get('b'),dict) else None")
    draws_a=$(jj "$M_JSON" "d['a']['draws'] if isinstance(d.get('a'),dict) else None")
    draws_b=$(jj "$M_JSON" "d['b']['draws'] if isinstance(d.get('b'),dict) else None")
    hash_a=$(jj "$M_JSON" "d['a']['hash_hits'] if isinstance(d.get('a'),dict) else None")
    hash_b=$(jj "$M_JSON" "d['b']['hash_hits'] if isinstance(d.get('b'),dict) else None")
    hpct_a=$(jj "$M_JSON" "d['a']['hash_hit_pct'] if isinstance(d.get('a'),dict) else None")
    hpct_b=$(jj "$M_JSON" "d['b']['hash_hit_pct'] if isinstance(d.get('b'),dict) else None")
    m_levier=$(jj "$M_JSON" "d.get('verdict_levier')")
    m_global=$(jj "$M_JSON" "d.get('verdict_global')")
    px_mirror=$(jj "$M_JSON" "d['pixels']['overall'] if isinstance(d.get('pixels'),dict) else None")
    px_direct=$(jj "$C_JSON" "d.get('overall')")
    px_verdict="$px_mirror"; [ "$px_verdict" = "n/a" ] && px_verdict="$px_direct"
    [ "$px_verdict" != "n/a" ] && [ -n "$cap_note" ] && cap_note=""
    note_mirror=$(jj "$M_JSON" "d['notes'][0] if isinstance(d.get('notes'),list) and d.get('notes') else None")
    n_a=$(jj "$V_JSON" "d['bras']['A']['dist']['n'] if isinstance(d.get('bras'),dict) else None")
    n_b=$(jj "$V_JSON" "d['bras']['B']['dist']['n'] if isinstance(d.get('bras'),dict) else None")
    has_frames=$(has_any "$session_abs" '/frames\.bin$')
    has_logs=$(has_any "$session_abs" '/(ps3base|ps3base-session|nav)\.log$')
    has_ml=$(grep -a -l -m1 'mirrorlite:' "$session_abs"/*/ps3base*.log "$session_abs"/*/nav.log 2>/dev/null | grep -q . && echo oui || echo non)
    has_caps=$(has_any "$session_abs" '/(t0|t20|t30|t60|readback)[^/]*\.(png|jpg|jpeg)$')

    # ---------------- raisons n/a explicites ----------------
    r_adj_a=""; r_adj_b=""
    if [ "$adj_a3" = "n/a" ]; then
        r_adj_a="n/a (vb ajustes absents : frames/log vb inexploitable ou bras manquant)"
        [ "$has_frames" = non ] && r_adj_a="n/a (aucun frames.bin dans la session)"
    fi
    if [ "$adj_b3" = "n/a" ]; then
        r_adj_b="n/a (vb ajustes absents : frames/log vb inexploitable ou bras manquant)"
        [ "$has_frames" = non ] && r_adj_b="n/a (aucun frames.bin dans la session)"
    fi
    [ -n "$r_adj_a" ] || [ -n "$r_adj_b" ] && r_adj="voir lignes ci-dessus" || r_adj=""
    if [ "$dma_us" = "n/a" ]; then
        r_us="n/a (compteurs mirrorlite: absents sur au moins un bras)"
        [ "$has_ml" = oui ] && r_us="n/a (Δ µs/draw non calculable : fenetres <2/bras)"
        [ "$cand_b" = "n/a" ] && [ "$has_ml" = non ] && r_us="n/a (aucune ligne mirrorlite: dans les logs)"
    else r_us=""; fi
    [ "$dd_ms" = "n/a" ] && r_draw="n/a (frames.bin absent ou fenetre marche indeterminee)" || r_draw=""
    if [ "$px_verdict" = "n/a" ]; then
        if [ -n "$cap_note" ]; then r_px="$cap_note"
        elif [ "$has_caps" = non ]; then r_px="n/a (aucune capture t0/t20/t30/t60/readback)"
        else r_px="n/a (captures non appariees ou xbox-capture-diff.py absent)"; fi
    else r_px=""; fi

    ci_txt() { # $1=json-valeur-expr deja extraite "[lo, hi]" ou n/a
        case "$1" in '[['*|*','*) printf '[%s ; %s]' "$(printf '%s' "$1" | tr -d '[]' | cut -d, -f1 | xargs)" "$(printf '%s' "$1" | tr -d '[]' | cut -d, -f2 | xargs)" ;;
        *) printf 'n/a' ;; esac
    }

    legs_txt=$(legs_of "$session_abs" A); legs_txt_b=$(legs_of "$session_abs" B)
    [ -z "$legs_txt" ] && legs_txt="absente"; [ -z "$legs_txt_b" ] && legs_txt_b="absente"

    {
        echo "# mirror-lite — verdict en une page"
        echo "session : $session_abs"
        echo "charge de reference : $REF_LOAD draws/img ; manches A=$legs_txt B=$legs_txt_b"
        echo
        echo "## Chiffres vb ajustes (a charge de reference)"
        if [ -n "$r_adj_a" ] || [ -n "$r_adj_b" ]; then
            echo "- ≥3 vb ajustes @${REF_LOAD} : A=$(fmt_num "$adj_a3" 2)%${r_adj_a:+ — $r_adj_a} ; B=$(fmt_num "$adj_b3" 2)%${r_adj_b:+ — $r_adj_b}"
            echo "- ≥4 vb ajustes @${REF_LOAD} : A=$(fmt_num "$adj_a4" 2)%${r_adj_a:+ — $r_adj_a} ; B=$(fmt_num "$adj_b4" 2)%${r_adj_b:+ — $r_adj_b}"
        else
            echo "- ≥3 vb ajustes @${REF_LOAD} : A=$(fmt_num "$adj_a3" 2)%  B=$(fmt_num "$adj_b3" 2)%  Δ=$(fmt_sgn "$adj_d3" 2) pts (IC95 $(ci_txt "$adj_d3_ci"))"
            echo "- ≥4 vb ajustes @${REF_LOAD} : A=$(fmt_num "$adj_a4" 2)%  B=$(fmt_num "$adj_b4" 2)%  Δ=$(fmt_sgn "$adj_d4" 2) pts (IC95 $(ci_txt "$adj_d4_ci"))"
        fi
        echo "- charges tardives : A=$(fmt_num "$charge_a" 0) draws/img, B=$(fmt_num "$charge_b" 0) draws/img ; n A=$(fmt_num "$n_a" 0), B=$(fmt_num "$n_b" 0) images"
        echo
        echo "## Cout (mirror-lite)"
        if [ -n "$r_us" ]; then echo "- Δ µs/draw (B−A, fenetres mirrorlite:) : $r_us"
        else echo "- Δ µs/draw (B−A, fenetres mirrorlite:) : $(fmt_sgn "$dma_us" 2) µs/draw ($(fmt_sgn "$dma_us_pct" 2) %, IC95 $(ci_txt "$dma_us_ci"))"
        fi
        if [ -n "$r_draw" ]; then echo "- Δ draw ms/image : $r_draw"
        else echo "- Δ draw ms/image : $(fmt_sgn "$dd_ms" 3) ms/image"
        fi
        echo "- candidates vs draws : A=$cand_a/$draws_a, B=$cand_b/$draws_b"
        echo "- hash_hit_pct : A=$(fmt_num "$hpct_a" 1)%, B=$(fmt_num "$hpct_b" 1)% (hits A=$hash_a, B=$hash_b)"
        echo "- verdict levier (mirror-verify) : $m_levier ; global : $m_global"
        [ "$note_mirror" != "n/a" ] && echo "- note compteurs : $note_mirror"
        echo
        echo "## Pixel"
        if [ "$px_verdict" = "n/a" ]; then echo "- verdict pixel : $r_px"
        else echo "- verdict pixel : $px_verdict (capture-diff direct ${leg_a}/${leg_b} : $px_direct$([ -n "$cap_note" ] && echo " — $cap_note"))"
        fi
        echo "- verdict vb (verdict-all, base=${v_base:-n/a}) : $v_verdict"
        [ "$v_refus" != "n/a" ] && echo "- refus vb : $v_refus"
        echo
        echo "## Conclusion (3 lignes)"
        c1="vb ajustes @${REF_LOAD}"; c2="cout"; c3="pixel/levier"
        if [ -n "$r_adj_a" ] || [ -n "$r_adj_b" ]; then
            c1="vb ajustes @${REF_LOAD} : A${r_adj_a:+ $r_adj_a}${r_adj_a:+ ;} B${r_adj_b:+ $r_adj_b}."
        else c1="vb ajustes @${REF_LOAD} : ≥3 A=$(fmt_num "$adj_a3" 2)% B=$(fmt_num "$adj_b3" 2)% (Δ $(fmt_sgn "$adj_d3" 2) pts), ≥4 A=$(fmt_num "$adj_a4" 2)% B=$(fmt_num "$adj_b4" 2)% (Δ $(fmt_sgn "$adj_d4" 2) pts) — verdict vb : $v_verdict (base ${v_base:-n/a})."
        fi
        if [ -n "$r_us" ] || [ -n "$r_draw" ]; then
            c2="cout :"
            [ -n "$r_us" ] && c2="$c2 Δ µs/draw $r_us ;"
            [ -n "$r_draw" ] && c2="$c2 Δ draw $r_draw ;"
            c2="${c2% ;}."
        else
            c2="cout : Δ µs/draw $(fmt_sgn "$dma_us" 2) µs/draw ($(fmt_sgn "$dma_us_pct" 2) %), Δ draw $(fmt_sgn "$dd_ms" 3) ms/image, hits B=$hash_b, candidates B=$cand_b/$draws_b."
        fi
        if [ "$px_verdict" = "n/a" ]; then c3="pixel : $r_px — preuve pixel non etabie, levier $m_levier."
        else c3="pixel : $px_verdict ; levier mirror-lite : $m_levier (global $m_global)."
            case "$px_verdict" in divergent) c3="$c3 DIVERGENT = rejet, a corriger avant tout gain." ;;
                identique|acceptable) c3="$c3 Preuve pixel OK." ;;
                *) c3="$c3 : $r_px." ;; esac
        fi
        echo "1. $c1"
        echo "2. $c2"
        echo "3. $c3"
        echo
        echo "## Details (codes retour sources ; 0=OK, autres notes, jamais d'echec)"
        echo "- xbox-verdict-all rc=$rc_v ; xbox-mirror-verify rc=$rc_m ; xbox-ms-per-draw rc=$rc_s ; xbox-load-adjusted rc=$rc_l ; xbox-capture-diff rc=$rc_c"
        echo "- inventaire session : frames.bin=$has_frames logs=$has_logs mirrorlite:=$has_ml captures=$has_caps"
        echo "- logs bruts temporaires supprimes a la sortie (rapport seul conserve) ; aucun run, lecture seule."
    } > "$out_file" 2>/dev/null || { echo "ecriture impossible : $out_file" >&2; continue; }
    cat "$out_file"
    echo
    echo "rapport : $out_file ($(wc -l < "$out_file" 2>/dev/null || echo ?) lignes)"
done
