#pragma once

#include <cstdint>

namespace gpu::rsx {

void method(uint32_t reg, uint32_t arg);
uint32_t method_run(uint32_t reg, const uint32_t* args, uint32_t n);
uint32_t* registers();
const uint8_t* special_methods();
bool present(uint32_t buffer_id);
/* mirrorfrustum: facteur effectif frustumcull (env PS3BASE_FRUSTUMCULL=1,
 * posee aussi par la sentinelle LocalState\frustumcull_on au boot), lu a la
 * publication par la ligne mirrorfrustum: du backend wgpu. Meme cache
 * statique que le renderer : aucune lecture d'env supplementaire. */
bool fcull_on_for_stack();
uint32_t reg(uint32_t method);
void frame_complete(bool all);
uint32_t needs_full_wait();
uint32_t zpass_value(uint32_t ea);
void sync_decodes();

}
