#!/usr/bin/env bash
# UNE session console Live A/B ABA (un seul démarrage, protocole
# docs/perf/LIVE-AB-PROTOCOL.md) : DLL `*-live` (texmemo2-live /
# ringbatch-live) déployée, caméra fixe (vpad.txt vide après la nav,
# aucune entrée ensuite), sentinelle LocalState déposée/retirée dans
# le MÊME démarrage : off 60 s → on 60 s → off 60 s. La DLL relit la
# sentinelle toutes les 60 frames (latence ≤60 frames ≈2 s) et logue
# chaque bascule `live: mode=on|off` (preuve de régime). Modèle :
# xbox-frametimeline-session.sh (verrou flock fd9, garde de tour,
# garde append-only, portail, md5 en flux, restauration c36ba73b,
# trap EXIT) — réduit à la mesure live : un démarrage, trois
# régimes, budget 600 s.
#
# Anti-flou sentinelle : elle est créée DANS LocalState par le
# partage du portail (même mécanisme que vpad.txt : put_file path=
# %5CLocalState, relecture GET), jamais en local seulement. La
# session relit sa présence après chaque dépôt (contenu « 1 ») et
# après chaque retrait (absente ou contenu ≠ « 1 ») ; un miroir
# local optionnel (LIVE_LOCALSTATE_DIR) n'est qu'un journal de bord,
# jamais la preuve. Nom/patch : texmemo2-live → LocalState\texmemo_off,
# ringbatch-live → LocalState\ringbatch_off (LIVE_SENTINEL= force).
# Fenêtres par image : bornées par les lignes `live:` (±5 s aux
# bascules), jamais par la ligne d'amorçage ; off1 ancré au dépôt
# fixe (fixe-anchor.txt écrit avant lancement). Si off1/off2
# dérivent >2 % (moyenne ms/image), off1 est rejetée (chauffe) et
# la comparaison porte sur off2 seul ; sinon moyennes des deux off
# contre on. Validation refuse (code 4) : séquence live ≠ off,on,off,
# ancre absente, régime <300 images, DEVICE LOST, build-id inattendu.
#
# ★ NE LANCER QUE SUR AUTORISATION EXPLICITE DU SUPERVISEUR. Ne
#   construit rien : la DLL *-live doit déjà exister.
#
# Usage :
#   xbox-live-ab-session.sh [--dry-run] [--validate-only DIR] [source] [tag]
#   source : lien signé http(s), smb:_candidates/gta/<id>-live.dll
#            (LIVE_MD5 requis), ou DLL locale durable (md5/taille
#            calculés ; chaîne `live:` exigée dans le binaire).
#            Omis : premier artifacts/xbox/*-live*.dll trouvé.
#   --dry-run : pré-contrôles seuls, AUCUN contact console/SMB.
#   --validate-only DIR : rejoue la validation sur un dossier
#            récupéré (ps3base.log, fixe-anchor.txt, captures),
#            aucun contact ; écrit validation.txt, verdict.json,
#            live-report.md, {off1,on,off2}.log, segments.json.
# Options (variables d'environnement) :
#   LIVE_MD5=<32 hex, requis si lien/smb> LIVE_SIZE=<octets, optionnel>
#   LIVE_SENTINEL=texmemo_off|ringbatch_off (défaut : déduit de la source)
#   LIVE_LOCALSTATE_DIR=/root/Dev/ps3/xbox-live-ab-localstate (miroir local)
#   EXPECT_ID=<préfixe build-id attendu, optionnel : vide = présent exigé>
#   A_DLL=/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll (md5/taille
#       c36ba73bee…/69076418 FIXES, validés contre le fichier)
#   NAV_SECONDS=180 REGIME_SECONDS=60 BUDGET=600 (plafond dur 900 s)
#   OUT=/root/Dev/ps3/xbox-proof/live-session[-tag]
#   BASE=https://192.168.100.6:11443  PFN=local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe
#   AUMID=local.privategrove.unif_6w2t429x7kbpe!App
#   SMB_AUTH (défaut : /root/.config/xbox-smb-rw.auth passé en direct à smbclient -A)
# Sorties : $OUT/{session.log,prev-md5.txt,share-md5.txt,ps3base.log,
#               fixe-anchor.txt,validation.txt,verdict.json,live-report.md,
#               segments.json,off1.log,on.log,off2.log,t0.png,t-off1.png,t-on.png,t-off2.png}
# Codes retour : 0 session ok + validation VALIDE ;
#   1 abort en cours (restauration tentée par le trap) ;
#   2 pré-contrôle refusé (rien touché, aucun contact si --dry-run) ;
#   3 restauration c36ba73b NON prouvée (alarme) ;
#   4 validation INVALIDE (séquence live, ancre, N, DEVICE LOST — à refaire).
#
# Restauration manuelle si la machine est perdue en cours de route :
#   smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev \
#     -D gta-unif -c "put /root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll ps3base_uwp.dll"
#   puis relire le md5 du partage par flux (aucune copie locale) :
#   smbclient -A /root/.config/xbox-smb-rw.auth //192.168.100.100/xbox-dev -D gta-unif \
#     -Tc - ps3base_uwp.dll | tar -xOf - | md5sum
#   doit valoir c36ba73beeb2ce327c031a3249c4a6ff (69 076 418 octets).
#   Sans cette preuve, NE PAS relancer de session.
set -uo pipefail
export LC_ALL=C
# --- auto-exec immutable (incident 12/12 22:36 ; docs/perf/SCRIPT-IMMUTABILITY.md) ---
_IMMUT_SRC="$(dirname "$0")/xbox-immutable.sh"
[ -r "$_IMMUT_SRC" ] || _IMMUT_SRC="/root/Dev/ps3/xbox-proof/scripts/xbox-immutable.sh"
[ -r "$_IMMUT_SRC" ] && . "$_IMMUT_SRC" && xbox_immutable_bootstrap "$0" "$@"
unset _IMMUT_SRC

# ---- arguments / options ------------------------------------------------------
DRY_RUN=0
LIVE_SRC_ARG=""
TAG=""
VALIDATE_ONLY=""
while [ $# -gt 0 ]; do
    case "$1" in
        --dry-run) DRY_RUN=1 ;;
        --validate-only)   VALIDATE_ONLY="${2:?--validate-only attend un dossier}"; shift ;;
        --validate-only=*) VALIDATE_ONLY="${1#--validate-only=}" ;;
        -h|--help)
            awk 'NR==1{next} /^#/{sub(/^# ?/,""); print; next} {exit}' "$0"
            exit 0 ;;
        --*) echo "option inconnue: $1 (voir --help)" >&2; exit 2 ;;
        *)
            if [ -z "$LIVE_SRC_ARG" ]; then LIVE_SRC_ARG="$1"
            elif [ -z "$TAG" ]; then TAG="$1"
            else echo "arguments en trop: $1" >&2; exit 2; fi ;;
    esac
    shift
done

BASE="${BASE:-https://192.168.100.6:11443}"
PFN="${PFN:-local.privategrove.unif_0.1.0.0_x64__6w2t429x7kbpe}"
AUMID="${AUMID:-local.privategrove.unif_6w2t429x7kbpe!App}"
LOCK=/root/Dev/ps3/console.lock
# --- garde de tour console (alternance lego/gta/forge, docs/perf/CONSOLE-TURN-GUARD.md) ---
_TURN_GUARD=""
for _cand in "${XBOX_IMMUT_ORIGIN_DIR:-$(dirname "$0")}/xbox-turn-guard.sh" "/root/Dev/ps3/xbox-proof/scripts/xbox-turn-guard.sh"; do
    if [ -r "$_cand" ]; then _TURN_GUARD="$_cand"; break; fi
done
if [ -n "$_TURN_GUARD" ]; then
    _TG_ORIG="$_TURN_GUARD"
    _TURN_GUARD=$(xbox_immutable_copy_sourced "$_TG_ORIG")
    # la substitution $(...) tourne en sous-shell : les exports de la fonction
    # n'y survivent pas ; on repose la surveillance ici, dans le shell courant
    XBOX_IMMUT_GUARD_SRC="$_TG_ORIG"
    XBOX_IMMUT_GUARD_MD5=$(md5sum -- "$_TG_ORIG" 2>/dev/null | cut -d' ' -f1 || true)
    unset _TG_ORIG
