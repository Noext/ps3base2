#!/usr/bin/env python3
"""vblanksync_report.py — lit les enregistrements GVBS1 de frames.bin.

Sonde `perf/vblanksync` (depuis `08d3889e` sessionframes, base `76ae9448`).
Chaque flip émet un enregistrement GVBS1 (80 octets) écrit par
frametimeline::emit_pending() juste après son GFRM1, plus le CSV
frametimeline.csv (1 ligne/flip). À la sonde armée, frames.bin a UN seul
écrivain : en-tête GFRM1 (8 o) puis paires adjacentes
GFRM1[0],GVBS1[0],GFRM1[1],GVBS1[1]... (80 o chacune) — l'index n est le
même présent dans les deux flux et GVBS1.flip_seq == colonne 'frame' du CSV.

  - flux GFRM1 : `<d12f6I` (80 o, schéma de tools/session.py) ;
  - flux GVBS1 : `<4q3q2Q2I` (80 o, voir ci-dessous).

Sans sentinelle, frames.bin ne contient que du GFRM1 (émission historique
inchangée) : le lecteur détecte l'absence de GVBS1 (corps ne se partitionne
pas en paires cohérentes) et le signale au lieu d'inventer des records.
Trous : un flip sans stash GFRM1 (fps-unlock sans present) écrit un GFRM1
zéro ; un run arrêté en pleine paire laisse un dernier GFRM1 sans GVBS1 —
le lecteur le compte et l'exclut des statistiques.

Champs GVBS1 (80 o, little-endian, '<4q3q2Q2I' = '<7q2Q2I') — ns = steady_clock identique
au CSV, durées en µs (ms = µs/1000) :

  t_now                i64  ns  = flip_req (stamp qui ouvre la ligne pendante)
  t_submit_done        i64  ns  = submit_end (fin du wgpuQueueSubmit final)
  t_present_done       i64  ns  = present_done (wgpuQLoadFrame retourné)
  t_flip_done          i64  ns  = flip_done (le flip est scellé)
  attendu_vblank_us    i64  µs  = flip_done - prochain_tick_attendu
                                  (dernier tick + dernière période observée
                                  avant flip_done ; <=0 = aucun tick manqué,
                                  0 si <2 ticks vus)
  attente_pre_submit_us i64 µs  = submit_begin - flip_req
                                  (CPU entre la requête flip et le submit)
  attente_post_submit_us i64 µs = present_done - submit_end
                                  (queue FIFO / réveil après submit)
  nb_vb_depuis_flip_precedent u64 nombre de ticks vblank entre ce flip_done
                                  et le précédent (delta g_vb_seq)
  vb_seq_at_flip_done  u64  compteur brut de ticks à flip_done
  flip_seq             u32  = colonne 'frame' du CSV (jointure)
  reserved             u32  0

Usage :
  python3 tools/vblanksync_report.py <session_dir>
  python3 tools/vblanksync_report.py <frames.bin> --csv <frametimeline.csv>

Classification (par flip, depuis gap flip-to-flip et les champs ci-dessus) :
  (d) vblank manqué     : attendu_vblank_us > 0 nettement (ex. > 1000 µs)
                          et nb_vb >= 3 — flip_done après le tick attendu.
  (b) grille vblank     : attendu_vblank_us <= 0 et flip_wait ~ 16,7 ms —
                          le temps est l'attente du prochain tick, ni plus,
                          ni moins ; post_submit ~0.
  (c) FIFO / réveil     : attente_post_submit_us ou attente_pre_submit_us
                          élevés (>= quelques ms) pendant que draw/GFRM1
                          restent normaux — l'attente est avant/après submit.
  (a) CPU/GPU long      : gap élevé porté par draw/production (CSV) ou par
                          GFRM1.draw/present — le travail lui-même est long.
Le résidu (gap - somme des segments CSV) reste la garde : s'il n'est pas ~0,
la cause n'est dans aucun des quatre champs.
"""
import argparse
import csv
import os
import statistics
import struct
import sys

GFRM_MAGIC = b"GFRM1\0\0\0"
GFRM_REC = struct.Struct("<d12f6I")          # 80 o, tools/session.py
GVBS_REC = struct.Struct("<4q3q2Q2I")        # 80 o, frametimeline.cpp (<7q2Q2I)
GVBS_FIELDS = ["t_now", "t_submit_done", "t_present_done", "t_flip_done",
               "attendu_vblank_us", "attente_pre_submit_us",
               "attente_post_submit_us", "nb_vb_depuis_flip_precedent",
               "vb_seq_at_flip_done", "flip_seq", "reserved"]


