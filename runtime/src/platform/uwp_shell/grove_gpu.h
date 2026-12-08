/* What the shell's GPU side offers the rest of the app. */
#pragma once

#include <windows.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

extern "C" void grove_gpu_start(void* panel_native);
extern "C" void grove_present_runtime_frames(void* read_frame);