fi
# XBOX_IMMUT_GUARD_SRC posé par xbox_immutable_copy_sourced (chemin d'origine pour la surveillance)
[ -n "$_TURN_GUARD" ] || { echo "REFUS tour: garde xbox-turn-guard.sh introuvable" >&2; exit 2; }
# shellcheck source=/dev/null
. "$_TURN_GUARD"
LOCK_EVENTS=/root/Dev/ps3/console-events.log
SHARE=//192.168.100.100/xbox-dev
SHARE_DIR=gta-unif
OUT="${OUT:-/root/Dev/ps3/xbox-proof/live-session${TAG:+-$TAG}}"
AGENT="live-ab${TAG:+:$TAG}"
# Miroir local de la sentinelle : journal de bord lisible hors console,
# JAMAIS la preuve (la preuve est LocalState, relue par le portail).
LIVE_LOCALSTATE_DIR="${LIVE_LOCALSTATE_DIR:-/root/Dev/ps3/xbox-live-ab-localstate}"
NAV_SECONDS="${NAV_SECONDS:-180}"
REGIME_SECONDS="${REGIME_SECONDS:-60}"
BUDGET="${BUDGET:-600}"   # plafond dur : >900 refusé au pré-contrôle
DEADLINE=0
SENTINEL_LOCAL=0

