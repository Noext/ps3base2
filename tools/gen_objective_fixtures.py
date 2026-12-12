#!/usr/bin/env python3
"""Génère les fixtures synthétiques objective (parfaite + presque parfaite).
Aucun run hardware : données construites à la main, cohérentes entre outils."""
import hashlib, os, struct, sys

MAGIC = b"GFRM1\x00\x00\x00"
REC = struct.Struct("<d12f6I")
REF_BUILD = "ref0001a"
CAND_BUILD = "cand002b"
MD5_REF = "a" * 32
MD5_CAND = "b" * 32
VPAD = "ly-@0.20:62,cross@63:62,lx-@63:62"   # marche 60 s + conduite 60 s (XBOX-INPUT-SCENARIO §3)
T_INJ = 10.0          # injection ly- à t=10.0 dans les logs
WIN_LO = T_INJ + 0.20 + 5.0   # 15.20 — convention verdict/two-session
WIN_HI = T_INJ + 0.20 + 62.0  # 72.20

def hostile_gap(i):
    """Gap hostile déterministe (<33,4) pour l'image i ; image 900 = 52 ms si hostile."""
    if hostile_gap.bad and i == 900:
        return 52.0
    return 16.0 + ((i * 37) % 170) / 10.0   # 16.0..32.9

def make_frames(path, n, t0, hostile):
    hostile_gap.bad = hostile
    t = t0
    rows = []
    with open(path, "wb") as f:
        f.write(MAGIC)
        for i in range(n):
            gap = hostile_gap(i)
            if i > 0:
                t += gap / 1000.0
            draw = 12.0 + (i % 7) * 0.5
            tex, vert, idx, bind, record = draw*0.4, draw*0.3, draw*0.2, draw*0.1, draw*0.05
            copy, complete, present = 0.5, 0.8, 1.2
            fence = gpu = 0.0   # D3D12-seul : attendu, l'outil le signale
            draws, skipped, uploads, upload_kb, pipelines, copies = 120, 0, 2, 16, 0, 1
            f.write(REC.pack(t, gap, draw, tex, vert, idx, bind, record,
                             copy, complete, present, fence, gpu,
                             draws, skipped, uploads, upload_kb, pipelines, copies))
            rows.append((t, gap))
    return rows

FT_HEADER = ("frame,buffer,flip_seq,prod_first_ns,prod_last_ns,put_first,put_last,"
             "put_first_ns,put_last_ns,draw_first_ns,draw_last_ns,submit_begin_ns,"
             "submit_end_ns,flip_req_ns,present_done_ns,flip_done_ns,vb_before_ns,"
             "vb_after_ns,packets,draws,production_ms,guest_put_span_ms,draw_ms,"
             "gap_draw_to_submit_ms,submit_span_ms,present_tail_ms,"
             "gap_submit_to_flipreq_ms,flip_wait_ms,vblank_align_ms,vblank_lag_ms,"
             "gap_ms,put_wait_us,sema_wait_us,sync_wait_us,stageu_us,submit_us,"
             "live_flush_us,sum_segments_ms,residual_ms")

def make_frametimeline(path, rows, hostile):
    """Un CSV par image : prod 8 ms, gap prod->draw 2 ms, draw 10 ms,
    gap draw->flip 1 ms, flip_wait 0, vblank_align = flip_done-vb_before.
    Identité sonde : sum_segments + residual = gap, residual = 0."""
    lines = [FT_HEADER]
    prev_flip = None
    for i, (t, gap) in enumerate(rows):
        flip_done = t * 1000.0
        prod_first = flip_done - 21.0
        prod_last = prod_first + 8.0
        draw_first = prod_last + 2.0
        draw_last = draw_first + 10.0
        flip_req = draw_last + 1.0
        vb_before = flip_done
        vb_after = flip_done + 16.683
        gap_ms = 0.0 if prev_flip is None else flip_done - prev_flip
        sum_seg = gap_ms
        residual = 0.0
        row = [str(i), "0", str(i),
               "%d" % round(prod_first*1e6), "%d" % round(prod_last*1e6), "0", "0",
               "%d" % round(prod_first*1e6), "%d" % round(prod_last*1e6),
               "%d" % round(draw_first*1e6), "%d" % round(draw_last*1e6),
               "%d" % round(draw_last*1e6), "%d" % round(draw_last*1e6),
               "%d" % round(flip_req*1e6), "%d" % round(flip_done*1e6),
               "%d" % round(flip_done*1e6), "%d" % round(vb_before*1e6),
               "%d" % round(vb_after*1e6), "100", "120",
               "8.000", "8.000", "10.000", "0.000", "0.000", "0.000", "1.000",
               "0.000", "16.683", "0.000", "%.3f" % gap_ms,
               "0", "0", "0", "0", "0", "0", "%.3f" % sum_seg, "%.3f" % residual]
        lines.append(",".join(row))
        prev_flip = flip_done
    open(path, "w").write("\n".join(lines) + "\n")

