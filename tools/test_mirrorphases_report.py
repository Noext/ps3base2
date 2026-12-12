#!/usr/bin/env python3
"""Tests de tools/mirrorphases_report.py sur fixtures synthétiques.

Aucun chiffre réel : trois dossiers synthétiques (base valide +
mutations résidu et cohérence). Lancé : python3 tools/test_mirrorphases_report.py
Sortie : PASS/FAIL par cas, exit 1 si un cas échoue.
"""
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "mirrorphases_report.py")

HEADER_CP = ("frame,draws,passes,set_bind,create_bind,set_vb,set_ib,"
             "set_pipe,draw_indexed,submit,poll,clear,wtex,wbuf\n")
# 2 trames, 200 draws. Sommes : set_bind 200, set_vb 400, draw_indexed 200.
CP_ROWS = ("0,100,1,100,0,200,100,100,100,1,1,0,0,10\n"
           "1,100,2,100,1,200,100,100,100,1,1,0,0,10\n")

def mp_line(kind, draws, total, residual, guard=3.0):
    # phases sommant à total (guard paramétrable, le reste fixe) :
    # pre .24 pipeline .14 begin .13 vert .63 index .18 units 1.04 sub_uni .43
    # sub_upload .12 bindgrp .45 draw .03 tail .17 -> reste = total - 6.29 + guard
    rest = round(total - 1.97 - guard, 3)  # ajuste guard pour sommer à total
    return ("%s,draws=%d,total_us_draw=%.3f,residual_ns=%d,"
            "pre_us=0.240,pipeline_us=0.140,guard_us=%.3f,begin_us=0.130,"
            "vert_us=0.630,index_us=0.180,units_us=1.040,bindgrp_us=0.450,"
            "draw_us=0.030,tail_us=0.170,sub_uni_us=0.430,sub_upload_us=0.120,"
            "verts_bytes_draw=5000.0,index_bytes_draw=1379.0,"
            "uni_bytes_draw=7685.0,uni_stage_bytes_draw=100.0,"
            "tex_bytes_draw=2048.0,tex_wb_bytes_draw=0.0,"
            "ring_uploads_draw=2.000,ring_reserves_draw=4.000,"
            "wbuf_draw=0.013,uni_wb_draw=1.000,set_vb_draw=2.000,"
            "set_ib_draw=1.000,set_bind_draw=1.000,set_pipe_draw=1.000,"
            "drawindexed_draw=1.000,pipe_lookups_draw=1.000,"
            "pipe_hits_draw=0.230,pipe_creates_draw=0.000,"
            "pipe_compares_draw=1.000,bg_creates_draw=0.000,"
            "bg_hits_draw=1.000,bg_misses_draw=0.000,bg_skips_draw=0.000,"
            "tex_calls_draw=1.000,tex_hit_draw=0.850,tex_miss_draw=0.150,"
            "sampler_calls_draw=1.000,view_hits_draw=1.000,"
            "view_creates_draw=0.000,hash_cmp_draw=1.000,"
            "content_cmp_bytes_draw=352.0,chunk_flush_us_draw=%.3f,"
            "chunk_flush_calls_draw=0.000,frame_flush_us=1610.000,"
            "frame_flush_calls=3,end_calls=3\n" % (kind, draws, total,
                                                  residual, guard, rest))

def make_dir(base, *, residual, coherence, guard=3.0):
    d = tempfile.mkdtemp(prefix="mphfix-", dir=base)
    with open(os.path.join(d, "mirrorphases.csv"), "w") as f:
        f.write(mp_line("window", 1000, 6.29, 0, guard))
        f.write(mp_line("window", 1000, 6.29, residual, guard))
        f.write(mp_line("aggregate", 1000, 6.29, 0, guard))
    with open(os.path.join(d, "callperf.csv"), "w") as f:
        f.write(HEADER_CP + CP_ROWS)
    with open(os.path.join(d, "ps3base.log"), "w") as f:
        f.write("build: id probe-mirror-1439\n")
        f.write("callperf: coherence somme(trames) == globaux au dernier "
                "present: %s (set_bind 200/200)\n" % coherence)
    return d

def run(d, extra=("--check",)):
    cmd = [sys.executable, TOOL, "--csv-dir", d] + list(extra)
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=60)
    return p.returncode, p.stdout + p.stderr

def main():
    base = tempfile.mkdtemp(prefix="mphbase-")
    fails = 0
    def case(name, d, want_rc, substr):
        nonlocal fails
        rc, out = run(d)
        ok = (rc == want_rc) and (substr in out)
        print("%s %s (rc=%d, attendu %d) %s" %
              ("PASS" if ok else "FAIL", name, rc, want_rc,
               "" if ok else "— sortie: " + out.replace("\n", " | ")[:300]))
        if not ok:
            fails += 1

    okd = make_dir(base, residual=0, coherence="OK")
    case("valide", okd, 0, "verdict : OK")
    # résidu 2 % du total cumulé (2 fenêtres de 1000 draws à 6,29 µs
    # = 12 580 000 ns ; 2 % = 251 600 ns) sur la 2e fenêtre : > 1 %
    badd = make_dir(base, residual=251600, coherence="OK")
    case("residu >1 %", badd, 1, "FAIL résidu")
    eccd = make_dir(base, residual=0, coherence="ECART")
    case("coherence ECART", eccd, 1, "FAIL cohérence callperf OK")
    # sans --check : exit 0 malgré le KO (rapport seul)
    rc, out = run(badd, extra=())
    ok = rc == 0 and "KO" in out
    print("%s sans --check (rc=%d)" % ("PASS" if ok else "FAIL", rc))
    if not ok:
        fails += 1
    # JSON + Markdown écrits et valides
    jp = os.path.join(okd, "rep.json"); md = os.path.join(okd, "rep.md")
    rc, _ = run(okd, extra=("--json", jp, "--markdown", md))
    ok = rc == 0 and os.path.exists(jp) and os.path.exists(md)
    if ok:
        rep = json.load(open(jp))
        ok = (rep["ok"] is True and rep["mirrorphases"]["reference"]["draws"] == 2000
              and rep["callperf"]["total_draws"] == 200)
    print("%s json/markdown (rc=%d)" % ("PASS" if ok else "FAIL", rc))
    if not ok:
        fails += 1
    print("tests: %s" % ("TOUT PASS" if fails == 0 else "%d FAIL" % fails))
    return 1 if fails else 0

if __name__ == "__main__":
    sys.exit(main())
