#!/usr/bin/env bash
# Jalon Xbox — vérifie une PAIRE de sessions contre JALON-CRITERIA.md.
# Par session : xbox-window-check.py (fenêtre exploitable),
# xbox-vb-dist.py --match-draws 10 --json (apparié ±10 %), et
# xbox-load-adjusted.py --reference-load 1000 --json (ajusté @1000) ;
# candidat = bras B (référence A), jamais de Δ sans les deux bras.
# Conditions par session : fenêtre exploitable, n ≥ 300/bras (brut et
# apparié), % ≥3 vb apparié ≤ seuil (défaut 20 % ; repli ajusté @1000 si
# l'apparié est inexploitable ; discordance apparié/ajusté = non rempli),
# ≥4 vb non dégradé (IC95 Δ B−A : borne basse ≤ 0), sources comparables.
# Verdicts : JALON ATTEINT (les deux sessions remplies), À CONFIRMER
# (une seule), NON ATTEINT (sessions valides, conditions non remplies),
# INVALIDE (fenêtre KO, n < 300, sources ≠, mesure inexploitable).
# Codes retour : 0 JALON ATTEINT ; 1 À CONFIRMER/NON ATTEINT ;
# 2 INVALIDE ou usage/IO. Lecture seule, aucun run, aucune console.
# DEVICE_LOST / pixel / restauration c36ba73b restent des attestations
# séparées au sens de JALON-CRITERIA.md (hors de cet outil).
#
# Usage : xbox-jalon-check.sh SESSION1 SESSION2 [--json]
#         [--reference-load 1000] [--match-draws 10] [--seuil-pct-ge3 20]
set -uo pipefail

usage() {
    awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
}

JSON=0; REF=1000; MATCH=10; SEUIL_ARG=20; declare -a SESSIONS=()
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --json) JSON=1 ;;
        --reference-load) REF="${2:?--reference-load attend un nombre}"; shift ;;
        --reference-load=*) REF="${1#--reference-load=}" ;;
        --match-draws) MATCH="${2:?--match-draws attend un nombre}"; shift ;;
        --match-draws=*) MATCH="${1#--match-draws=}" ;;
        --seuil-pct-ge3) SEUIL_ARG="${2:?--seuil-pct-ge3 attend un nombre}"; shift ;;
        --seuil-pct-ge3=*) SEUIL_ARG="${1#--seuil-pct-ge3=}" ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *) SESSIONS+=("$1") ;;
    esac
    shift
done
[ "${#SESSIONS[@]}" -eq 2 ] || { echo "exactement deux sessions requises (voir --help)" >&2; exit 2; }
case "$REF" in ''|*[!0-9.]*) echo "reference-load invalide: $REF" >&2; exit 2 ;; esac
case "$MATCH" in ''|*[!0-9.]*) echo "match-draws invalide: $MATCH" >&2; exit 2 ;; esac
case "$SEUIL_ARG" in ''|*[!0-9.]*) echo "seuil-pct-ge3 invalide: $SEUIL_ARG" >&2; exit 2 ;; esac
for s in "${SESSIONS[@]}"; do
    [ -d "$s" ] || { echo "session absente: $s" >&2; exit 2; }
done
S1=$(cd "${SESSIONS[0]}" && pwd); S2=$(cd "${SESSIONS[1]}" && pwd)
command -v python3 >/dev/null 2>&1 || { echo "python3 introuvable" >&2; exit 2; }
PY=python3

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
pick() { # $1=nom -> chemin résolu (même dossier, ps3base2/scripts, xbox-proof/scripts)
    local f="$1" p
    for p in "$SCRIPT_DIR/$f" \
             "$SCRIPT_DIR/../ps3base2/scripts/$f" \
             "$SCRIPT_DIR/../../ps3base2/scripts/$f" \
             "/root/Dev/ps3/xbox-proof/scripts/$f" \
             "/root/Dev/ps3/moteur/ps3base2/scripts/$f" \
             "/root/Dev/ps3/moteur/scripts/$f" \
             "/root/Dev/ps3/artifacts/xbox-tools/$f"; do
        [ -f "$p" ] && { printf '%s' "$p"; return 0; }
    done
    return 1
}
TOOL_W=$(pick xbox-window-check.py || true)
TOOL_V=$(pick xbox-vb-dist.py || true)
TOOL_L=$(pick xbox-load-adjusted.py || true)
[ -n "$TOOL_W" ] && [ -n "$TOOL_V" ] && [ -n "$TOOL_L" ] || {
    echo "outil source introuvable (xbox-window-check.py / xbox-vb-dist.py / xbox-load-adjusted.py)" >&2; exit 2; }