def make_log(path, build, md5, n_flips_blocks=30, hostile_block=None):
    """blocs rsx: flip toutes les 2 s (delta 60 @30fps), drawprof2 + counters."""
    L = []
    L.append("P %.3f [    1] ps3base: build: id %s" % (0.0, build))
    L.append("P %.3f [    2] vpad file: ly- at 0.20s for 62.00s" % T_INJ)
    L.append("P %.3f [    3] deploy: md5=%s" % (T_INJ + 0.1, md5))
    L.append("P %.3f [    4] pipelines 42 (created 42)" % (WIN_LO + 1.0))
    counter = 0
    t = WIN_LO - 2.0
    for b in range(n_flips_blocks + 2):
        if b > 0:
            counter += 60
        worst = 30.0
        over50 = 0
        if hostile_block is not None and b == hostile_block:
            worst, over50 = 52.0, 1
        L.append("P %.3f [  100] rsx: flip %d (buffer 0) worst %.1f ms, >50ms %d, >100ms 0"
                 % (t, counter, worst, over50))
        L.append("P %.3f [  101] drawprof2: renderer draw: before mirror 12000.0 us, mirror 4000.0 us (per draw, %d draws)"
                 % (t, counter * 120))
        L.append("P %.3f [  102] wgpu: counters: draws %d frame %d" % (t, counter * 120, counter))
        L.append("P %.3f [  103] vblank sonde 5s: n=300 flips=60 vblanks/flip=2.000 intervalle ms min 33.3 moy 33.4 max 33.4" % t)
        t += 2.0
    open(path, "w").write("\n".join(L) + "\n")

def make_session(root, label, hostile):
    """root/{A,B}/ : A=ref imparfait, B=cand quasi/parfait (1800 intervalles fenêtre)."""
    os.makedirs(os.path.join(root, "A"), exist_ok=True)
    os.makedirs(os.path.join(root, "B"), exist_ok=True)
    # --- Bras B (candidat) : 1800 intervalles dans la fenêtre [15.20, 72.20] ---
    # t démarre à WIN_LO ; 1800 gaps ≤32.9 -> ~43 s < 57 s : fenêtre couverte jusqu'à ~58 s,
    # le reste est hors fichiers (les outils tronquent à la fenêtre, jamais l'inverse).
    rows_b = make_frames(os.path.join(root, "B", "frames.bin"), 1801, WIN_LO, hostile)
    # rows_b : 1er enregistrement t=WIN_LO (gap fictif 16.0), puis 1800 intervalles réels.
    make_frametimeline(os.path.join(root, "B", "frametimeline.csv"), rows_b, hostile)
    make_log(os.path.join(root, "B", "ps3base.log"), CAND_BUILD, MD5_CAND,
             hostile_block=(15 if hostile else None))
    open(os.path.join(root, "B", "share-md5.txt"), "w").write(MD5_CAND + "\n")
    open(os.path.join(root, "B", "vpad.txt"), "w").write(VPAD + "\n")
    open(os.path.join(root, "B", "precreate-extract.txt"), "w").write(
        "pipelines 42 (created 42)\npipelines 42 (created 42)\nSLOWCREATE shader 0\n")
    open(os.path.join(root, "B", "fair-extract.txt"), "w").write(
        "order ABBA\nmatch-draws 10%%\npairs 11\n")
    # --- Bras A (référence) : imparfait mais lisible (4 images à 55 ms) ---
    dispara = make_frames(os.path.join(root, "A", "frames.bin"), 1801, WIN_LO, False)
    # réécrit A avec 4 gaps hostiles via hostile_gap.bad bascule manuelle :
    bad = hostile_gap.bad
    hostile_gap.bad = True
    rows_a = []
    t = WIN_LO
    with open(os.path.join(root, "A", "frames.bin"), "wb") as f:
        f.write(MAGIC)
        for i in range(1801):
            gap = hostile_gap(i) if i in (100, 500, 1000, 1500) else 16.0 + ((i * 37) % 170) / 10.0
            if i in (100, 500, 1000, 1500):
                gap = 55.0
            if i > 0:
                t += gap / 1000.0
            draw = 12.0 + (i % 7) * 0.5
            f.write(REC.pack(t, gap, draw, draw*0.4, draw*0.3, draw*0.2, draw*0.1, draw*0.05,
                             0.5, 0.8, 1.2, 0.0, 0.0, 120, 0, 2, 16, 0, 1))
            rows_a.append((t, gap))
    hostile_gap.bad = bad
    make_frametimeline(os.path.join(root, "A", "frametimeline.csv"), rows_a, False)
    make_log(os.path.join(root, "A", "ps3base.log"), REF_BUILD, MD5_REF)
    open(os.path.join(root, "A", "share-md5.txt"), "w").write(MD5_REF + "\n")
    open(os.path.join(root, "A", "vpad.txt"), "w").write(VPAD + "\n")
    # --- session.log racine : restauration prouvée ---
    open(os.path.join(root, "session.log"), "w").write(
        "session fixture %s\nmanche A md5=%s\nmanche B md5=%s\n"
        "restauree: md5=%s\npartage final: restauration prouvee\n"
        "vpad.txt depose et relu = %s\n" % (label, MD5_REF, MD5_CAND, MD5_REF, VPAD))

def main():
    bases = sys.argv[1:3]
    for base, hostile in ((bases[0], False), (bases[1], True)):
        for s in ("S1", "S2"):
            make_session(os.path.join(base, s), s, hostile)
    print("fixtures générées : %s (parfaite) / %s (1 image à 52 ms)" % tuple(bases))

if __name__ == "__main__":
    main()