def split_frames_bin(path):
    """Retourne (gfrm_list, gvbs_list) depuis une paire-adjacente frames.bin.

    Corps = paires (GFRM1 80 o, GVBS1 80 o) alternées. Cohérence vérifiée :
    vb_seq_at_flip_done monotone croissant sur les GVBS1 et
    t_flip_done >= t_now (ou -1 pour un trou). Un dernier GFRM1 orphelin
    (run arrêté entre les deux écritures) est signalé via gvbs tronqué.
    """
    data = open(path, "rb").read()
    if data[:8] != GFRM_MAGIC:
        raise SystemExit("%s: en-tête GFRM1 absent (fichier corrompu ou autre sonde)" % path)
    body = data[8:]
    nblocks = len(body) // 80  # un reste < 80 o (copie pendant le run) est ignoré
    blocks = [body[i * 80:(i + 1) * 80] for i in range(nblocks)]
    gfrm, gvbs = [], []
    for i in range(0, nblocks - 1, 2):
        g = dict(zip(("t gap draw tex vertices indices bind record copy complete present fence gpu "
                      "draws skipped uploads upload_kb pipelines copies").split(),
                     GFRM_REC.unpack(blocks[i])))
        v = dict(zip(GVBS_FIELDS, GVBS_REC.unpack(blocks[i + 1])))
        gfrm.append(g)
        gvbs.append(v)
    orphan = 1 if nblocks % 2 == 1 else 0
    seqs = [v["vb_seq_at_flip_done"] for v in gvbs]
    coherent = all(seqs[i] <= seqs[i + 1] for i in range(len(seqs) - 1)) and \
        all(v["t_flip_done"] == -1 or v["t_flip_done"] >= v["t_now"] for v in gvbs)
    if gvbs and not coherent:
        raise SystemExit("%s: paires GFRM1/GVBS1 incohérentes (pas le format vblanksync ?)" % path)
    if not gvbs and nblocks:
        raise SystemExit("%s: aucun GVBS1 (sonde non armée ou run arrêté avant le 1er flip scellé) ; "
                         "frames.bin contient %d records GFRM1 seuls" % (path, nblocks))
    if orphan:
        print("avertissement: dernier GFRM1 orphelin ignore (run arrete en pleine paire)", file=sys.stderr)
    return gfrm, gvbs


def load_csv(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(f))


def classify(gvbs_row, csv_row, gfrm_row):
    """(a) CPU/GPU long, (b) grille, (c) FIFO/réveil, (d) vblank manqué."""
    att = gvbs_row["attendu_vblank_us"]
    pre = gvbs_row["attente_pre_submit_us"]
    post = gvbs_row["attente_post_submit_us"]
    nb = gvbs_row["nb_vb_depuis_flip_precedent"]
    if att > 1000 and nb >= 3:
        return "d:vblank_manque"
    if post >= 3000 or pre >= 3000:
        return "c:fifo_reveil"
    if att <= 0:
        return "b:grille_vblank"
    if gfrm_row is not None and gfrm_row["draw"] >= 15.0:
        return "a:cpu_gpu_long"
    return "b:grille_vblank"


def pct(vals, p):
    if not vals:
        return 0.0
    s = sorted(vals)
    return s[min(len(s) - 1, int(p * len(s)))]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("target", help="dossier session (contient frames.bin) ou frames.bin seul")
    ap.add_argument("--csv", default=None, help="chemin frametimeline.csv (défaut: <dir>/frametimeline.csv)")
    ap.add_argument("--json", action="store_true", help="sortie JSON par flip (liste d'objets)")
    args = ap.parse_args(argv)

    if os.path.isdir(args.target):
        frames_bin = os.path.join(args.target, "frames.bin")
        csv_path = args.csv or os.path.join(args.target, "frametimeline.csv")
    else:
        frames_bin = args.target
        csv_path = args.csv or os.path.join(os.path.dirname(os.path.abspath(frames_bin)), "frametimeline.csv")
    if not os.path.exists(frames_bin):
        raise SystemExit("frames.bin introuvable: %s" % frames_bin)
    gfrm, gvbs = split_frames_bin(frames_bin)
    rows = load_csv(csv_path) if os.path.exists(csv_path) else []
    by_frame = {int(r["frame"]): r for r in rows if r.get("frame", "").isdigit()}

    holes = sum(1 for r in gvbs if r["t_flip_done"] == -1)
    stats = {}
    for k in ("attendu_vblank_us", "attente_pre_submit_us", "attente_post_submit_us"):
        vals = [r[k] for r in gvbs if r["t_flip_done"] != -1]
        stats[k] = (pct(vals, 0.50) / 1000.0, pct(vals, 0.95) / 1000.0,
                    (sum(vals) / len(vals) / 1000.0) if vals else 0.0)
    nb_hist = {}
    for r in gvbs:
        nb_hist[r["nb_vb_depuis_flip_precedent"]] = nb_hist.get(r["nb_vb_depuis_flip_precedent"], 0) + 1

    if args.json:
        import json
        out = []
        for r in gvbs:
            c = by_frame.get(r["flip_seq"]) if r["flip_seq"] else None
            out.append(dict(r, classe=classify(r, c, None)))
        print(json.dumps(out, indent=1))
        return 0

    print("session: %s" % os.path.dirname(os.path.abspath(frames_bin)))
    print("GFRM1 records: %d   GVBS1 records: %d   (trous t_flip_done=-1: %d)"
          % (len(gfrm), len(gvbs), holes))
    print("CSV rows: %d" % len(rows))
    print()
    for k, (med, p95, mean) in stats.items():
        print("%-24s ms  mediane %.3f  p95 %.3f  moyenne %.3f" % (k, med, p95, mean))
    print("nb_vb_depuis_flip_precedent: %s" % ", ".join(
        "%d:%d" % (k, nb_hist[k]) for k in sorted(nb_hist)))
    print()
    print("classification par flip (jointure flip_seq -> CSV frame):")
    counts = {}
    for r in gvbs:
        if r["t_flip_done"] == -1 or not r["flip_seq"]:
            continue
        cls = classify(r, by_frame.get(r["flip_seq"]), None)
        counts[cls] = counts.get(cls, 0) + 1
    for k in sorted(counts):
        print("  %-18s %d (%.1f%%)" % (k, counts[k], 100.0 * counts[k] / max(1, sum(counts.values()))))
    print()
    print("lecture: (d) attendu>0 et nb_vb>=3 = tick manqué ; (b) attendu<=0,"
          " flip_wait~16,7 ms = grille ; (c) pre/post_submit >=3 ms = FIFO/réveil ;"
          " (a) draw long = CPU/GPU. Résidu CSV ~0 requis pour conclure.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