TMPD=$(mktemp -d "${TMPDIR:-/tmp/opencode}/jalon-check.XXXXXX" 2>/dev/null \
    || mktemp -d /tmp/jalon-check.XXXXXX) || { echo "mktemp impossible" >&2; exit 2; }
trap 'rm -rf "$TMPD"' EXIT

timeout 600 "$PY" "$TOOL_W" "$S1" --json >"$TMPD/w1.json" 2>"$TMPD/w1.log"; RCW1=$?
timeout 600 "$PY" "$TOOL_V" "$S1" --match-draws "$MATCH" --json >"$TMPD/v1.json" 2>"$TMPD/v1.log"; RCV1=$?
timeout 600 "$PY" "$TOOL_L" "$S1" --reference-load "$REF" --json >"$TMPD/l1.json" 2>"$TMPD/l1.log"; RCL1=$?
timeout 600 "$PY" "$TOOL_W" "$S2" --json >"$TMPD/w2.json" 2>"$TMPD/w2.log"; RCW2=$?
timeout 600 "$PY" "$TOOL_V" "$S2" --match-draws "$MATCH" --json >"$TMPD/v2.json" 2>"$TMPD/v2.log"; RCV2=$?
timeout 600 "$PY" "$TOOL_L" "$S2" --reference-load "$REF" --json >"$TMPD/l2.json" 2>"$TMPD/l2.log"; RCL2=$?

"$PY" - "$S1" "$S2" "$TMPD" "$RCW1" "$RCV1" "$RCL1" "$RCW2" "$RCV2" "$RCL2" "$JSON" "$REF" "$MATCH" "$SEUIL_ARG" <<'PYEOF'
import json
import os
import sys

NA = "n/a"
MIN_N = 300


def _seuil(v):
    try:
        f = float(v)
    except Exception:
        return 20.0
    return f if 0 <= f <= 100 else 20.0


def lj(path):
    try:
        with open(path, encoding="utf-8-sig") as fh:
            return json.load(fh)
    except Exception:
        return None


def dig(d, *ks):
    cur = d
    for k in ks:
        if not isinstance(cur, dict):
            return None
        cur = cur.get(k)
    return cur


