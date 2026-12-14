/* Shared state of the deterministic WebGPU mock (mock_webgpu.cpp).
 * Kept in a header so the BINDLESS3 prototype reads the same counters. */
#pragma once

#include <cstdint>
#include <string>

namespace replay {

struct FrameRec {
    std::string cmds;        /* command text, in submission order */
    std::string reads;       /* one line per draw: the bytes it reads, hashed */
    uint64_t writes = 0, write_bytes = 0, submits = 0, finishes = 0;
    uint64_t pass_begins = 0, pass_ends = 0, draws = 0, overlap = 0, max_cbs = 0, wtex = 0;
    uint64_t setib = 0, setvb = 0, setpipe = 0, setbg = 0, errors = 0, lost = 0;
    uint64_t bgcrea = 0;
    std::string uniforms;   /* bytes each draw reads through uniform bindings */
};

extern FrameRec fr;
void reset_frame();
std::string staging();

}  // namespace replay