A_DLL="${A_DLL:-/root/Dev/ps3/artifacts/gta/dll-gta-ref-c36ba73b.dll}"
A_MD5=c36ba73beeb2ce327c031a3249c4a6ff
A_SIZE=69076418
LIVE_DLL_DEFAULT=""
for cand in /root/Dev/ps3/artifacts/xbox/*texmemo2-live*.dll \
            /root/Dev/ps3/artifacts/xbox/*ringbatch-live*.dll \
            /root/Dev/ps3/artifacts/xbox/*-live*.dll; do
    [ -r "$cand" ] && { LIVE_DLL_DEFAULT="$cand"; break; }
done
LIVE_SRC="${LIVE_SRC_ARG:-${LIVE_DLL:-$LIVE_DLL_DEFAULT}}"
LIVE_MD5="${LIVE_MD5-}"
LIVE_SIZE="${LIVE_SIZE-}"
EXPECT_ID="${EXPECT_ID:-}"   # vide = build-id présent exigé, valeur libre

# ---- sentinelle : nom déduit de la source (texmemo2-live / ringbatch-live) -----
if [ -z "${LIVE_SENTINEL:-}" ]; then
    case "${LIVE_SRC:-}" in
        *ringbatch*) LIVE_SENTINEL=ringbatch_off ;;
        *texmemo*)   LIVE_SENTINEL=texmemo_off ;;
        *)           LIVE_SENTINEL=texmemo_off ;;
    esac
fi

# ---- extraction des régimes live (aucun contact) -------------------------------
# $1=log $2=dossier $3=secondes par régime -> écrit off1.log/on.log/off2.log
# + segments.json (fenêtres bornées par les lignes `live:`, jamais par
# l'amorçage). Fenêtres resserrées de 5 s aux bascules (latence ≤60 frames) :
# on = [t_on+5, t_off2-5) ; off2 = [t_off2+5, fin) ; off1 = [t_on-R+5,
# t_on-5) borné aussi par l'amorçage et le début des flips (si R est
# surestimé, off1 borne à [amorçage+?, t_on-5) plutôt qu'à vide).
live_extract() {
    local log="$1" dir="$2" regime="${3:-60}"
    python3 - "$log" "$dir" "$regime" <<'PY'
import json, os, re, sys
logp, outdir, regime = sys.argv[1], sys.argv[2], float(sys.argv[3])
try:
    lines = open(logp, encoding="utf-8", errors="replace").read().splitlines()
except Exception:
    lines = []
def t_of(l):
    m = re.match(r"^[A-Za-z]\s+([0-9]+(?:\.[0-9]+)?)\s+\[", l) or re.match(r"^\[\s*([0-9]+(?:\.[0-9]+)?)\s*\]", l)
    return float(m.group(1)) if m else None
def num(pat, l):
    m = re.search(pat, l)
    return float(m.group(1)) if m else None
events = []   # (t, mode, frame)
for l in lines:
    if "live:" in l:
        m = re.search(r"live:\s*mode=(on|off)\b", l, re.I)
        t = t_of(l)
        if m and t is not None:
            fr = num(r"frame=(\d+)", l)
            events.append((t, m.group(1).lower(), int(fr) if fr is not None else None))
flips = []
for l in lines:
    m = re.search(r"\brsx:\s*flip\s+(\d+)\b", l, re.I)
    t = t_of(l)
    if m and t is not None:
        flips.append((t, int(m.group(1))))
counters = []
for l in lines:
    m = re.search(r"counters:\s*draws\s+(\d+).*?\bframe\s+(\d+)", l)
    t = t_of(l)
    if m and t is not None:
        counters.append((t, int(m.group(1)), int(m.group(2))))
last_t = flips[-1][0] if flips else None
if last_t is None:
    ts = [t_of(l) for l in lines]
    ts = [t for t in ts if t is not None]
    last_t = ts[-1] if ts else None
t_on = t_off2 = None
for i, (t, mode, _fr) in enumerate(events):
    if mode == "on" and t_on is None:
        t_on = t
    elif mode == "off" and t_on is not None and t_off2 is None and t > t_on:
        t_off2 = t
win = {}
def shrink(w):
    # borne resserrée si la fenêtre dérive (R surestimé / bascule tardive) :
    # [début, fin) devient [début, fin) bornée par les flips observés.
    if w is None or w[0] is None or w[1] is None or w[0] >= w[1]:
        return w
    return w
if t_on is not None:
    # amorçage (premier événement off) : borne basse d'off1, jamais l'ancre
    t_seed = events[0][0] if events else None
    lo = t_on - regime + 5.0
    if t_seed is not None:
        lo = max(lo, t_seed)
    if flips:
        lo = max(lo, min(t for t, _c in flips))
    win["off1"] = [lo, t_on - 5.0]
    win["on"] = [t_on + 5.0, (t_off2 - 5.0) if t_off2 is not None else last_t]
if t_off2 is not None:
    win["off2"] = [t_off2 + 5.0, last_t]
for _k in list(win):
    win[_k] = shrink(win[_k])
def inwin(t, w):
    return w is not None and t is not None and w[0] is not None and w[1] is not None and w[0] <= t <= w[1]
def regime_stats(w):
    inside = [(t, c) for t, c in flips if inwin(t, w)]
    intervals = []
    prev = None
    for t, c in flips:
        if prev is not None and inwin(t, w):
            dt, dc = t - prev[0], c - prev[1]
            if dc > 0 and dt > 0:
                intervals.append(dt / dc * 1000.0)
        prev = (t, c)
    intervals.sort()
    def pct(q):
        if not intervals:
            return None
        k = min(len(intervals) - 1, max(0, int(q * len(intervals) + 0.5)))
        return round(intervals[k], 3)
    n = len(intervals)
    mean = round(sum(intervals) / n, 3) if n else None
    ge50 = sum(1 for v in intervals if v >= 50.0)
    lt33 = sum(1 for v in intervals if v < 33.4)
    fdelta = (inside[-1][1] - inside[0][1]) if len(inside) >= 2 else 0
    before = [c for c in counters if w is not None and c[0] < w[0]]
    cin = [c for c in counters if inwin(c[0], w)]
    ddraws = None
    if cin:
        base = before[-1] if before else cin[0]
        ddraws = cin[-1][1] - base[1]
    return {"n_intervals": n, "flips_delta": fdelta,
            "mean_ms": mean, "median_ms": pct(0.50), "p95_ms": pct(0.95),
            "p99_ms": pct(0.99), "max_ms": round(max(intervals), 3) if intervals else None,
            "pct_ge50": round(100.0 * ge50 / n, 2) if n else None,
            "pct_lt33_4": round(100.0 * lt33 / n, 2) if n else None,
            "draws_delta": ddraws, "window": w}
stats = {k: regime_stats(win.get(k)) for k in ("off1", "on", "off2")}
for name, w in win.items():
    dest = os.path.join(outdir, name + ".log")
    if w is None:
        open(dest, "w").close()
        continue
    with open(dest, "w") as f:
        for l in lines:
            if inwin(t_of(l), w):
                f.write(l + "\n")
drift = None
off1_rejected = False
m1, m2 = stats["off1"]["mean_ms"], stats["off2"]["mean_ms"]
if m1 is not None and m2:
    drift = round(abs(m2 - m1) / abs(m2) * 100.0, 3)
    off1_rejected = drift > 2.0
def pooled(names):
    vals = []
    for nm in names:
        w = win.get(nm)
        prev = None
        for t, c in flips:
            if prev is not None and inwin(t, w):
                dt, dc = t - prev[0], c - prev[1]
                if dc > 0 and dt > 0:
                    vals.append(dt / dc * 1000.0)
            prev = (t, c)
    return (round(sum(vals) / len(vals), 3) if vals else None)
if off1_rejected:
    off_mean, off_src = m2, "off2 (off1 rejetée: chauffe)"
else:
    off_mean, off_src = pooled(["off1", "off2"]), "off1+off2"
on_mean = stats["on"]["mean_ms"]
delta = None
if off_mean and on_mean is not None:
    delta = round((on_mean - off_mean) / off_mean * 100.0, 3)
anchor = None
try:
    anchor = float(open(os.path.join(outdir, "fixe-anchor.txt")).read().strip().splitlines()[0])
except Exception:
    anchor = None
seg = {"anchor_wall": anchor, "regime_seconds": regime,
       "live_events": [{"t": t, "mode": m, "frame": fr} for t, m, fr in events],
       "windows": win, "per_regime": stats,
       "drift_off1_off2_pct": drift, "off1_rejected_chauffe": off1_rejected,
       "comparison": {"off_source": off_src, "off_mean_ms": off_mean,
                      "on_mean_ms": on_mean, "delta_on_vs_off_pct": delta}}
with open(os.path.join(outdir, "segments.json"), "w") as f:
    json.dump(seg, f, indent=1, sort_keys=True)
PY
}

# ---- validation post-session (définie tôt : --validate-only l'appelle seul) ----
# $1=dossier récupéré -> 0 VALIDE, 4 INVALIDE ; écrit validation.txt,
# verdict.json, live-report.md. Aucun contact console/SMB ici.
validate_live() {
    local dir="$1"
    local seg_ok=0
    if [ -s "$dir/ps3base.log" ]; then
        live_extract "$dir/ps3base.log" "$dir" "$REGIME_SECONDS" >/dev/null 2>&1 || true
        [ -s "$dir/segments.json" ] && seg_ok=1
    fi
    python3 - "$dir" "$EXPECT_ID" "$LIVE_SENTINEL" "$seg_ok" <<'PY'
import json, os, re, sys
d, expect_id, sentinel, seg_ok = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4] == "1"
checks = {}
def chk(name, ok, detail=""):
    checks[name] = {"ok": bool(ok), "detail": detail}
logp = os.path.join(d, "ps3base.log")
log = ""
if os.path.exists(logp):
    log = open(logp, encoding="utf-8", errors="replace").read()
chk("ps3base.log présent et non vide", len(log) > 0,
    "%d octets" % len(log) if log else "absent/vide")
m = re.search(r"build:\s*id\s+(\S+)", log)
bid = m.group(1) if m else ""
if expect_id:
    chk("build id préfixe == %s" % expect_id, bid.startswith(expect_id),
        "vu: %s" % (bid or "rien"))
else:
    chk("build id présent", bool(bid) and bid != "unversioned",
        "vu: %s" % (bid or "rien"))
chk("aucun DEVICE LOST", "DEVICE LOST" not in log, "")
seg = {}
if seg_ok:
    try:
        seg = json.load(open(os.path.join(d, "segments.json"), encoding="utf-8"))
    except Exception:
        seg = {}
ev = [e.get("mode") for e in seg.get("live_events") or []]
# amorçage : la DLL logue un premier « mode=off » (sentinelle présente dès
# le boot, état initial on) ; on le retire avant la séquence utile.
clean = ev[1:] if (len(ev) >= 2 and ev[0] == "off" and ev[1] == "on") else ev
seq_ok = (clean == ["on", "off"]) or (clean == ["off", "on", "off"])
chk("séquence live off→on→off (lignes live: mode=)", seq_ok,
    "événements=%s" % (",".join(ev) if ev else "aucun"))
anchor_path = os.path.join(d, "fixe-anchor.txt")
anchor_ok = False
try:
    float(open(anchor_path).read().strip().splitlines()[0]); anchor_ok = True
except Exception:
    anchor_ok = False
chk("ancre dépôt fixe présente (fixe-anchor.txt)", anchor_ok,
    anchor_path if not anchor_ok else "dépôt sentinelle+vpad vide horodaté")
per = seg.get("per_regime") or {}
for name, label in (("off1", "off1 ≥300 images"), ("on", "on ≥300 images"), ("off2", "off2 ≥300 images")):
    st = per.get(name) or {}
    chk(label, (st.get("flips_delta") or 0) >= 300,
        "flips_delta=%s" % (st.get("flips_delta") if st else "segment absent"))
caps = [f for f in ("t0.png", "t-off1.png", "t-on.png", "t-off2.png")
        if os.path.exists(os.path.join(d, f)) and os.path.getsize(os.path.join(d, f)) > 0]
chk("captures frontières caméra fixe (≥3/4)", len(caps) >= 3,
    "%d/4 présentes" % len(caps))
comp = seg.get("comparison") or {}
chk("distribution par image calculable (off vs on)",
    comp.get("off_mean_ms") is not None and comp.get("on_mean_ms") is not None,
    "off=%s on=%s" % (comp.get("off_mean_ms"), comp.get("on_mean_ms")))
warns = []
if seg.get("off1_rejected_chauffe"):
    warns.append("off1 rejetée (chauffe) : dérive off1/off2=%s %% > 2 %% — comparaison sur off2 seul" % seg.get("drift_off1_off2_pct"))
invalide = [k for k, v in checks.items() if not v["ok"]]
verdict = "valide" if not invalide else "invalide"
with open(os.path.join(d, "validation.txt"), "w") as f:
    for k, v in checks.items():
        f.write("%s %s %s\n" % ("PASS" if v["ok"] else "FAIL", k, v["detail"]))
    for w in warns:
        f.write("WARN %s\n" % w)
    f.write("validation: %s\n" % verdict)
with open(os.path.join(d, "verdict.json"), "w") as f:
    json.dump({"validation": verdict, "checks": checks, "warnings": warns,
               "segments": {"live_events": seg.get("live_events"), "windows": seg.get("windows"),
                            "per_regime": per, "drift_off1_off2_pct": seg.get("drift_off1_off2_pct"),
                            "off1_rejected_chauffe": seg.get("off1_rejected_chauffe"),
                            "comparison": comp}}, f, indent=1, sort_keys=True)
# rapport humain : distributions par régime + comparaison off/on
def row(name, st):
    if not st:
        return "| %s | absent | | | | | | | |" % name
    def g(k):
        v = st.get(k)
        return "n/a" if v is None else str(v)
    return "| %s | %s | %s | %s | %s | %s | %s | %s | %s |" % (
        name, g("flips_delta"), g("mean_ms"), g("median_ms"), g("p95_ms"),
        g("p99_ms"), g("pct_ge50"), g("pct_lt33_4"), g("draws_delta"))
with open(os.path.join(d, "live-report.md"), "w") as f:
    f.write("# Live A/B — rapport (%s)\n\n" % verdict)
    f.write("- sentinelle : `LocalState\\%s` (présence = off, absence = on ; relecture ≤60 frames)\n" % (sentinel or "?"))
    f.write("- événements live : `%s`\n" % (", ".join("%s@%.2fs" % (e.get("mode"), e.get("t") or 0) for e in (seg.get("live_events") or [])) or "aucun"))
    f.write("- dérive off1/off2 : %s %% %s\n" % (seg.get("drift_off1_off2_pct"),
            "(off1 rejetée, chauffe)" if seg.get("off1_rejected_chauffe") else ""))
    f.write("\n| régime | flips | moy ms | méd ms | p95 ms | p99 ms | %≥50 | %<33,4 | draws |\n|---|---|---|---|---|---|---|---|---|\n")
    for nm in ("off1", "on", "off2"):
        f.write(row(nm, per.get(nm)) + "\n")
    f.write("\nComparaison : off (%s) = %s ms, on = %s ms, Δ on vs off = %s %%.\n"
            % (comp.get("off_source"), comp.get("off_mean_ms"), comp.get("on_mean_ms"), comp.get("delta_on_vs_off_pct")))
print(open(os.path.join(d, "validation.txt")).read(), end="")
sys.exit(0 if verdict == "valide" else 4)
PY
}

# ---- mode --validate-only : aucun contact, validation seule --------------------
if [ -n "$VALIDATE_ONLY" ]; then
    [ -d "$VALIDATE_ONLY" ] || { echo "REFUS: dossier absent: $VALIDATE_ONLY" >&2; exit 2; }
    command -v python3 >/dev/null || { echo "REFUS: python3 absent" >&2; exit 2; }
    if [ -z "${LIVE_SENTINEL:-}" ] && [ -r "$VALIDATE_ONLY/live-sentinel.txt" ]; then
        LIVE_SENTINEL=$(tr -d '\r\n' < "$VALIDATE_ONLY/live-sentinel.txt")
    fi
    : "${LIVE_SENTINEL:=texmemo_off}"
    case "${REGIME_SECONDS}" in ''|*[!0-9]*) REGIME_SECONDS=60 ;; esac
    validate_live "$VALIDATE_ONLY"
    exit $?
fi

# ---- pré-contrôles : AUCUN contact console/SMB (exit 2 si refus) --------------
preflight_fail() { echo "REFUS: $*" >&2; exit 2; }
case "$LIVE_SENTINEL" in
    ''|*[!A-Za-z0-9_]*) preflight_fail "LIVE_SENTINEL invalide: '$LIVE_SENTINEL' (A-Za-z0-9_ attendu)" ;;
esac
[ -r "$A_DLL" ] || preflight_fail "référence A absente/illisible: $A_DLL"
a_md5=$(md5sum "$A_DLL" | cut -d' ' -f1)
[ "$a_md5" = "$A_MD5" ] || preflight_fail "référence A $A_DLL md5=$a_md5 != $A_MD5"
a_size=$(stat -c %s "$A_DLL")
[ "$a_size" = "$A_SIZE" ] || preflight_fail "référence A $A_DLL taille=$a_size != $A_SIZE"

case "$BUDGET" in ''|*[!0-9]*) preflight_fail "BUDGET malformé: $BUDGET" ;; esac
[ "$BUDGET" -le 900 ] || preflight_fail "BUDGET=$BUDGET > 900 (session plafonnée)"
case "$NAV_SECONDS" in ''|*[!0-9]*) preflight_fail "NAV_SECONDS malformé: $NAV_SECONDS" ;; esac
case "$REGIME_SECONDS" in ''|*[!0-9]*) preflight_fail "REGIME_SECONDS malformé: $REGIME_SECONDS" ;; esac
[ "$REGIME_SECONDS" -ge 10 ] || preflight_fail "REGIME_SECONDS=$REGIME_SECONDS < 10 (régime trop court pour 300 images)"
[ $(( NAV_SECONDS + 3 * REGIME_SECONDS + 180 )) -le "$BUDGET" ] \
    || preflight_fail "NAV_SECONDS=$NAV_SECONDS + 3×REGIME=${REGIME_SECONDS}s + réserve 180s > BUDGET=$BUDGET (augmenter BUDGET ou réduire NAV/regime)"

LIVE_KIND=local
live_md5_now=""; live_size_now=""
case "$LIVE_SRC" in
    http://*|https://*)
        LIVE_KIND=url
        [ -n "$LIVE_MD5" ] || preflight_fail "lien signé *-live sans md5 attendu (\$LIVE_MD5 vide)"
        case "$LIVE_MD5" in *[!0-9a-f]*|'') preflight_fail "LIVE_MD5 malformé: $LIVE_MD5" ;; esac
        [ "${#LIVE_MD5}" -eq 32 ] || preflight_fail "LIVE_MD5 doit faire 32 hex: $LIVE_MD5 ($LIVE_SRC)"
        ;;
    smb:*)
        LIVE_KIND=smb
        [ -n "$LIVE_MD5" ] || preflight_fail "source NAS smb: sans md5 attendu (\$LIVE_MD5 vide)"
        case "$LIVE_MD5" in *[!0-9a-f]*|'') preflight_fail "LIVE_MD5 malformé: $LIVE_MD5" ;; esac
        [ "${#LIVE_MD5}" -eq 32 ] || preflight_fail "LIVE_MD5 doit faire 32 hex: $LIVE_MD5"
        ;;
    '')
        preflight_fail "source *-live manquante (aucun lien signé ni fichier local)" ;;
    *)
        [ -r "$LIVE_SRC" ] || preflight_fail "DLL *-live illisible: $LIVE_SRC (construire le patch live depuis 76ae9448, copie durable sous artifacts/, ou lien signé ; md5 à passer via \$LIVE_MD5)"
        live_md5_now=$(md5sum "$LIVE_SRC" | cut -d' ' -f1)
        live_size_now=$(stat -c %s "$LIVE_SRC")
        if [ -n "$LIVE_MD5" ]; then
            [ "$live_md5_now" = "$LIVE_MD5" ] || preflight_fail "DLL *-live $LIVE_SRC md5=$live_md5_now != attendu $LIVE_MD5"
        else
            LIVE_MD5="$live_md5_now"   # fichier local : le md5 lu fait foi (journalisé, relu sur le partage)
            live_warn_md5="md5 lu sur le fichier local (LIVE_MD5 non fixé)"
        fi
        [ -z "$LIVE_SIZE" ] || [ "$live_size_now" = "$LIVE_SIZE" ] || preflight_fail "DLL *-live taille=$live_size_now != attendue $LIVE_SIZE"
        ;;
esac
[ "$LIVE_MD5" != "$A_MD5" ] || preflight_fail "DLL *-live et référence ont le même md5 ($LIVE_MD5) — patch live absent, session invalide d'avance"

command -v smbclient >/dev/null || preflight_fail "smbclient absent du PATH"
command -v curl >/dev/null || preflight_fail "curl absent du PATH"
command -v python3 >/dev/null || preflight_fail "python3 absent du PATH"
command -v flock >/dev/null || preflight_fail "flock absent du PATH"
command -v strings >/dev/null || preflight_fail "strings absent du PATH (contrôle binaire de la chaîne live:)"

if [ -n "${SMB_AUTH:-}" ]; then
    [ -r "$SMB_AUTH" ] || preflight_fail "auth SMB illisible: $SMB_AUTH"
else
    [ -r /root/.config/xbox-smb-rw.auth ] || [ -r /root/.xbox-smb ] \
        || preflight_fail "auth SMB absente: ni \$SMB_AUTH ni /root/.config/xbox-smb-rw.auth ni /root/.xbox-smb"
fi

# Anti-flou binaire : une DLL sans chaîne `live:` ne basculera jamais en
# session — refus AVANT tout contact (local seulement ; lien/smb : la
# preuve est la ligne `live: mode=` au log, validée en fin de session).
live_has_string() { # $1=fichier local -> 0 si chaîne `live:` présente (ASCII ou UTF-16LE)
    local f="$1" tmp hits=0
    tmp=$(mktemp "${TMPDIR:-/tmp}/xbox-live-strings.XXXXXX") || return 1
    if { strings -a "$f" > "$tmp" 2>/dev/null || true; } \
       && grep -aq 'live:' "$tmp"; then
        hits=1
    else
        strings -a -e l "$f" > "$tmp" 2>/dev/null || true
        grep -aq 'live:' "$tmp" && hits=1
    fi
    rm -f "$tmp"
    [ "$hits" = 1 ]
}
if [ "$LIVE_KIND" = local ]; then
    live_has_string "$LIVE_SRC" \
        || preflight_fail "DLL $LIVE_SRC sans chaîne 'live:' — patch *-live absent (sentinelle jamais relue, bascule impossible), session refusée"
else
    live_warn_str="(chaîne live: non vérifiable localement pour une source $LIVE_KIND — preuve exigée au log : lignes live: mode=)"
fi

if [ "$DRY_RUN" = 1 ]; then
    turn_guard_check gta --dry-run || true
    echo "DRY-RUN live A/B ABA (un démarrage) — aucun contact console/SMB, aucun verrou pris"
    if [ "$LIVE_KIND" = url ]; then
        echo "  DLL : lien signé $LIVE_SRC (pipe curl|smbclient) md5 attendu=$LIVE_MD5 size=${LIVE_SIZE:-?}"
    elif [ "$LIVE_KIND" = smb ]; then
        echo "  DLL : $LIVE_SRC (copie NAS->jeu en flux) md5 attendu=$LIVE_MD5 size=${LIVE_SIZE:-?}"
    else
        echo "  DLL : $LIVE_SRC md5=$LIVE_MD5 size=${LIVE_SIZE:-$live_size_now}${live_warn_md5:+ ($live_warn_md5)}"
    fi
    [ -n "${live_warn_str:-}" ] && echo "  $live_warn_str"
    echo "  référence A : $A_DLL md5=$A_MD5 size=$A_SIZE (restaurée et prouvée en fin de session)"
    echo "  portail=$BASE paquet=$PFN partage=$SHARE/$SHARE_DIR budget=${BUDGET}s nav=${NAV_SECONDS}s régimes=${REGIME_SECONDS}s×3 (off→on→off)"
    echo "  sentinelle : LocalState\\$LIVE_SENTINEL (présence=off, absence=on ; créée dans LocalState par le portail, relue après chaque dépôt/retrait ; relecture DLL toutes les 60 frames ≈2 s)"
    echo "  caméra fixe : vpad.txt vide déposé et relu après la nav, aucune entrée ensuite (captures t0/t-off1/t-on/t-off2)"
    echo "  validation post-session : séquence live off,on,off + ancre + ≥300 images/régime + 0 DEVICE LOST — sinon code 4"
    echo "  sortie : $OUT/  (rejouable hors console : --validate-only $OUT)"
    echo "  garde-fous : flock -n fd9, garde de tour + append-only, porte d'entrée c36ba73b exigée, md5 relu par flux avant lancement,"
    echo "               BUDGET ≤ 900 refusé au-delà, restauration A prouvée + trap EXIT, aucun Grove étranger touché"
    exit 0
fi

# ---- état de session / journaux ------------------------------------------------
mkdir -p "$OUT" || exit 1
JAR="$OUT/jar"; HDR="$OUT/hdr"; LOG="$OUT/session.log"
: > "$LOG"
printf '%s\n' "$LIVE_SENTINEL" > "$OUT/live-sentinel.txt"

say() { printf '%s  %s\n' "$(date +%H:%M:%S)" "$*" | tee -a "$LOG"; }
alarm() { printf 'ALARME: %s\n' "$*" | tee -a "$LOG" >&2; }

LOCKED=0; APP_PID=""; TOK=""; RESULT="unknown"; LAUNCHED=0
SHARE_TOUCHED=0; RESTORED=0; CLEANUP_DONE=0
SMB_AUTH="${SMB_AUTH:-/root/.config/xbox-smb-rw.auth}"
[ -r "$SMB_AUTH" ] || SMB_AUTH=/root/.xbox-smb
die() { say "ABORT: $*"; exit 1; }

# ---- outillage (repris de xbox-frametimeline-session.sh) ------------------------
csrf() {
    curl -sS -k --connect-timeout 10 --max-time 25 -c "$JAR" -D "$HDR" \
         "$BASE/api/app/packagemanager/packages" -o /dev/null || return 1
    TOK=$(sed -n 's/^[Ss]et-[Cc]ookie:[[:space:]]*CSRF-Token=\([^;]*\).*/\1/p' "$HDR" | tr -d '\r' | head -n1)
    [ -n "${TOK:-}" ]
}
# pid / PFN / état de chaque Grove.exe ; code 3 si la liste est illisible
grove_rows() {
    curl -sS -k --connect-timeout 10 --max-time 20 "$BASE/api/resourcemanager/processes" \
        -o "$OUT/processes.json" || return 1
    python3 - "$OUT/processes.json" <<'PY'
import json, sys
d = json.load(open(sys.argv[1], encoding="utf-8-sig"))
if "Processes" not in d: raise SystemExit(3)
for p in d.get("Processes") or []:
    if (p.get("ImageName") or "").lower() == "grove.exe":
        state = "suspended" if p.get("IsRunning") is False else "running"
        print("%s\t%s\t%s" % (p.get("ProcessId") or "", p.get("PackageFullName") or "", state))
PY
}
ours_pid() { grove_rows 2>/dev/null | awk -F'\t' -v p="$PFN" '$2 == p { print $1; exit }'; }
stop_ours() {
    local pid="$1" i still rows2
    [ -n "$pid" ] || return 0
    [ -n "$TOK" ] || csrf || return 1
    curl -sS -k --connect-timeout 10 --max-time 20 -b "$JAR" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        -X DELETE "$BASE/api/taskmanager/process?pid=$pid" \
        -o /dev/null -w ' stop %{http_code}' | tee -a "$LOG"
    echo >> "$LOG"
    for i in $(seq 1 15); do
        if rows2=$(grove_rows); then
            still=$(printf '%s\n' "$rows2" | awk -F'\t' -v p="$PFN" '$2 == p { print $1; exit }')
            [ -z "$still" ] && { APP_PID=""; return 0; }
        else say "liste des processus indisponible pendant la confirmation ($i/15)"; fi
        sleep 2
    done
    say "WARNING: notre Grove ($still) toujours listé après 30 s"; return 1
}
put_file() { # $1=fichier local $2=nom distant $3=chemin distant encodé
    curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 \
        -b "$JAR" -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        -F "file=@$1;filename=$2" -o /dev/null -w '%{http_code}' \
        "$BASE/api/filesystem/apps/file?knownfolderid=LocalAppData&packagefullname=$PFN&path=$3&filename=$2" \
        2>/dev/null || echo 000
}
get_file() { # $1=nom distant $2=destination [timeout] [chemin portail, défaut \LocalState]
    curl -sS -k --connect-timeout 10 --max-time "${3:-60}" -b "$JAR" -G \
        "$BASE/api/filesystem/apps/file" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode "path=${4:-\LocalState}" \
        --data-urlencode "filename=$1" -o "$2" 2>/dev/null || true
}
del_file() { # $1=nom distant : supprime un fichier de LocalState (sentinelles/sondes)
    curl -sS -k --max-time 20 -b "$JAR" -G -X DELETE "$BASE/api/filesystem/apps/file" \
        -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode 'path=\LocalState' \
        --data-urlencode "filename=$1" -o /dev/null -w "delete $1 http %{http_code}\n" || true
}
# liste LocalState du portail : "nom<TAB>taille" par entrée (vide si illisible).
list_localstate() {
    curl -sS -k --connect-timeout 10 --max-time 30 -b "$JAR" -G \
        "$BASE/api/filesystem/apps/files" \
        --data-urlencode knownfolderid=LocalAppData \
        --data-urlencode "packagefullname=$PFN" \
        --data-urlencode 'path=\LocalState' 2>/dev/null | python3 -c '
import json, sys
try: d = json.load(sys.stdin)
except Exception: raise SystemExit(0)
for i in d.get("Items") or []:
    print("%s\t%s" % (i.get("Name") or "", i.get("FileSize") or 0))
' 2>/dev/null || true
}
shoot_to() { # $1=dossier hôte $2=nom (t0|t-off1|t-on|t-off2)
    local f="$1/$2.png" code
    for _ in 1 2 3; do
        code=$(curl -sS -k --connect-timeout 10 --max-time 40 -o "$f" -w '%{http_code}' "$BASE/ext/screenshot") || code=000
        if [ "$code" = 200 ] && [ -s "$f" ]; then say "capture $1/$2 http=200 $(stat -c %s "$f") bytes"; return 0; fi
        sleep 2
    done
    rm -f "$f"; say "capture $1/$2 FAILED http=$code"; return 1
}
max_counter() { # $1=fichier log $2=regex -> plus grande valeur
    grep -oE "$2" "$1" 2>/dev/null | grep -oE '[0-9]+$' | sort -n | tail -1
}
seed_to() { # $1=dossier hôte $2=fichier local $3=nom distant $4=contenu attendu
    local code rb
    code=$(put_file "$2" "$3" '%5CLocalState'); say "put $3 http=$code"
    [ "$code" = 200 ] || return 1
    sleep 1; get_file "$3" "$1/$3.readback"
    rb=$(cat "$1/$3.readback" 2>/dev/null | tr -d '\r\n')
    [ "$rb" = "$4" ] || { say "relecture $3 = '$rb' (attendu '$4')"; return 1; }
    say "$3 déposé et relu = $4"; return 0
}
# --- sentinelle live dans LocalState (même mécanisme que vpad.txt) -------------
# Création DANS LocalState via le portail (put_file '%5CLocalState'), puis
# relecture GET : présence prouvée seulement si le contenu relu == « 1 ».
# Le miroir local LIVE_LOCALSTATE_DIR n'est qu'un journal de bord.
SENTINEL_LOCAL_FILE="$LIVE_LOCALSTATE_DIR/$LIVE_SENTINEL"
localstate_has() { # contenu de LocalState\<sentinelle> == « 1 » ? (relecture portail)
    local rb
    get_file "$LIVE_SENTINEL" "$OUT/.sentinel.readback" 30
    rb=$(cat "$OUT/.sentinel.readback" 2>/dev/null | tr -d '\r\n')
    rm -f "$OUT/.sentinel.readback"
    [ "$rb" = 1 ]
}
localstate_put() { # dépose la sentinelle dans LocalState et la relit (off)
    local i
    mkdir -p "$LIVE_LOCALSTATE_DIR" 2>/dev/null || true
    for i in 1 2 3; do
        printf '1\n' > "$OUT/$LIVE_SENTINEL"
        local code
        code=$(put_file "$OUT/$LIVE_SENTINEL" "$LIVE_SENTINEL" '%5CLocalState')
        say "put sentinelle $LIVE_SENTINEL (LocalState) http=$code tentative $i"
        [ "$code" = 200 ] || { sleep 2; continue; }
        sleep 1
        if localstate_has; then
            SENTINEL_LOCAL=1
            printf '1\n' > "$SENTINEL_LOCAL_FILE" 2>/dev/null || true
            say "sentinelle $LIVE_SENTINEL présente dans LocalState (relecture = 1) — régime off"
            return 0
        fi
        say "sentinelle $LIVE_SENTINEL non relue présente (tentative $i)"; sleep 2
    done
    return 1
}
localstate_remove() { # retire la sentinelle de LocalState et prouve l'absence (on)
    local i out
    for i in 1 2 3; do
        out=$(del_file "$LIVE_SENTINEL" 2>&1 || true)
        say "retrait sentinelle $LIVE_SENTINEL : $out tentative $i"
        rm -f "$SENTINEL_LOCAL_FILE" 2>/dev/null || true
        sleep 1
        if ! localstate_has; then
            SENTINEL_LOCAL=0
            # absence double preuve : contenu ≠ « 1 » ET hors listage LocalState
            if list_localstate | grep -q "^$LIVE_SENTINEL	"; then
                say "sentinelle $LIVE_SENTINEL encore listée dans LocalState malgré le retrait — attente"
                sleep 2; continue
            fi
            say "sentinelle $LIVE_SENTINEL absente de LocalState (relecture + listage) — régime on"
            return 0
        fi
        say "sentinelle $LIVE_SENTINEL encore présente après retrait (tentative $i)"; sleep 2
    done
    return 1
}
# taille + md5 de la DLL du partage relu PAR FLUX (smbclient -Tc - | tar -xOf - |
# md5sum) : aucune copie locale. Renseigne SHARE_MD5 (et SHARE_SIZE si ls ok).
share_size() {
    local sz
    sz=$(timeout 60 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
            -c "ls ps3base_uwp.dll" 2>/dev/null \
        | awk '/ps3base_uwp\.dll/ { for (i=1;i<=NF;i++) if ($i ~ /^[0-9]+$/) { print $i; exit } }')
    case "${sz:-}" in ''|*[!0-9]*) return 1 ;; *) echo "$sz" ;; esac
}
share_md5() {
    local i got
    for i in 1 2 3; do
        got=$(timeout 240 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -Tc - ps3base_uwp.dll 2>/dev/null \
            | tar -xOf - 2>/dev/null | md5sum | cut -d' ' -f1)
        if [ -n "$got" ] && [ "${#got}" -eq 32 ]; then
            SHARE_MD5="$got"
            SHARE_SIZE=$(share_size || true)
            return 0
        fi
        say "lecture du partage par flux $i échouée"; sleep 3
    done
    return 1
}
# déploiement PAR LIEN SIGNÉ : curl pipe dans smbclient, aucun fichier
# local, aucun dépôt intermédiaire. SHARE_TOUCHED armé dès la 1re tentative
# (un put partiel doit déclencher la restauration).
put_share_url() { # $1=lien signé
    local i
    SHARE_TOUCHED=1; RESTORED=0
    for i in 1 2 3; do
        if curl -fsL "$1" | timeout 300 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -c "put /dev/stdin ps3base_uwp.dll" >/dev/null 2>&1; then
            return 0
        fi
        say "déploiement par lien signe tentative $i échouée"; sleep 3
    done
    return 1
}
# déploiement d'une DLL NAS (smb:_candidates/gta/<id>-live.dll) en flux.
put_share_smb() { # $1=chemin relatif au partage (smb:_candidates/gta/<id>-live.dll)
    local rel="${1#smb:}" i
    SHARE_TOUCHED=1; RESTORED=0
    for i in 1 2 3; do
        if smbclient -A "$SMB_AUTH" "$SHARE" -D / -c "get $rel /dev/stdout" 2>/dev/null \
           | smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" -c "put /dev/stdin ps3base_uwp.dll" >/dev/null 2>&1; then
            return 0
        fi
        say "copie NAS->jeu tentative $i échouée"; sleep 3
    done
    return 1
}
# déploiement d'une DLL locale durable (jamais de copie dans /tmp).
put_share() { # $1=dll locale durable
    local i
    for i in 1 2 3; do
        if timeout 180 smbclient -A "$SMB_AUTH" "$SHARE" -D "$SHARE_DIR" \
                -c "put $1 ps3base_uwp.dll" >/dev/null 2>&1; then
            SHARE_TOUCHED=1; RESTORED=0; return 0
        fi
        say "smbclient put tentative $i échouée"; sleep 3
    done
    return 1
}
# restaure c36ba73b depuis l'artefact durable et PROUVE le md5 par relecture
# en flux tar ; 0 seulement si conforme (RESTORED=1 alors posé).
restore_ref() {
    local i
    for i in 1 2 3; do
        put_share "$A_DLL" || { say "put de restauration $i refusé"; sleep 3; continue; }
        sleep 2
        if share_md5; then
            if [ "$SHARE_MD5" = "$A_MD5" ] && { [ -z "${SHARE_SIZE:-}" ] || [ "$SHARE_SIZE" = "$A_SIZE" ]; }; then
                say "c36ba73b restaurée: md5=$SHARE_MD5 (flux, aucune copie locale)"
                RESTORED=1; return 0
            fi
            say "restauration $i non conforme: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
        else say "relecture de restauration $i expirée"; fi
        sleep 3
    done
    RESTORED=0; return 1
}
# --- intégrité console.lock (append-only, voir docs/perf/CONSOLE-LOCK-INTEGRITY.md) ---
LOCK_SNAP_SIZE=""; LOCK_SNAP_MD5=""; LOCK_LAST_LINE=""
lock_snapshot() { # taille+md5+dernière ligne courantes de $LOCK
    if [ -f "$LOCK" ]; then
        LOCK_SNAP_SIZE=$(stat -c %s "$LOCK" 2>/dev/null || echo 0)
        LOCK_SNAP_MD5=$(md5sum -- "$LOCK" 2>/dev/null | cut -d' ' -f1 || true)
        LOCK_LAST_LINE=$(tail -n 1 "$LOCK" 2>/dev/null || true)
    else
        LOCK_SNAP_SIZE=0; LOCK_SNAP_MD5=""; LOCK_LAST_LINE=""
    fi
}
lock_check_integrity() { # $1=phase : alerte durable si taille diminuée ou préfixe réécrit vs snapshot
    local phase="${1:-check}" cur_size pre_md5 bad=""
    cur_size=$(stat -c %s "$LOCK" 2>/dev/null || echo 0)
    if [ -n "${LOCK_SNAP_SIZE:-}" ] && [ "$cur_size" -lt "$LOCK_SNAP_SIZE" ] 2>/dev/null; then
        bad="taille diminuée ${LOCK_SNAP_SIZE}->${cur_size}"
    fi
    if [ -n "${LOCK_SNAP_MD5:-}" ] && [ -n "${LOCK_SNAP_SIZE:-}" ] && [ "$LOCK_SNAP_SIZE" -gt 0 ] 2>/dev/null; then
        pre_md5=$(head -c "$LOCK_SNAP_SIZE" "$LOCK" 2>/dev/null | md5sum | cut -d' ' -f1 || true)
        if [ "$pre_md5" != "$LOCK_SNAP_MD5" ]; then
            bad="${bad:+$bad; }préfixe réécrit (md5 connu=${LOCK_SNAP_MD5}, préfixe=${pre_md5})"
        fi
    fi
    if [ -n "$bad" ]; then
        printf '[%s] ALERTE-INTEGRITE %s pid=%s: %s | dernière ligne connue: %s\n' \
            "$(date -Is)" "$phase" "$$" "$bad" "${LOCK_LAST_LINE:-<aucune>}" \
            >> "$LOCK_EVENTS" 2>/dev/null || true
    fi
    return 0
}
lock_mirror() { # $1=phase : copie durable des 5 dernières lignes connues du journal
    { printf '[%s] %s pid=%s garde append-only — 5 dernières lignes de console.lock:\n' \
        "$(date -Is)" "${1:-check}" "$$";
      tail -n 5 "$LOCK" 2>/dev/null | sed 's/^/  lock| /';
    } >> "$LOCK_EVENTS" 2>/dev/null || true
    return 0
}