def isnum(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def f1(v):
    return NA if not isnum(v) else "%.1f%%" % v


def f0(v):
    return NA if not isnum(v) else "%g" % v


def fi(v):
    return NA if not isnum(v) else "%d" % int(v)


def fic(ic):
    if (not isinstance(ic, (list, tuple)) or len(ic) != 2
            or not isnum(ic[0]) or not isnum(ic[1])):
        return NA
    return "[%+.1f ; %+.1f] pts" % (ic[0], ic[1])


def src_ok(a, b):
    """Comparabilité de sources (règle des outils vb) : les deux exactes,
    ou même source_id non mixte."""
    if not isinstance(a, dict) or not isinstance(b, dict):
        return False
    if a.get("exact") and b.get("exact"):
        return True
    sa, sb = a.get("source_id"), b.get("source_id")
    return bool(sa) and sa == sb and not str(sa).startswith("mixte")


def arm_present(bras, arm):
    e = bras.get(arm) if isinstance(bras, dict) else None
    d = e.get("dist") if isinstance(e, dict) else None
    return bool(d) and bool(d.get("n"))


def eval_session(label, path, wj, vj, ldj, rcw, rcv, rcl, seuil=20.0):
    s = {"session": label, "path": path, "valide": True, "bonne": False,
         "raisons": [], "fenetre_ok": None, "candidat": None,
         "reference": None, "primaire": None, "discordance": False,
         "degrade_ge4": None, "n_brut": {}, "n_apparie": {},
         "pct_ge3": {}, "pct_ge4": {}, "delta_ge4_ic95": {}, "source": None}

    def invalide(r):
        s["valide"] = False
        s["raisons"].append(r)

    # fenêtre exigible avant tout chiffre (xbox-window-check)
    if wj is None:
        s["fenetre_ok"] = False
        invalide("fenêtre illisible (xbox-window-check rc=%s)" % rcw)
    else:
        s["fenetre_ok"] = bool(wj.get("exploitable"))
        if not s["fenetre_ok"]:
            invalide("fenêtre non exploitable (xbox-window-check)")

    bras_v = dig(vj, "bras") or {}
    bras_l = dig(ldj, "bras") or {}

    # candidat B, référence A (repli A signalé : alors Δ impossible)
    if arm_present(bras_v, "B") or arm_present(bras_l, "B"):
        cand, ref = "B", "A"
    elif arm_present(bras_v, "A") or arm_present(bras_l, "A"):
        cand, ref = "A", "B"
    else:
        invalide("aucun bras exploitable (ni A ni B : "
                 "xbox-vb-dist/xbox-load-adjusted sans distribution)")
        return s
    s["candidat"], s["reference"] = cand, ref
    if ref not in bras_v and ref not in bras_l:
        invalide("bras de référence %s absent : Δ impossible" % ref)

    def src_of(arm):
        e = bras_v.get(arm)
        if isinstance(e, dict) and e.get("source_id") is not None:
            return {"source_id": e.get("source_id"),
                    "exact": bool(e.get("exact"))}
        e = bras_l.get(arm)
        if isinstance(e, dict):
            return {"source_id": e.get("source"),
                    "exact": bool(e.get("exact"))}
        return None

    sa, sb = src_of("A"), src_of("B")
    s["source"] = src_of(cand)
    if sa is not None and sb is not None and not src_ok(sa, sb):
        invalide("sources ≠ A=%s (exact=%s) vs B=%s (exact=%s)"
                 % (sa.get("source_id"), sa.get("exact"),
                    sb.get("source_id"), sb.get("exact")))

    # effectifs bruts par bras (vb-dist, repli load-adjusted)
    for arm in ("A", "B"):
        nb = dig(bras_v, arm, "dist", "n")
        if not isnum(nb):
            nb = dig(bras_l, arm, "n")
        s["n_brut"][arm] = nb if isnum(nb) else None
        if arm in bras_v or arm in bras_l:
            if not isnum(nb) or nb < MIN_N:
                invalide("n brut %s=%s < %d" % (arm, fi(nb), MIN_N))

    # ---- apparié (xbox-vb-dist --match-draws) ----
    m = dig(vj, "appariement_draws") or {}
    marms = m.get("arms") if isinstance(m, dict) else None

    def mdist(arm):
        e = marms.get(arm) if isinstance(marms, dict) else None
        return e.get("dist") if isinstance(e, dict) else None

    for arm in ("A", "B"):
        md = mdist(arm)
        kn = md.get("n") if isinstance(md, dict) else None
        s["n_apparie"][arm] = kn if isnum(kn) else None
    mic = dig(m, "diff_ge4", "ic95_pct") if cand == "B" else None
    m_raisons = []
    if vj is None:
        m_raisons.append("xbox-vb-dist illisible (rc=%s)" % rcv)
    elif not isinstance(marms, dict) or cand not in marms or ref not in marms:
        m_raisons.append("apparié absent (pas de paire A/B)")
    elif m.get("verdict") == "non concluant (charge non comparable)":
        m_raisons.append("apparié non concluant : %s"
                         % (m.get("raison") or "couverture < 50 %"))
    else:
        for arm in (cand, ref):
            kn = s["n_apparie"].get(arm)
            if not isnum(kn) or kn < MIN_N:
                m_raisons.append("n apparié %s=%s < %d" % (arm, fi(kn), MIN_N))
        if not isinstance(mic, (list, tuple)):
            m_raisons.append("Δ≥4 apparié indisponible (IC95 absent)")
    m_ok = not m_raisons

    # ---- ajusté (xbox-load-adjusted --reference-load) ----
    aic = dig(ldj, "comparaison", "delta_adj_ge4_ic95") if cand == "B" else None
    a_raisons = []

    def badj(arm, key):
        return dig(bras_l, arm, key)

    if ldj is None:
        a_raisons.append("xbox-load-adjusted illisible (rc=%s)" % rcl)
    elif cand not in bras_l or ref not in bras_l:
        a_raisons.append("ajusté absent (pas de paire A/B)")
    else:
        for arm in (cand, ref):
            if not isnum(badj(arm, "adj_ge3")):
                a_raisons.append("ajusté %s indisponible (pente/charge)" % arm)
            nv = badj(arm, "n")
            if not isnum(nv) or nv < MIN_N:
                a_raisons.append("n ajusté %s=%s < %d" % (arm, fi(nv), MIN_N))
        if not isinstance(aic, (list, tuple)):
            a_raisons.append("Δ≥4 ajusté indisponible (IC95 absent)")
    a_ok = not a_raisons

    # ---- les deux chiffres ≥3 vb / ≥4 vb (candidat) ----
    md_c = mdist(cand)
    s["pct_ge3"] = {
        "brut": dig(bras_v, cand, "dist", "ge3vb", "pct"),
        "apparie": dig(md_c, "ge3vb", "pct") if isinstance(md_c, dict) else None,
        "ajuste": badj(cand, "adj_ge3")}
    s["pct_ge4"] = {
        "brut": dig(bras_v, cand, "dist", "ge4vb", "pct"),
        "apparie": dig(md_c, "ge4vb", "pct") if isinstance(md_c, dict) else None,
        "ajuste": badj(cand, "adj_ge4")}
    if not isnum(s["pct_ge3"]["brut"]):
        s["pct_ge3"]["brut"] = badj(cand, "pct_ge3_brut")
    if not isnum(s["pct_ge4"]["brut"]):
        s["pct_ge4"]["brut"] = badj(cand, "pct_ge4_brut")
    s["delta_ge4_ic95"] = {
        "apparie": list(mic) if isinstance(mic, (list, tuple)) else None,
        "ajuste": list(aic) if isinstance(aic, (list, tuple)) else None}

    # ---- métrique primaire : apparié, repli ajusté ----
    if m_ok:
        s["primaire"] = "apparie"
        p3, dic = s["pct_ge3"]["apparie"], mic
    elif a_ok:
        s["primaire"] = "ajuste"
        p3, dic = s["pct_ge3"]["ajuste"], aic
    else:
        invalide("apparié inexploitable (%s) ; ajusté inexploitable (%s)"
                 % (" ; ".join(m_raisons) or "n/a",
                    " ; ".join(a_raisons) or "n/a"))
        p3, dic = None, None
    if s["primaire"] and isinstance(dic, (list, tuple)) and isnum(dic[0]):
        # non dégradé = pas de dégradation significative (borne basse ≤ 0) ;
        # une amélioration (IC < 0) ne dégrade pas.
        s["degrade_ge4"] = bool(dic[0] > 0)

    # discordance apparié/ajusté sur le seuil : l'outil ne tranche pas entre
    # les deux corrections quand elles se contredisent (cf. verdict-all).
    if m_ok and a_ok:
        mp, ap = s["pct_ge3"]["apparie"], s["pct_ge3"]["ajuste"]
        if isnum(mp) and isnum(ap) and ((mp <= seuil) != (ap <= seuil)):
            s["discordance"] = True
            s["raisons"].append(
                "discordance apparié (%s) / ajusté (%s) sur le seuil %.0f %%"
                % (f1(mp), f1(ap), seuil))

    if s["valide"] and s["primaire"]:
        if not isnum(p3) or p3 > seuil:
            s["raisons"].append("%% ≥3 vb %s = %s > %.0f %%"
                                % (s["primaire"], f1(p3), seuil))
        if s["degrade_ge4"]:
            s["raisons"].append("≥4 vb dégradé : IC95 Δ = %s (borne basse > 0)"
                                % fic(dic))
    s["bonne"] = bool(s["valide"] and s["primaire"] and isnum(p3)
                      and p3 <= seuil and not s["discordance"]
                      and not s["degrade_ge4"])
    return s


def render(sess, verdict, ref, match, seuil):
    t = {"apparie": "apparié ±%s %%" % match, "ajuste": "ajusté @%s" % ref}
    L = ["jalon (JALON-CRITERIA) : %% ≥3 vb ≤ %g %% apparié ±%s %% (repli ajusté @%s),"
         " n ≥ 300/bras," % (seuil, match, ref),
         "fenêtre exploitable, ≥4 vb non dégradé (IC95 Δ B−A : borne basse ≤ 0),"
         " sources comparables ; deux sessions consécutives.",
         "DEVICE_LOST / pixel / restauration c36ba73b : attestations séparées"
         " (hors outil).", ""]
    for s in sess:
        so = s.get("source") or {}
        stag = ", exacte" if so.get("exact") else (
            ", estimée" if so.get("source_id") else "")
        L.append("session %s (%s)" % (s["session"], s["path"]))
        L.append("  fenêtre   : %s" % ("exploitable" if s["fenetre_ok"]
                                        else "NON exploitable"))
        L.append("  candidat  : %s (référence %s) [source=%s%s]"
                 % (s["candidat"] or NA, s["reference"] or NA,
                    so.get("source_id") or NA, stag))
        L.append("  n         : brut A=%s B=%s ; apparié A=%s B=%s"
                 % (fi(s["n_brut"].get("A")), fi(s["n_brut"].get("B")),
                    fi(s["n_apparie"].get("A")), fi(s["n_apparie"].get("B"))))
        L.append("  %% ≥3 vb   : brut %s | apparié %s | ajusté @%s %s"
                 % (f1(s["pct_ge3"].get("brut")), f1(s["pct_ge3"].get("apparie")),
                    ref, f1(s["pct_ge3"].get("ajuste"))))
        L.append("  %% ≥4 vb   : brut %s | apparié %s | ajusté @%s %s"
                 % (f1(s["pct_ge4"].get("brut")), f1(s["pct_ge4"].get("apparie")),
                    ref, f1(s["pct_ge4"].get("ajuste"))))
        deg = "DÉGRADÉ" if s["degrade_ge4"] else (
            "non dégradé" if s["primaire"] else NA)
        L.append("  Δ≥4 IC95  : apparié %s | ajusté %s -> %s"
                 % (fic(s["delta_ge4_ic95"].get("apparie")),
                    fic(s["delta_ge4_ic95"].get("ajuste")), deg))
        L.append("  primaire  : %s%s"
                 % (t.get(s["primaire"] or "", NA),
                    " (discordance apparié/ajusté)" if s["discordance"] else ""))
        L.append("  session   : %s" % ("INVALIDE" if not s["valide"] else (
            "remplit les conditions" if s["bonne"]
            else "ne remplit pas les conditions")))
        for r in s["raisons"]:
            L.append("    - %s" % r)
        L.append("")
    L.append("verdict : %s" % verdict)
    return "\n".join(L)


def main():
    a = sys.argv[1:]
    s1p, s2p, tmpd = a[0], a[1], a[2]
    rcs = []
    for x in a[3:9]:
        try:
            rcs.append(int(x))
        except Exception:
            rcs.append(-1)
    as_json = a[9] == "1"
    ref, match = a[10], a[11]
    seuil = _seuil(a[12] if len(a) > 12 else "20")

    def rd(pfx):
        return lj(os.path.join(tmpd, pfx + ".json"))

    def lab(p, dft):
        return os.path.basename(os.path.normpath(p)) or dft

    sess = [eval_session(lab(s1p, "S1"), s1p, rd("w1"), rd("v1"), rd("l1"),
                         rcs[0], rcs[1], rcs[2], seuil),
            eval_session(lab(s2p, "S2"), s2p, rd("w2"), rd("v2"), rd("l2"),
                         rcs[3], rcs[4], rcs[5], seuil)]

    # sources du candidat identiques entre les deux sessions
    c1, c2 = sess[0].get("source"), sess[1].get("source")
    if c1 and c2 and not src_ok(c1, c2):
        msg = ("sources ≠ entre sessions (candidat %s exact=%s vs %s exact=%s)"
               % (c1.get("source_id"), c1.get("exact"),
                  c2.get("source_id"), c2.get("exact")))
        for s in sess:
            s["valide"] = False
            s["bonne"] = False
            s["raisons"].append(msg)

    nb = sum(1 for s in sess if s["bonne"])
    if any(not s["valide"] for s in sess):
        verdict, code = "INVALIDE", 2
    elif nb == 2:
        verdict, code = "JALON ATTEINT", 0
    elif nb == 1:
        verdict, code = "À CONFIRMER", 1
    else:
        verdict, code = "NON ATTEINT", 1

    try:
        ref_v = float(ref)
    except Exception:
        ref_v = ref
    try:
        match_v = float(match)
    except Exception:
        match_v = match
    if as_json:
        payload = {
            "tool": "xbox-jalon-check", "verdict": verdict,
            "code_retour": code,
            "regle": "%% ≥3 vb ≤ %g %% apparié ±%s %% (repli ajusté @%s), "
                     "n ≥ 300/bras, fenêtre exploitable, ≥4 vb non dégradé "
                     "(IC95 Δ B−A borne basse ≤ 0), sources comparables ; "
                     "deux sessions consécutives (JALON-CRITERIA)"
                     % (seuil, match, ref),
            "params": {"reference_load": ref_v, "match_draws": match_v,
                       "seuil_pct_ge3": seuil, "min_n": MIN_N},
            "sessions": sess}
        print(json.dumps(payload, ensure_ascii=False, indent=2))
    else:
        print(render(sess, verdict, ref, match, seuil))
    return code


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:  # jamais de traceback
        if len(sys.argv) > 10 and sys.argv[10] == "1":
            print(json.dumps({"tool": "xbox-jalon-check",
                              "verdict": "INVALIDE",
                              "erreur": str(exc)}, ensure_ascii=False))
        else:
            print("verdict : INVALIDE — erreur interne: %s" % exc)
        sys.exit(2)
PYEOF
exit $?
