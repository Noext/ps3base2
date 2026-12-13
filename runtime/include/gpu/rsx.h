#pragma once

#include <cstdint>

namespace gpu::rsx {

void method(uint32_t reg, uint32_t arg);
uint32_t method_run(uint32_t reg, const uint32_t* args, uint32_t n);
uint32_t* registers();
const uint8_t* special_methods();
bool present(uint32_t buffer_id);
uint32_t reg(uint32_t method);
void frame_complete(bool all);
uint32_t needs_full_wait();
uint32_t zpass_value(uint32_t ea);
void sync_decodes();
/* mirrorwin: facteur effectif winlite (env PS3BASE_WINLITE, lu paresseusement
 * au premier draw mirror == cache statique winlite_on du renderer), expose
 * pour la ligne mirrorwin: du backend wgpu. Meme cache : aucune lecture d'env
 * supplementaire. */
bool winlite_on_for_stack();

}