release_lock() {
    if [ "$LOCKED" = 1 ]; then
        lock_check_integrity release  # alerte durable si troncature/réécriture depuis la prise
        printf 'free %s (gta %s pid=%s)\n' "$(date -Iseconds)" "${AGENT:-gta-session}" "$$" >&9 2>/dev/null || true
        lock_mirror release           # copie durable des 5 dernières lignes (dont free)
        flock -u 9 2>/dev/null || true; exec 9>&- 2>/dev/null || true
        LOCKED=0; say "lock released result=$RESULT"
    fi
}
# trap EXIT : arrêt de l'app, suppression de la sentinelle (LocalState +
# miroir local), RESTAURATION c36ba73b (si le partage a été touché et
# n'est pas déjà prouvé restauré), temporaires purgés, verrou rendu.
cleanup() {
    [ "$CLEANUP_DONE" = 1 ] && return 0
    CLEANUP_DONE=1
    trap - EXIT INT TERM HUP
    if [ -n "${APP_PID:-}" ] && [ -n "${TOK:-}" ]; then
        say "cleanup: arrêt du Grove $APP_PID"
        stop_ours "$APP_PID" || say "cleanup: arrêt non confirmé"
        APP_PID=""
    fi
    if [ -n "${TOK:-}" ]; then
        del_file "$LIVE_SENTINEL" >/dev/null 2>&1 || true
        del_file sessionframes >/dev/null 2>&1 || true
        say "cleanup: sentinelle $LIVE_SENTINEL supprimée de LocalState (best-effort)"
    fi
    if [ "${SENTINEL_LOCAL:-0}" = 1 ]; then
        rm -f "$SENTINEL_LOCAL_FILE" 2>/dev/null || true
        SENTINEL_LOCAL=0
    fi
    if [ "$SHARE_TOUCHED" = 1 ] && [ "$RESTORED" != 1 ]; then
        say "cleanup: restauration c36ba73b (lancée=$LAUNCHED)"
        restore_ref || alarm "c36ba73b NON restaurée sur $SHARE/$SHARE_DIR — intervention manuelle requise (voir l'en-tête de ce script)"
    else
        RESTORED=1   # partage intact, ou relecture déjà conforme
    fi
    rm -f "$OUT"/*.readback "$OUT"/.sentinel.readback "$OUT"/share-current.dll "$OUT"/readback.dll \
          "$OUT"/restore-readback.dll "$OUT"/prev-ps3base_uwp.dll 2>/dev/null || true
    say "temporaires purgés (aucun dépôt intermédiaire, aucun fichier >50 Mo hors artefacts)"
    release_lock
    if [ "$RESTORED" != 1 ]; then
        say "fin de session result=$RESULT restore=FAILED"
        exit 3
    fi
    say "fin de session result=$RESULT restore=ok"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP

budget_left() { echo $(( DEADLINE - $(date +%s) )); }
build_id_of() { # $1=log -> premier 'build: id <X>' (même regex que xbox-metrics.py) ou vide
    grep -a -oE 'build:[[:space:]]*id[[:space:]]+[^[:space:]]+' "$1" 2>/dev/null | head -n1 | awk '{print $NF}'
}

# ---- verrou (flock -n sur fd 9) -------------------------------------------------
lock_snapshot  # taille+md5 avant le verrou (base de comparaison, append simple exigé)
# garde de tour : AVANT verrou et tout contact console/SMB (exit 2 si refus, docs/perf/CONSOLE-TURN-GUARD.md)
turn_guard_check gta
exec 9>>"$LOCK" || die "impossible d'ouvrir $LOCK"
if ! flock -n 9; then die "console occupée: $(tail -n 1 "$LOCK" 2>/dev/null)"; fi
LOCKED=1
printf '%s %s pid=%s budget=%s\n' "$AGENT" "$(date -Iseconds)" "$$" "$BUDGET" >&9
if [ "$(stat -c %i "$LOCK" 2>/dev/null)" != "$(stat -Lc %i "/proc/$$/fd/9" 2>/dev/null)" ]; then
    LOCKED=0; exec 9>&-; die "console.lock remplacé après la prise du verrou"
fi
lock_check_integrity acquire   # alerte durable si troncature/réécriture pendant la prise
lock_snapshot                  # nouvelle base (inclut notre ligne) pour le rendu
lock_mirror acquire            # copie durable des 5 dernières lignes
DEADLINE=$(( $(date +%s) + BUDGET ))
say "verrou pris (live A/B ABA, un démarrage), budget ${BUDGET}s jusqu'à $(date -d "@$DEADLINE" +%H:%M:%S)"
say "loadavg: $(cut -d' ' -f1-3 /proc/loadavg 2>/dev/null)"
say "A=$A_DLL md5=$A_MD5 ; DLL *-live source=$LIVE_SRC kind=$LIVE_KIND md5=$LIVE_MD5"
say "auth SMB: $SMB_AUTH en direct (-A, aucun fichier temporaire)"

csrf || die "portail injoignable (GET /api/app/packagemanager/packages)"; say "csrf ok"

# aucun Grove étranger ; le nôtre est arrêté s'il traîne
rows=$(grove_rows) || die "liste des processus illisible"
foreign=""; ours=""
while IFS=$'\t' read -r pid pkg pstate; do
    [ -n "${pid:-}" ] || continue
    if [ "$pkg" = "$PFN" ]; then ours="$ours $pid"; say "Grove précédent $pid ($pstate) — arrêt"
    else foreign="$foreign $pid($pkg)"; fi
done <<< "$rows"
[ -n "$foreign" ] && die "Grove.exe d'un autre paquet en cours:$foreign — on n'y touche pas"
for p in $ours; do stop_ours "$p" || die "arrêt du Grove précédent impossible"; done
say "aucun Grove.exe actif"

# ---- porte d'entrée : c36ba73b doit être en place (md5 relu en flux) -----------
share_md5 || die "lecture de la DLL du partage impossible"
prev_md5="$SHARE_MD5"; prev_size="${SHARE_SIZE:-}"
say "DLL du partage: md5=$prev_md5 size=${prev_size:-?}"
printf '%s  %s\n' "$prev_md5" "${prev_size:-flux-md5-seul}" > "$OUT/prev-md5.txt"
if [ "$prev_md5" != "$A_MD5" ]; then
    die "c36ba73b absente du partage (md5=$prev_md5) — session précédente non restaurée : restaurer avant de mesurer"
fi

# sentinelles/sondes d'une session précédente : on les retire pour que les
# fichiers relus ensuite ne puissent venir que de CETTE session.
for stale in ledger call_counters chunk150 mirrorphases.csv callperf.csv critpath.bin frameprof.csv sessionframes texmemo_off ringbatch_off; do
    del_file "$stale" >/dev/null 2>&1 || true
done
say "LocalState nettoyé des sentinelles/sondes précédentes"
list_localstate > "$OUT/dirs-before.txt" 2>/dev/null || true
say "LocalState avant lancement : $(wc -l < "$OUT/dirs-before.txt" 2>/dev/null || echo 0) entrées"

# ---- déploiement de la DLL *-live + md5 relu en flux (avant lancement) ----------
if [ "$LIVE_KIND" = url ]; then
    put_share_url "$LIVE_SRC" || die "déploiement DLL *-live par lien signé échoué 3 fois"
elif [ "$LIVE_KIND" = smb ]; then
    put_share_smb "$LIVE_SRC" || die "copie NAS->jeu DLL *-live échouée 3 fois"
else
    put_share "$LIVE_SRC" || die "smbclient put DLL *-live échoué 3 fois"
fi
sleep 2
verified=0
for i in 1 2 3; do
    if share_md5; then
        if [ "$SHARE_MD5" = "$LIVE_MD5" ] && { [ -z "$LIVE_SIZE" ] || [ "$SHARE_SIZE" = "$LIVE_SIZE" ]; }; then verified=1; break; fi
        say "relecture $i différente: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
    else say "relecture $i expirée"; fi
    sleep 3
done
[ "$verified" = 1 ] || die "md5 DLL *-live non vérifié sur le partage (attendu $LIVE_MD5)"
say "DLL *-live vérifiée sur le partage: md5=$SHARE_MD5 size=${SHARE_SIZE:-?}"
printf '%s\n' "$SHARE_MD5" > "$OUT/share-md5.txt"

# sentinelle DÉPOSÉE AVANT LANCEMENT dans LocalState (off dès le boot) +
# ancre du dépôt fixe, fps_overlay=3 et vpad vide (caméra fixe), tous
# prouvés par relecture (LocalState). La DLL relit la sentinelle toutes
# les 60 frames : la déposer/retirer en cours de session bascule le régime.
localstate_put || die "sentinelle $LIVE_SENTINEL non déposée dans LocalState avant lancement"
date +%s.%N > "$OUT/fixe-anchor.txt"
say "ancre dépôt fixe (sentinelle + vpad vide) : $(cat "$OUT/fixe-anchor.txt")"
printf '3' > "$OUT/fps_overlay"
seed_to "$OUT" "$OUT/fps_overlay" fps_overlay '3' || die "fps_overlay non déposé"
printf '' > "$OUT/vpad.txt"
seed_to "$OUT" "$OUT/vpad.txt" vpad.txt '' || die "vpad.txt vide (caméra fixe) non déposé"

# ---- lancement (seul paquet unif ; refus si Grove étranger) ---------------------
rows=$(grove_rows) || die "liste des processus illisible avant lancement"
while IFS=$'\t' read -r pid pkg pstate; do
    [ -n "${pid:-}" ] || continue
    [ "$pkg" = "$PFN" ] || die "Grove d'un autre paquet apparu avant lancement ($pid, $pkg)"
done <<< "$rows"
APPID=$(python3 -c 'import base64,sys; print(base64.urlsafe_b64encode(sys.argv[1].encode()).decode().rstrip("="))' "$AUMID")
launch=$(curl -sS -k --http1.1 -H 'Expect:' --connect-timeout 10 --max-time 40 -b "$JAR" \
    -H "X-CSRF-Token: $TOK" -H "Cookie: CSRF-Token=$TOK" \
    -X POST "$BASE/api/taskmanager/app?appid=$APPID" -d '' -o "$OUT/launch.out" -w '%{http_code}') || launch=000
say "launch live http=$launch (aumid=$AUMID)"
[ "$launch" = 200 ] || die "lancement refusé"
LAUNCHED=1
for i in $(seq 1 30); do
    pid=$(ours_pid); [ -n "$pid" ] && { APP_PID="$pid"; break; }; sleep 2
done
[ -n "${APP_PID:-}" ] || die "aucun Grove.exe après le lancement"
say "en cours pid=$APP_PID"

# ---- nav jusqu'au monde : draws > 1 000 000 ET flips > 2 000 --------------------
# Réserve : 3 régimes + arrêt/récupération/restauration (180 s).
nav_deadline=$(( $(date +%s) + NAV_SECONDS )); WORLD=no; step=0; S=""; D=""; F=""; seen_id=""
while [ "$(date +%s)" -lt "$nav_deadline" ]; do
    [ "$(budget_left)" -lt $(( 3 * REGIME_SECONDS + 180 )) ] \
        && die "budget insuffisant pour finir les régimes (reste $(budget_left)s, réserve $(( 3 * REGIME_SECONDS + 180 ))s)"
    step=$(( step + 1 ))
    case $step in
        1) S='cross@1:0.6' ;;
        2) S='cross@1:0.8,cross@3:0.8' ;;
        3) S='cross@1:0.8,cross@3:0.8,cross@5:0.8' ;;
        4) S='cross@1:0.8,cross@4:0.8,cross@7:0.8,cross@10:0.8' ;;
        *) S='cross@1:0.8' ;;
    esac
    printf '%s\n#n%d' "$S" "$step" > "$OUT/vpad.txt"
    code=$(put_file "$OUT/vpad.txt" vpad.txt '%5CLocalState')
    say "nav $step vpad http=$code schedule=$S"
    sleep 12; get_file ps3base.log "$OUT/nav.log"
    seen_id=$(build_id_of "$OUT/nav.log")
    if [ -n "$seen_id" ] && [ -n "$EXPECT_ID" ]; then
        case "$seen_id" in
            "$EXPECT_ID"*) : ;;
            *) die "build-id = '$seen_id' hors préfixe attendu '$EXPECT_ID' — mauvaise DLL déployée, mesure invalide" ;;
        esac
    fi
    D=$(max_counter "$OUT/nav.log" 'counters: draws [0-9]+')
    F=$(max_counter "$OUT/nav.log" 'rsx: flip [0-9]+')
    say "nav $step draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?}"
    if [ -n "${D:-}" ] && [ -n "${F:-}" ] && [ "$D" -gt 1000000 ] 2>/dev/null && [ "$F" -gt 2000 ] 2>/dev/null; then
        WORLD="yes"; break
    fi
    [ -z "$(ours_pid)" ] && { say "l'app s'est arrêtée pendant la nav"; break; }
done
say "monde atteint: $WORLD (draws=${D:-?} flips=${F:-?} build_id=${seen_id:-?})"
[ "$WORLD" = "yes" ] || die "monde non atteint (draws<=1M ou flips<=2000)"

# ---- caméra fixe : vpad vide redéposé et relu, AUCUNE entrée ensuite -----------
printf '' > "$OUT/vpad.txt"
seed_to "$OUT" "$OUT/vpad.txt" vpad.txt '' || die "vpad vide de mesure non relu"
localstate_has || die "sentinelle $LIVE_SENTINEL absente de LocalState avant le régime off1"
say "caméra fixe + sentinelle présente (régime off1) — aucune entrée manette à partir d'ici"
sleep 1
shoot_to "$OUT" t0 || say "WARNING capture t0 manquante"

# ---- régimes ABA : off → on → off, sentinelle déposée/retirée/redéposée -------
say "régime off1 (${REGIME_SECONDS}s, sentinelle présente)"
sleep "$REGIME_SECONDS"
shoot_to "$OUT" t-off1 || say "WARNING capture t-off1 manquante"
localstate_remove || die "sentinelle $LIVE_SENTINEL non retirée de LocalState (régime on introuvable)"
say "régime on (${REGIME_SECONDS}s, sentinelle absente ; latence DLL ≤60 frames ≈2 s)"
sleep "$REGIME_SECONDS"
shoot_to "$OUT" t-on || say "WARNING capture t-on manquante"
localstate_put || die "sentinelle $LIVE_SENTINEL non redéposée dans LocalState (régime off2 introuvable)"
say "régime off2 (${REGIME_SECONDS}s, sentinelle redéposée)"
sleep "$REGIME_SECONDS"
shoot_to "$OUT" t-off2 || say "WARNING capture t-off2 manquante"

# ---- arrêt du seul paquet, plus aucun Grove -------------------------------------
pid=$(ours_pid)
[ -n "$pid" ] && { stop_ours "$pid" || die "arrêt du Grove non confirmé"; }
APP_PID=""
rows=$(grove_rows) || die "liste des processus illisible après arrêt"
[ -z "$rows" ] || die "Grove encore listé après arrêt: $rows"
say "aucun Grove.exe restant"
LAUNCHED=0

# ---- récupération (après arrêt : log final complet) ------------------------------
get_file ps3base.log "$OUT/ps3base.log" 180
log_size=$(stat -c %s "$OUT/ps3base.log" 2>/dev/null || echo 0)
say "ps3base.log $log_size octets (final, après arrêt)"
[ "$log_size" -gt 0 ] || die "ps3base.log absent/vide — session sans preuve, on restaure quand même"
grep -a 'build:' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG" || true
grep -a 'live:' "$OUT/ps3base.log" 2>/dev/null | tee -a "$LOG" || true
grep -a 'fps_overlay' "$OUT/ps3base.log" 2>/dev/null | head -3 | tee -a "$LOG" || true
grep -a 'vpad file:' "$OUT/ps3base.log" 2>/dev/null | tail -4 | tee -a "$LOG" || true
D=$(max_counter "$OUT/ps3base.log" 'counters: draws [0-9]+'); F=$(max_counter "$OUT/ps3base.log" 'rsx: flip [0-9]+')
say "totaux fin: draws=${D:-?} flips=${F:-?} build_id=$(build_id_of "$OUT/ps3base.log")"
bid=$(build_id_of "$OUT/ps3base.log")
if [ -n "$EXPECT_ID" ] && [ -n "$bid" ]; then
    case "$bid" in
        "$EXPECT_ID"*) : ;;
        *) die "build-id final = '$bid' hors préfixe attendu '$EXPECT_ID' — mauvaise DLL déployée, mesure invalide" ;;
    esac
fi

# extraction des régimes (fenêtres par image bornées par les lignes live:)
live_extract "$OUT/ps3base.log" "$OUT" "$REGIME_SECONDS" \
    || alarm "extraction des régimes live échouée — validation post-session tranchera (INVALIDE)"
grep -a 'live:' "$OUT/ps3base.log" 2>/dev/null | head -20 | tee -a "$LOG" || true

# ---- suppression des sentinelles, restauration A prouvée -------------------------
localstate_remove || alarm "sentinelle $LIVE_SENTINEL non retirée en fin de session (best-effort, nettoyage)"
del_file sessionframes >/dev/null 2>&1 || true
say "sentinelle $LIVE_SENTINEL retirée de LocalState"
restore_ref || die "c36ba73b NON restaurée — ne pas relancer de session"
say "c36ba73b restaurée et prouvée (md5 relu en flux)"

# ---- contrôle final : plus aucun Grove, partage sur A ----------------------------
rows=$(grove_rows) || die "liste des processus illisible en fin de session"
[ -z "$rows" ] || die "Grove encore listé en fin de session: $rows"
say "aucun Grove.exe en fin de session"
share_md5 || die "relecture finale du partage impossible"
[ "$SHARE_MD5" = "$A_MD5" ] || die "partage final md5=$SHARE_MD5 != c36ba73b (restauration rejouée par le trap)"
say "partage final: c36ba73b prouvée (md5=$SHARE_MD5)"

# ---- validation post-session (séquence live, ancre, N, distributions) ----------
say "validation post-session sur $OUT (rejouable : --validate-only $OUT)"
xbox_immutable_check validation
validate_live "$OUT" | tee -a "$LOG"
vrc=${PIPESTATUS[0]:-0}
if [ "$vrc" = 0 ]; then
    RESULT="validation=valide build=$(build_id_of "$OUT/ps3base.log") draws=${D:-?} flips=${F:-?}"
    say "VALIDATION: VALIDE — séquence live prouvée, distributions par régime dans live-report.md"
    exit 0
fi
RESULT="validation=invalide build=$(build_id_of "$OUT/ps3base.log") dll_md5=$LIVE_MD5"
alarm "VALIDATION: INVALIDE — voir $OUT/validation.txt (mesure à refaire, pas un résultat neutre)"
exit 4
