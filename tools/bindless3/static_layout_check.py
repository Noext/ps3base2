#!/usr/bin/env python3
"""Static consistency check of the bindless3 record layout.

The mock CANNOT run a shader (its readback is a constant black image), so the
shader side is checked two ways: at boot on the real device (layout + shader-pair
smoke test, `bindless_smoke()`) and here, statically, across the three places
that must agree on the record layout:

  writer      runtime/src/gpu/wgpu_backend.cpp  (bind_for: w[...])
  readers     vp_decompiler.cpp / fp_decompiler.cpp (GLSL accessors)
  checker     tools/bindless3/replay/mock_webgpu.cpp (footprint resolution)

Layout: 16 uvec4 = 256 B per draw (16 so the ring's 256-byte alignment makes
the record index exactly offset/256, firstInstance).
  word  0..3   uoff[4]      ABSOLUTE byte offsets of blocks 0..3 in the ring
  word  4..7   usize[4]     declared size of those blocks (checker only)
  word  8..23  t[0][0..15]  vertex texture slots
  word 24..39  t[1][0..15]  fragment texture slots
Vertex shader reads block 0 at .x and block 1 at .y; fragment reads block 2 at
.z and block 3 at .w. Textures are per-unit arrays: 16+u / 32+u for the views,
80+u / 96+u for the samplers.

Prints PASS or FAIL; exit 1 on FAIL.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
BE = (ROOT / "runtime/src/gpu/wgpu_backend.cpp").read_text()
VP = (ROOT / "runtime/src/gpu/vp_decompiler.cpp").read_text()
FP = (ROOT / "runtime/src/gpu/fp_decompiler.cpp").read_text()
MOCK = (Path(__file__).resolve().parent / "replay/mock_webgpu.cpp").read_text()

fails = []


def want(name, cond):
    print(("ok   " if cond else "FAIL ") + name)
    if not cond:
        fails.append(name)


# --- writer -----------------------------------------------------------------
want("record stride is 16 uvec4 (256 B)", "kBindlessRecWords = 16;" in BE and
     "kBindlessRecBytes = kBindlessRecWords * 16;" in BE)
want("writer: uoff at word 0..3, ABSOLUTE", "w[b] = aoff[b]; w[4 + b] = asize[b];" in BE)
want("writer: usize at word 4..7", "w[4 + b] = asize[b];" in BE)
want("writer: vertex slots at word 8..23", "w[8 + v] = bindless_slot(0, v," in BE)
want("writer: fragment slots at word 24..39", "w[24 + tu] = bindless_slot(1, tu," in BE)
want("record id = byte offset / 256", "bl_rec_off / kBindlessRecAlign" in BE)
want("record staged with the frame's staging buffer",
     "ssbo_stage_bytes(bl_rec_off, w, kBindlessRecBytes)" in BE)
want("bindless group binds the whole ring for records and constants",
     BE.count("e.buffer = g.ring;\n        e.offset = 0;\n        e.size = g.ring_size;") == 1)

# --- vertex shader ----------------------------------------------------------
want("vp: draw id = gl_InstanceIndex * 16u", "uint(gl_InstanceIndex) * 16u" in VP)
want("vp: vertex texture base word 2 (8 = 2 uvec4)",
     '"rec[g_rb + 2u + "' in VP)
want("vp: VertexConstants from uoff[0] (.x)", "rec[g_rb].x >> 4u" in VP)
want("vp: VertexState from uoff[1] (.y)", "rec[g_rb].y >> 4u" in VP)
want("vp: flat varying at location 0", "layout(location = 0) flat out uint v_draw_id" in VP)

# --- fragment shader --------------------------------------------------------
want("fp: draw id = v_draw_id * 16u", "v_draw_id * 16u" in FP)
want("fp: fragment texture base word 6 (24 = 6 uvec4)",
     '"rec[g_rb + 6u + "' in FP)
want("fp: FragmentConstants from uoff[2] (.z)", "rec[g_rb].z >> 4u" in FP)
want("fp: FragmentState from uoff[3] (.w)", "rec[g_rb].w >> 4u" in FP)
want("fp: flat varying at location 0", "layout(location = 0) flat in uint v_draw_id" in FP)
want("fp: unit 7 stays 1D, others 2D",
     'u == 7 ? "texture1D" : "texture2D"' in FP and
     'unit == 7 ? "sampler1D" : "sampler2D"' in FP)

want("smoke shader uses the same 16-uvec4 stride",
     BE.count("rec[id * 16u") == 2 and BE.count("rec[v_id * 16u") == 2)

# --- mock checker -----------------------------------------------------------
want("checker: stride 256 B at firstInstance", "uint64_t(finst) * 256ull" in MOCK)
want("checker: uoff at rb+0", "std::memcpy(uoff, rb, 16)" in MOCK)
want("checker: usize at rb+16", "std::memcpy(usize, rb + 16, 16)" in MOCK)
want("checker: t0 at rb+32 (word 8)", "std::memcpy(t0, rb + 32, 64)" in MOCK)
want("checker: t1 at rb+96 (word 24)", "std::memcpy(t1, rb + 96, 64)" in MOCK)
want("checker: view bindings 16+u / 32+u, samplers 80+u / 96+u",
     "(stage == 0 ? 16u : 32u) + u" in MOCK and "(stage == 0 ? 80u : 96u) + u" in MOCK)

# --- non-regression of the draw path ---------------------------------------
want("draw order/count untouched: one DrawIndexed per draw",
     BE.count("wgpuRenderPassEncoderDrawIndexed(g.pass") == 1 and
     "wgpuRenderPassEncoderDrawIndexed(g.pass, in.index_count, 1, 0, in.base_vertex, g_cur_bindless ? g_cur_first_instance : 0u);" in BE)
want("both decompilers reuse the same program body (only accessors switch)",
     "d.set_bindless(true);" in VP and "d.set_bindless(bindless);" in FP)

print()
if fails:
    print("FAIL (%d): %s" % (len(fails), ", ".join(fails)))
    sys.exit(1)
print("PASS: writer, both shader readers and the footprint checker agree on "
      "the record layout and binding numbers")
